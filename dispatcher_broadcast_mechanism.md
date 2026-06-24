# RankInfoDispather 广播机制详解

## 元数据

- **分析日期**：2026-06-24
- **分析版本**：v1.0
- **源码路径**：`src/legacy/ascend950/framework/topo/rank_info_detect/rank_info_dispatcher.{h,cc}`
- **相关源码**：`src/base_comm/resources/hccp/rdma_service/rs_epoll.c`、`src/legacy/ascend950/unified_platform/resource/socket/socket.cc`

---

## 目录

- [1. 问题背景](#1-问题背景)
- [2. 核心设计思路](#2-核心设计思路)
- [3. 关键数据结构](#3-关键数据结构)
- [4. 完整执行流程](#4-完整执行流程)
- [5. 线程协作模型](#5-线程协作模型)
- [6. 非阻塞发送状态机](#6-非阻塞发送状态机)
- [7. epoll 事件驱动机制](#7-epoll-事件驱动机制)
- [8. 设计优势分析](#8-设计优势分析)
- [9. 异常与超时处理](#9-异常与超时处理)
- [10. 清理流程](#10-清理流程)
- [11. 完整时序图](#11-完整时序图)
- [12. 关键常量参考](#12-关键常量参考)

---

## 1. 问题背景

服务器（Root rank）在收集完所有 Worker rank 的本地拓扑信息后，需要将组装好的**全局 `RankTableInfo`** 同时发送给所有已连接的客户端（N 个 rank）。

如果用传统的同步阻塞式逐个发送，当 N 很大（数百甚至上千 rank）时：

```
传统方式: 总耗时 = N × 单次发送时间（串行，延迟随rank数线性增长）
```

例如，1000 个 rank、每次发送耗时 10ms，总耗时 = 10 秒，这在集群初始化阶段是不可接受的。

`RankInfoDispather`（注意：代码中类名拼写少了一个 `c`）就是为解决这个问题设计的**高性能并发广播器**，采用 **epoll（Reactor 模式）+ 工作线程池**实现非阻塞扇出发送。

---

## 2. 核心设计思路

![Dispatcher 广播与传统方式对比](diagrams/dispatcher/disp_01_Dispatcher_广播与传统方式对比.png)

核心思路分三步：

1. **先同步尝试发一轮**：用非阻塞 `ISend` 向所有 socket 各发一次，很多小数据可能一次就发完了
2. **未完成的注册 epoll**：发送缓冲区满/未完成的 socket，注册到 epoll 等待可写事件
3. **工作线程接力**：epoll 就绪后，把发送任务丢给线程池并行处理

---

## 3. 关键数据结构

### 3.1 SendState — 每个客户端的发送状态机

**源码位置**：`rank_info_dispatcher.h:32-50`

```cpp
struct SendState {
    u32 rankId;              // 目标rank的ID
    u64 header;              // 消息头 = bodyLen（8字节，告诉对方消息体多大）
    size_t headerLen = sizeof(u64); // 头部固定8字节
    size_t headerSended = 0; // 头部已发送字节数
    size_t bodyLen = 0;      // 消息体总长度
    size_t bodySended = 0;   // 消息体已发送字节数
    void *data;              // 指向 rankTableMsg_ 的数据指针
    bool firstSendFlag_ = true;

    bool Send(std::shared_ptr<Socket> socket);    // 先发header，再发body
    bool SendHeader(std::shared_ptr<Socket> socket);
    bool SendBody(std::shared_ptr<Socket> socket);
    bool IsOk();   // header和body都发完了？
};
```

消息帧格式：

```
+-------------------+--------------------------------+
| u64 bodyLen (8B)  |    body (bodyLen 字节)          |
| (消息头)           |    (消息体 = 序列化的全局rank表)  |
+-------------------+--------------------------------+
```

因为非阻塞发送可能只发了一部分（内核发送缓冲区可能已满），所以需要跟踪 `headerSended` 和 `bodySended` 的进度，下次可写时从断点继续发。

### 3.2 FdContext — 每个 socket 的上下文

**源码位置**：`rank_info_dispatcher.h:52-55`

```cpp
struct FdContext {
    std::shared_ptr<Socket> socket;  // 客户端连接socket
    SendState txState;               // 该socket的发送状态
};
```

### 3.3 Dispatcher 主类关键成员

**源码位置**：`rank_info_dispatcher.h:90-108`

| 成员 | 类型 | 说明 |
|---|---|---|
| `fdHandleToFdContextMap_` | `unordered_map<FdHandle, FdContext>` | socket fd → 上下文映射 |
| `epollFds_` | `s32` | epoll 实例句柄 |
| `sendDoneCount_` | `atomic<u32>` | 已完成发送的计数器（无锁） |
| `rankTableMsg_` | `vector<char>` | 序列化后的全局 rank 表（所有 socket 共享同一份） |
| `workerThreads_` | `vector<thread>` | 工作线程池 |
| `taskQueue_` | `queue<WorkerTask>` | 任务队列 |
| `taskQueueMutex_` | `mutex` | 保护任务队列 |
| `ready_` | `atomic<bool>` | 唤醒工作线程的标志 |
| `stop_` | `atomic<bool>` | 停止标志 |
| `wakeManager_` | `condition_variable` | 唤醒工作线程的条件变量 |
| `wakeMutex_` | `mutex` | 配合条件变量使用 |

### 3.4 数据结构关系图

![Dispatcher 关键数据结构关系](diagrams/dispatcher/disp_02_Dispatcher_关键数据结构关系.png)

---

## 4. 完整执行流程

### 4.1 整体调用链

```
BroadcastRankTable(connectSockets, clusterInfo, failedAgentIdList, step)
    ├── PrepareResource(...)   // 准备资源
    └── ProcessSend()          // 执行发送
         ├── SendOnce()        // 首轮同步发送
         └── epoll循环         // 事件驱动发送
```

### 4.2 PrepareResource — 准备阶段

**源码位置**：`rank_info_dispatcher.cc:96-127`

![PrepareResource 准备阶段流程](diagrams/dispatcher/disp_03_PrepareResource_准备阶段流程.png)

**关键点**：所有 `FdContext` 的 `txState.data` 都指向**同一份** `rankTableMsg_` 数据，避免 N 份数据拷贝。每个 socket 只维护自己的发送进度（`headerSended` / `bodySended`）。

### 4.3 InitWorkerThread — 线程池创建

**源码位置**：`rank_info_dispatcher.cc:44-52`

```cpp
threadNum_ = std::max(1, std::min(s32(rankNum_ / RANK_CAPACITY_PER_THREAD), s32(MAX_THREAD_NUM)));
```

线程数计算规则（`RANK_CAPACITY_PER_THREAD = 512`，`MAX_THREAD_NUM = 4`）：

| rank 数量 | 线程数 | 说明 |
|-----------|--------|------|
| 1~512     | 1      | 小集群，单线程足够 |
| 513~1024  | 2      | 中等集群 |
| 1025~1536 | 3      | 较大集群 |
| 1537+     | 4      | 大集群，最多4线程 |

每个线程执行 `RunWorkerThread`，循环等待并处理任务。

### 4.4 ProcessSend — 核心发送循环

**源码位置**：`rank_info_dispatcher.cc:191-246`

这是最关键的函数，分两个阶段：

#### 阶段 A：SendOnce — 首轮同步发送

**源码位置**：`rank_info_dispatcher.cc:171-189`

![SendOnce 首轮同步发送](diagrams/dispatcher/disp_04_SendOnce_首轮同步发送.png)

**关键理解**：`SendState::Send` 内部调用 `Socket::ISend`，底层是 `HrtRaSocketNonBlockSend`（`socket.cc:127-130`）。如果发送缓冲区还有空间，会立即写入并返回实际写入字节数；如果缓冲区满了，返回 0，需要等待后续 epoll 通知。

如果全局 rank 表不大（比如几十 KB），很多 socket 在 `SendOnce` 阶段就一次性发完了，根本不需要进 epoll，大大减少了后续的异步处理开销。

#### 阶段 B：epoll 事件循环

**源码位置**：`rank_info_dispatcher.cc:202-242`

![ProcessSend epoll 事件循环](diagrams/dispatcher/disp_05_ProcessSend_epoll_事件循环.png)

### 4.5 ProcessOneSendEvent — 工作线程处理单个发送事件

**源码位置**：`rank_info_dispatcher.cc:151-169`

![ProcessOneSendEvent 工作线程处理流程](diagrams/dispatcher/disp_06_ProcessOneSendEvent_工作线程处理流程.png)

**关键点**：因为用了 `EPOLLONESHOT`，每次事件触发后 fd 会从 epoll 中"失活"（不再产生新事件）。如果还没发完，必须用 `EPOLL_CTL_MOD` 重新注册（重新 arm），才能在下一次可写时再次收到通知。

---

## 5. 线程协作模型

![Dispatcher 线程协作模型](diagrams/dispatcher/disp_07_Dispatcher_线程协作模型.png)

### 同步机制详解

| 同步原语 | 保护对象 | 使用方式 |
|---|---|---|
| `taskQueueMutex_` | 任务队列 `taskQueue_` | 主线程推任务时加锁，工作线程取任务时加锁 |
| `wakeMutex_` + `wakeManager_` + `ready_` | 工作线程唤醒 | `WakeWoker` 设 `ready_=true` 并 `notify_all`；工作线程在 `WorkerWait` 中 `wait` 直到 `ready_` 或 `stop_` |
| `fdHandleMapMutex_` | `fdHandleToFdContextMap_` | `ProcessOneSendEvent` 中查找和操作 `FdContext` 时加锁 |
| `sendDoneCount_`（atomic） | 完成计数 | 无锁原子递增，主线程无锁读取判断是否全部完成 |
| `stop_`（atomic） | 全局停止标志 | 错误时设为 `true`，主线程和工作线程都会检测 |

### 工作线程生命周期

![工作线程生命周期](diagrams/dispatcher/disp_08_工作线程生命周期.png)

---

## 6. 非阻塞发送状态机

### 6.1 SendState::Send 逻辑

**源码位置**：`rank_info_dispatcher.cc:258-291`

![SendState::Send 非阻塞发送状态机](diagrams/dispatcher/disp_09_SendState__Send_非阻塞发送状态机.png)

### 6.2 发送进度跟踪

每次 `ISend` 只发送当前能发的量（取决于内核发送缓冲区剩余空间），然后更新 `sendedLen`。下次 epoll 通知可写时，从断点继续发。

```
第1次 ISend:  [======|    ]  发了6/10字节, headerSended=6
                              ↓ 缓冲区满了, 注册epoll
                              ↓ ... epoll通知可写 ...
第2次 ISend:  [======XX| ]  从offset 6继续, 发了2字节, headerSended=8
第3次 ISend:  [======XXXX]  从offset 8继续, 发了2字节, headerSended=10
                              ↓ headerSended == headerLen, header发完
                              ↓ 继续发body...
```

### 6.3 ISend 底层实现

**源码位置**：`socket.cc:127-130`

```cpp
bool Socket::ISend(void *data, u64 size, u64& compSize) const
{
    return HrtRaSocketNonBlockSend(fdHandle, data, size, &compSize);
}
```

`HrtRaSocketNonBlockSend` 是 HCCP Ra Socket 的非阻塞发送接口，底层将数据写入内核发送缓冲区，返回实际写入字节数。如果缓冲区已满，返回 `compSize=0`，不阻塞等待。

---

## 7. epoll 事件驱动机制

### 7.1 EPOLLOUT_LET_ONESHOT 的含义

**源码位置**：`rs_epoll.c:827-828`

```c
} else if (event == RA_EPOLLOUT_LET_ONESHOT) {
    tmpEvent = EPOLLOUT | EPOLLET | EPOLLONESHOT;
}
```

| epoll 标志 | 含义 | 作用 |
|---|---|---|
| `EPOLLOUT` | 监听可写事件 | 当 socket 发送缓冲区有空间时触发 |
| `EPOLLET` | 边沿触发（Edge Trigger） | 只在状态变化时通知一次，不会持续触发 |
| `EPOLLONESHOT` | 一次性事件 | 触发后 fd 自动从 epoll "失活"，需要手动 `EPOLL_CTL_MOD` 重新注册 |

另外，底层代码还会自动追加 `EPOLLRDHUP`（`rs_epoll.c:834`），用于检测对端关闭连接。

### 7.2 为什么用 EPOLLONESHOT？

**防止惊群效应（Thundering Herd）**：

如果不用 `EPOLLONESHOT`，当某个 fd 可写时，所有等待在 `epoll_wait` 上的工作线程都可能被唤醒，但只有一个线程能实际处理该 fd，其余线程白白唤醒浪费 CPU。

使用 `EPOLLONESHOT` 后，fd 触发一次就失活，保证**同一时刻只有一个工作线程在操作某个 socket**。处理完后如果还没发完，用 `EPOLL_CTL_MOD` 重新 arm。

### 7.3 epoll 操作流程

![epoll 操作流程（单个 socket 生命周期）](diagrams/dispatcher/disp_10_epoll_操作流程_单个_socket_生命周期_.png)

### 7.4 最后一轮优化

**源码位置**：`rank_info_dispatcher.cc:205-207`

```cpp
if (rankNum_ - sendDoneCount_ < sendEvsCount && !lastEpollWaitFlag) {
    lastEpollWaitFlag = true;
}
```

当剩余未完成数 < 20（`sendEvsCount`）时，标记为最后一轮，epoll 超时从 100ms 降到 5ms，加快收尾速度。因为最后几个 socket 可能刚好在处理中，用更短的超时可以更快检测到完成或超时。

---

## 8. 设计优势分析

![Dispatcher 设计优势分析](diagrams/dispatcher/disp_11_Dispatcher_设计优势分析.png)

| 优势 | 说明 |
|---|---|
| **非阻塞 ISend** | 不等待对端 ACK，只管往内核缓冲区写，缓冲区满了就交给 epoll |
| **首轮 SendOnce 快速过滤** | 如果全局 rank 表不大，很多 socket 在 `SendOnce` 阶段就一次性发完了，根本不需要进 epoll |
| **epoll 多路复用** | 剩余未完成的 socket 由 epoll 统一监听，哪个可写就处理哪个，不浪费 CPU 轮询 |
| **线程池并行** | 多个 socket 同时可写时，多个工作线程并行发送 |
| **EPOLLONESHOT 防惊群** | 避免多个线程同时被同一个 fd 唤醒争抢 |
| **共享数据避免拷贝** | 所有 `FdContext` 指向同一份 `rankTableMsg_`，避免 N 份数据拷贝 |
| **自适应线程数** | 根据 rank 数量动态计算线程数（1~4），小集群不浪费、大集群够用 |

---

## 9. 异常与超时处理

### 9.1 异常处理矩阵

| 异常场景 | 检测位置 | 处理方式 |
|---|---|---|
| **发送失败**（ISend返回false） | `ProcessOneSendEvent:157-158` | 设 `stop_=true`，主线程检测到后抛 `InvalidParamsException` |
| **fd不存在**（map查不到） | `ProcessOneSendEvent:154-155` | 设 `stop_=true`，主线程检测到后抛异常 |
| **epoll_wait失败**（ret!=SUCCESS） | `ProcessSend:232-234` | 直接抛 `InvalidParamsException` |
| **全局超时** | `ProcessSend:210-218` | 抛 `TimeoutException`，报告超时配置和完成进度 |
| **epoll创建失败** | `PrepareResource:103-104` | 抛 `NetworkApiException` |
| **epoll_ctl失败** | `ProcessOneSendEvent:168` / `SendOnce:183` | 设 `stop_=true` 或抛异常 |

### 9.2 超时处理详解

**源码位置**：`rank_info_dispatcher.cc:199-218`

```cpp
auto timeout = std::chrono::seconds(EnvConfig::GetInstance().GetSocketConfig().GetLinkTimeOut());
auto startTime = std::chrono::steady_clock::now();

// ... 在循环中检查 ...
if ((std::chrono::steady_clock::now() - startTime) >= timeout) {
    HCCL_ERROR("epoll_wait timeout, timeout[%lld s].", ...);
    RPT_INPUT_ERR(true, "EI0015", ...,
        StringFormat("Receiving message from the root node timed out "
            "Timeout was set to %lld seconds. Expected to send to %u nodes, completed %u nodes.",
            timeout.count(), rankNum_, sendDoneCount_.load()));
    THROW<TimeoutException>("epoll_wait timeout");
}
```

超时后通过 `RPT_INPUT_ERR` 上报错误，错误信息中包含超时配置值、预期发送节点数和已完成节点数，便于定位问题。

### 9.3 stop_ 传播机制

当任何工作线程发现错误并设置 `stop_ = true` 后：

![stop_ 错误传播机制](diagrams/dispatcher/disp_12_stop__错误传播机制.png)

---

## 10. 清理流程

### 10.1 CleanResource

**源码位置**：`rank_info_dispatcher.cc:136-149`

![CleanResource 清理流程](diagrams/dispatcher/disp_13_CleanResource_清理流程.png)

### 10.2 CloseEpollFd

**源码位置**：`rank_info_dispatcher.cc:248-256`

```cpp
void RankInfoDispather::CloseEpollFd()
{
    if (epollCreate_) {
        s32 ret = RaDestroyEventHandle(&epollFds_);
        CHK_PRT_THROW(ret != 0, ..., NetworkApiException, "destroy epoll event error.");
        epollCreate_ = false;
    }
}
```

### 10.3 析构函数

**源码位置**：`rank_info_dispatcher.cc:30-34`

```cpp
RankInfoDispather::~RankInfoDispather()
{
    DECTOR_TRY_CATCH("RankInfoDispather", CleanResource());
    DECTOR_TRY_CATCH("RankInfoDispather", CloseEpollFd());
}
```

析构函数通过 `DECTOR_TRY_CATCH` 包装，确保即使清理过程抛异常也不会影响后续清理。

---

## 11. 完整时序图

### 11.1 端到端广播流程

![RankInfoDispather 端到端广播流程时序图](diagrams/dispatcher/disp_14_RankInfoDispather_端到端广播流程时序图.png)

### 11.2 消息帧协议

![Dispatcher 消息帧协议](diagrams/dispatcher/disp_15_Dispatcher_消息帧协议.png)

---

## 12. 关键常量参考

**源码位置**：`rank_info_dispatcher.h:60-65`

| 常量 | 值 | 说明 |
|---|---|---|
| `DEFAULT_THREAD_NUM` | 1 | 默认线程数 |
| `MAX_THREAD_NUM` | 4 | 最大线程数 |
| `INVALID_EPOLL_EVENT_FD` | -1 | epoll 句柄无效值 |
| `EPOLL_TIMEOUT_MS` | 100 | epoll_wait 超时 100ms |
| `LAST_EPOLL_TIMEOUT_MS` | 5 | 最后一轮 epoll_wait 超时 5ms |
| `RANK_CAPACITY_PER_THREAD` | 512 | 每线程处理的 rank 容量 |
| `sendEvsCount`（局部常量） | 20 | epoll_wait 单次最大事件数 |

### 线程数计算公式

```
threadNum = max(1, min(rankNum / 512, 4))
```

### 超时配置

```
timeout = EnvConfig::GetInstance().GetSocketConfig().GetLinkTimeOut()  (秒)
```

通过环境配置 `GetLinkTimeOut` 获取，超过此时间未完成全部发送则抛 `TimeoutException`。
