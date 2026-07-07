# HCCL 数据面带通知写/通知/同步API 深度解析

> 本文聚焦六大核心数据面 API，从 HCCL 整体框架出发，剖析其接口语义、调用链、实现原理及典型应用场景。

---

## 目录

1. [HCCL 整体框架与数据面定位](#1-hccl-整体框架与数据面定位)
2. [API 总览与关系矩阵](#2-api-总览与关系矩阵)
3. [HcommChannelNotifyRecordOnThread](#3-hcommchannelnotifyrecordonthread)
4. [HcommChannelNotifyWaitOnThread](#4-hcommchannelnotifywaitonthread)
5. [HcommWriteWithNotifyOnThread](#5-hcommwritewithnotifyonthread)
6. [HcommWriteWithNotifyNbiOnThread](#6-hcommwritewithnotifynbionthread)
7. [HcommWriteReduceWithNotifyOnThread](#7-hcommwritereducenotifyonthread)
8. [HcommChannelFenceOnThread](#8-hcommchannelfenceonthread)
9. [应用场景与编排模式](#9-应用场景与编排模式)
10. [总结与约束](#10-总结与约束)

---

## 1. HCCL 整体框架与数据面定位

### 1.1 软件分层架构

HCCL（Huawei Collective Communication Library）是昇腾 NPU 集群的高性能集合通信库，其软件架构分为三层：

| 层次 | 职责 | 代码路径 |
|------|------|----------|
| HCCL 集合通信算子 | 算子入口 → 算法选择 → 算法执行 | `hccl/src/` |
| HCOMM 集合通信域管理 | 通信域 + 拓扑管理 + 资源管理 | `coll_communicator_mgr/` |
| HCOMM 基础通信 | 资源管理 + 通信原语执行 | `base_comm/` |

本文分析的六大 API 均属于 **HCOMM 基础通信层**的**数据面原语**，位于分层架构的最底层，直接驱动硬件完成数据搬运与同步。

### 1.2 通信引擎模型

通信引擎是执行通信任务的核心模块，核心概念包括：

- **Thread（线程）**：通信任务的执行上下文，承载一串数据面算子
- **Channel（通道）**：两端通信设备间的数据通道，含同步 Notify
- **CommEngine（通信引擎）**：执行通信任务的模块，驱动通信硬件搬移数据

![通信引擎模型](diagrams/comm_engine_model.excalidraw.svg)

### 1.3 同步机制

通信中有两种同步方式：

| 同步方式 | 场景 | 说明 |
|---------|------|------|
| **ThreadNotify** | 同一通信实体内 | Thread 向同通信实体内另一个 Thread 发送/等待同步信号 |
| **ChannelNotify** | 不同通信实体间 | 通过 Channel 上的 notify 向远端通信实体的 Thread 发送/等待同步信号 |

![同步机制示意图](diagrams/sync_mechanism.excalidraw.svg)

### 1.4 数据面编程接口分层

```
#include <hcomm_primitives.h>
```

六大 API 均属于数据面编程接口中的"通信操作"（communication_operations）类别：

- **数据读写**：HcommWriteOnThread, HcommWriteReduceOnThread, HcommReadOnThread 等
- **带通知读写**：HcommWriteWithNotifyOnThread, HcommWriteWithNotifyNbiOnThread, HcommWriteReduceWithNotifyOnThread
- **通知同步**：HcommChannelNotifyRecordOnThread, HcommChannelNotifyWaitOnThread
- **内存屏障**：HcommChannelFenceOnThread

### 1.5 Channel 类层次结构

所有数据面操作的底层执行者：

```
hcomm::Channel (抽象基类)
  ├── Hccl::BaseTransportLiteImpl (AICPU_TS 轻量传输基类)
  └── Hccl::UbTransportLiteImpl (AICPU_TS UB 批量传输)
```
> CPU RoCE 引擎对应的 `HostCpuRoceChannel` 实现在 experimental 目录中，本文不展开，详见 [1.6 通信引擎对比](#16-通信引擎对比aicpu_ts-vs-cpu-roce)。

Channel 基类定义的纯虚接口：
```cpp
// 文件: src/base_comm/resources/endpoint_pairs/channels/channel.h:81
class Channel {
public:
    // 数据面接口
    virtual HcclResult NotifyRecord(const uint32_t remoteNotifyIdx) = 0;
    virtual HcclResult NotifyWait(const uint32_t localNotifyIdx, const uint32_t timeout) = 0;
    virtual HcclResult WriteWithNotify(void *dst, const void *src, const uint64_t len, uint32_t remoteNotifyIdx) = 0;
    virtual HcclResult Write(void *dst, const void *src, uint64_t len) = 0;
    virtual HcclResult Read(void *dst, const void *src, uint64_t len) = 0;
    virtual HcclResult ChannelFence() = 0;
};
```

### 1.6 通信引擎对比：AICPU_TS vs CPU RoCE

本文分析的六大 API 支持两种通信引擎：**AICPU_TS** 和 **CPU RoCE**。两者有本质区别。

#### 执行位置不同

```
┌──────────────────────────────────────────────────┐
│                  Host (x86/ARM)                    │
│  ┌──────────────────────────────────────┐          │
│  │    CPU RoCE 引擎                      │          │
│  │    · CPU 跑通信逻辑                    │          │
│  │    · 直接调 ibv_post_send / ibv_poll_cq │       │
│  │    · 操作 RoCE 网卡 QP/CQ             │          │
│  │    · 适用场景：Host 内存 ↔ Device 内存  │          │
│  └──────────────────────────────────────┘          │
│                      │ PCIe                        │
│                      ▼                             │
│  ┌──────────────────────────────────────┐          │
│  │              NPU Device               │          │
│  │  ┌────────────────────────────────┐   │          │
│  │  │  AICPU_TS 引擎                  │   │          │
│  │  │  · AI CPU 跑通信 Kernel         │   │          │
│  │  │  · 写 Task 描述符 → TS 调度      │   │          │
│  │  │  · 不占计算核                    │   │          │
│  │  │  · 适用场景：Device 内存间通信   │   │          │
│  │  └────────────────────────────────┘   │          │
│  └──────────────────────────────────────┘          │
└──────────────────────────────────────────────────┘
```

#### 核心差异表

| 对比维度 | AICPU_TS | CPU RoCE |
|---------|----------|----------|
| **执行体** | NPU 上的 AI CPU | Host 上的 CPU |
| **调度方式** | TS（Task Scheduler）硬件调度器 | 操作系统线程 + Verbs 库 |
| **Channel 实现** | `BaseTransportLiteImpl` / `UbTransportLiteImpl` | `HostCpuRoceChannel` |
| **操作方式** | 写 Task 描述符 → TS 队列 → 硬件执行 | CPU 直接调 `ibv_post_send` → 网卡执行 |
| **线程参数** | 必须有效，通过 `HcclThreadAcquire` 申请 | 无作用，传入 0 |
| **内存域** | Device 内存（HBM） | Host 内存 |
| **适用场景** | 大数据量 D2D 通信，不占计算核 | H2D/D2H 通信 |
| **完成通知** | TS 调度完成 / 轮询 JFC | 轮询 CQ（Completion Queue） |

#### 本文聚焦范围

**本文后续所有章节的 API 实现分析，均聚焦于 AICPU_TS 引擎**。API 层通过 `hcomm_primitives.h` 提供了统一的接口签名，底层根据设备类型（`DEV_TYPE_950` 等）和 `thread` 参数自动分发到对应的引擎实现。两个引擎对应的适配层文件为：

- `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` — AICPU_TS 端（本文重点）
- `src/base_comm/primitives/api_c_adpt/cpu_primitives_c_adpt.cc` — CPU/Host 端

对于 CPU RoCE 场景的特殊行为（如 thread 传 0、需配合 Fence），在约束说明中会简要提及，但不展开实现细节。

---

## 2. API 总览与关系矩阵

### 2.1 六大 API 速览

| API | 功能 | 阻塞语义 | 适用平台 |
|-----|------|----------|----------|
| `HcommChannelNotifyRecordOnThread` | 在指定 Channel 上记录一个 Notify，向对端发送同步信号 | 异步 | 950PR/950DT(AICPU_TS+CPU), A3(AICPU_TS), A2(AICPU_TS) |
| `HcommChannelNotifyWaitOnThread` | 阻塞等待指定 Channel 上的 Notify 完成 | 同步阻塞 | 同上 |
| `HcommWriteWithNotifyOnThread` | RDMA Write + 带通知（末尾携带通知信号） | 异步 | 950PR/950DT(AICPU_TS) |
| `HcommWriteWithNotifyNbiOnThread` | 非阻塞版带通知写，AICPU_TS 下不支持 | 非阻塞 | 950PR/950DT(CPU RoCE 专用) |
| `HcommWriteReduceWithNotifyOnThread` | RDMA Write + Reduce + 带通知 | 异步 | 950PR/950DT(AICPU_TS) |
| `HcommChannelFenceOnThread` | 在指定 Channel 上插入内存屏障，确保之前所有操作完成 | 同步阻塞 | 950PR/950DT(AICPU_TS+CPU) |

### 2.2 API 关系：Producer-Consumer 模式

```
写入端 (Producer)                             读取端 (Consumer)
      |                                             |
      |-- HcommWriteWithNotifyOnThread (写数据+通知)  |
      |  or                                          |
      |-- HcommWriteWithNotifyNbiOnThread (非阻塞写)  |
      |  or                                          |
      |-- HcommWriteReduceWithNotifyOnThread (规约写) |
      |  or                                          |
      |-- HcommWriteOnThread +                       |
      |   HcommChannelNotifyRecordOnThread (分离通知)  |
      |                                             |
      |                                             |-- HcommChannelNotifyWaitOnThread (等待通知)
      |                                             |
      |-- HcommChannelFenceOnThread (等待写完成)      |
```

### 2.3 事件流时序

```
写入端 Thread/Channel                       对端 Thread/Channel
      |                                             |
      |===== 方案 A: 一体式 (WriteWithNotify) ======|
      |                                             |
      |-- HcommWriteWithNotifyOnThread -----------> |
      |  (写 Task 描述符: WRITE_WITH_NOTIFY)         |
      |                                             |-- HcommChannelNotifyWaitOnThread
      |                                             |   (阻塞等待 Notify 信号)
      |                                             |
      |===== 方案 B: 分离式 (Write + Notify) ========|
      |                                             |
      |-- HcommWriteOnThread --------------------> |
      |  (写 Task 描述符: WRITE)                     |
      |-- HcommChannelNotifyRecordOnThread -------> |
      |  (写 Task 描述符: NOTIFY_RECORD)             |
      |                                             |-- HcommChannelNotifyWaitOnThread
      |                                             |   (阻塞等待 Notify 信号)
      |                                             |
      |===== 栅栏同步 ==============================|
      |                                             |
      |-- HcommChannelFenceOnThread                 |
      |   (阻塞等待 TS 队列中前序 Task 全部完成)     |
      |                                             |
```

---

## 3. HcommChannelNotifyRecordOnThread

### 3.1 声明与功能

**文件**：[include/hcomm_primitives.h:407](../../../include/hcomm_primitives.h#L407)

```c
int32_t HcommChannelNotifyRecordOnThread(ThreadHandle thread, ChannelHandle channel, uint32_t remoteNotifyIdx);
```

**功能**：发送同步信号，在指定 Channel 上记录一个 Notify。异步接口，主要用于 Channel 两端同步等待场景。

### 3.2 通俗理解

#### 打个比方：快递签收通知

想象两个人，张三和李四，住在两栋不同的楼里，他们之间有一条快递通道（就是 **Channel**）。他们约定好：**张三把东西放到李四门口之后，需要摁一下门铃通知李四"东西到了"**。

`HcommChannelNotifyRecordOnThread` 就是 **"摁门铃"** 这个动作。

#### 为什么需要它？

因为 RDMA 写数据本身是"静默"的——张三通过 RDMA Write 直接把数据写到李四的内存里，但李四根本不知道数据什么时候写完。如果李四提前去读内存，可能读到一半的数据，导致错误。

所以流程必须是：

```
张三（写端）：                          李四（读端）：

  写入数据到李四内存                     一直等着门铃响
         │                                   │
         ▼                                   │
  摁门铃 ─────────── 信号 ──────────►   门铃响了！
  (NotifyRecord)                      (NotifyWait 收到)
                                           │
                                           ▼
                                      安全地去读数据
                                      （数据肯定写完了）
```

#### 技术上是怎么回事？

`HcommChannelNotifyRecordOnThread` 底层做的事情其实很简单：

它通过通信通道向对端发送一个**"通知信号"**——这不是数据传输，而是一个轻量级的同步标记，携带了远端的 Notify ID 作为"暗号"。

对端调用 `HcommChannelNotifyWaitOnThread` 时，就在自己的通知队列里不停地翻找，直到找到那个对得上的暗号，就知道"哦，前序操作已经完成了"。

在 AICPU_TS 引擎中，这个过程通过 **TransportLite** 的 `Post` 接口完成——AI CPU 构造一个 Notify Task 描述符写入 TS 调度队列，TS 硬件调度器负责将其异步发送到对端。

#### 与 `WriteWithNotify` 的区别

`HcommChannelNotifyRecordOnThread` 是"写和通知分离"的用法：

| | WriteWithNotify（一体式） | Write + NotifyRecord（分离式） |
|---|---|---|
| 操作次数 | 1 次 API 调用 | 2 次 API 调用 |
| 灵活性 | 低，写和通知必须绑定 | 高，可以在中间插入其他操作 |
| 适用场景 | 简单的写完即通知 | 复杂的编排：写 A → 写 B → 本地计算 → Fence → 通知 |

分离式的优势在于，你可以在写和通知之间插入更多操作：

```c
HcommWriteOnThread(thread, channel, bufA, srcA, lenA);  // 写第一块数据
HcommLocalCopyOnThread(thread, tmp, src, len);          // 做点本地计算
HcommWriteOnThread(thread, channel, bufB, srcB, lenB);  // 写第二块数据
HcommChannelFenceOnThread(thread, channel);             // 等所有写都完成
HcommChannelNotifyRecordOnThread(thread, channel, 0);   // 最后才通知
```

#### 典型应用场景：两个 NPU 之间发一段梯度数据

```
时间线 ────────────────────────────────────────────────►

NPU-A（发送端）：
  HcommWriteOnThread(数据, 1MB)
       │  "把 1MB 梯度数据 RDMA 写到 NPU-B 的内存"
       │
  HcommChannelNotifyRecordOnThread(channel, notifyIdx=0)
       │  "写完数据了，给 NPU-B 发个通知信号"
       │  "底层：发一个 RDMA Write IMM，imm_data=notifyId"
       │
       ▼

NPU-B（接收端）：
  在另一个线程上：
  HcommChannelNotifyWaitOnThread(channel, notifyIdx=0, timeout)
       │  "一直等，等到信号到达为止"
       │
       ▼
  收到通知！开始处理梯度数据
```

> **一句话总结**：`HcommChannelNotifyRecordOnThread` 就是通信通道上的"门铃"——告诉对端"你等的东西已经就位了，可以安全读取"。

### 3.3 参数说明

| 参数 | 说明 |
|------|------|
| `thread` | 通信线程句柄，通过 `HcclThreadAcquire` 获取 |
| `channel` | 通信通道句柄，通过 `HcclChannelAcquire` 或 `HcommChannelCreate` 获取 |
| `remoteNotifyIdx` | 通信通道**另一端**的 Notify 索引，范围 [0, notifyNum) |

### 3.4 调用链分析（AICPU_TS）

```
HcommChannelNotifyRecordOnThread
  ├── AddThread(thread)                        // 注册线程到 LaunchContext
  ├── threadPtr->IsDeviceA5() ?
  │     ├── YES → transportLitePtr->Post(remoteNotifyIdx, *streamLitePtr)
  │     │          └── 写 Notify Task 描述符 → TS 调度队列
  │     │          └── TS 硬件调度器异步发送到对端
  │     └── NO  → HcclRemoteNotifyRecord(stream, channel, remoteNotifyIdx)
  │                └── 旧版 Transport 路径（Atlas A2/A3）
  └── return
```

### 3.5 AICPU_TS (A5) 实现细节

**文件**：[src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc:832](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L832)

```cpp
int32_t HcommChannelNotifyRecordOnThread(ThreadHandle thread, ChannelHandle channel, uint32_t remoteNotifyIdx)
{
    AddThread(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);

    if (threadPtr->IsDeviceA5()) {
        auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
        auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());
        // A5 设备通过 TransportLite 的 Post 接口下发 Notify
        transportLitePtr->Post(remoteNotifyIdx, *streamLitePtr);
    } else {
        Stream *stream = GetStream(thread);
        ret = HcclRemoteNotifyRecord(stream, reinterpret_cast<void *>(channel), remoteNotifyIdx);
    }
}
```

### 3.6 核心流程图

```
┌──────────────────────────────────────────────────────────────┐
│          HcommChannelNotifyRecordOnThread (AICPU_TS)         │
│                         │                                    │
│                         ▼                                    │
│                  AddThread(thread)                            │
│                   注册线程上下文                               │
│                         │                                    │
│                         ▼                                    │
│                 IsDeviceA5() ?                               │
│                    │        │                                │
│                    ▼        ▼                                │
│                  YES       NO                                │
│                    │        │                                │
│                    ▼        ▼                                │
│          TransportLite   HcclRemoteNotifyRecord              │
│            ::Post()      (旧版 Transport 路径)                │
│                    │                                         │
│                    ▼                                         │
│         构造 Notify Task 描述符                               │
│         写入 TS 调度队列 (SQ)                                 │
│                    │                                         │
│                    ▼                                         │
│         TS 硬件调度器取走 Task                                │
│         异步发送 Notify 到对端                                │
│                    │                                         │
│                    ▼                                         │
│          对端收到通知信号                                     │
│         (对端 NotifyWait 可检测到)                            │
└──────────────────────────────────────────────────────────────┘
```

### 3.7 约束与说明

- 需配合 `HcommChannelNotifyWaitOnThread` 使用
- `remoteNotifyIdx` 必须小于通信通道另一端的 Notify 数量
- Channel 创建时的 `notifyNum` 需大于 0
- 本文聚焦 AICPU_TS 引擎实现（Device 侧调用），CPU RoCE 场景下 thread 传入 0 即可
- 支持通信协议：UBC_TP、UBC_CTP、UBoE

---

## 4. HcommChannelNotifyWaitOnThread

### 4.1 声明与功能

**文件**：[include/hcomm_primitives.h:427](../../../include/hcomm_primitives.h#L427)

```c
int32_t HcommChannelNotifyWaitOnThread(ThreadHandle thread, ChannelHandle channel, uint32_t localNotifyIdx, uint32_t timeout);
```

**功能**：等待同步信号，阻塞等待指定 Channel 上的 Notify 完成。

### 4.2 参数说明

| 参数 | 说明 |
|------|------|
| `thread` | 通信线程句柄 |
| `channel` | 通信通道句柄 |
| `localNotifyIdx` | 本地 Notify 索引，范围 [0, notifyNum) |
| `timeout` | 超时时间（秒）。0=永久等待；>0=配置超时时间 |

### 4.3 调用链分析（AICPU_TS）

```
HcommChannelNotifyWaitOnThread
  ├── AddThread(thread)                        // 注册线程到 LaunchContext
  ├── threadPtr->IsDeviceA5() ?
  │     ├── YES → transportLitePtr->WaitWithTimeout(localNotifyIdx, *streamLitePtr, timeOut)
  │     │          └── TransportLite 阻塞等待，TS 轮询/Task 完成回调
  │     └── NO  → HcclRemoteNotifyWait(stream, channel, localNotifyIdx, timeOut)
  │                └── 旧版 Transport 路径（轮询 DPU Notify）
  └── return
```

### 4.4 AICPU_TS (A5) 实现细节

- 需配合 `HcommChannelNotifyRecordOnThread` 使用
- `localNotifyIdx` 必须小于本端通信通道的 Notify 数量
- `timeout` 对 CPU RoCE 场景必须 > 0
- AICPU_TS 场景 `timeout=0` 表示永久等待

---

## 5. HcommWriteWithNotifyOnThread

### 5.1 声明与功能

**文件**：[include/hcomm_primitives.h:260](../../../include/hcomm_primitives.h#L260)

```c
int32_t HcommWriteWithNotifyOnThread(ThreadHandle thread, ChannelHandle channel, void *dst, const void *src, uint64_t len, uint32_t remoteNotifyIdx);
```

**功能**：向 Channel 上的指定内存写数据，将 src 中的 len 字节数据写入 dst，并向 dst 所在节点发送同步信号。异步接口。

### 5.2 参数说明

| 参数 | 说明 |
|------|------|
| `thread` | 通信线程句柄 |
| `channel` | 通信通道句柄 |
| `dst` | 目的内存地址（对端通信内存） |
| `src` | 源内存地址（本端通信内存） |
| `len` | 数据长度（字节） |
| `remoteNotifyIdx` | 通信通道另一端的 Notify 索引 |

### 5.3 调用链分析（AICPU_TS）

```
HcommWriteWithNotifyOnThread
  ├── CHK_PTR_NULL(dst); CHK_PTR_NULL(src)       // 数据指针校验
  ├── AddThread(thread)                            // 注册线程上下文
  ├── threadPtr->IsDeviceA5() ?
  │     ├── YES → BuildLocRmaBufferLite(src, len)  // 构建本地 RMA 描述符
  │     │          transportLitePtr->WriteWithNotify(
  │     │            locRmaBuf, rmtBuf, withNotify, *streamLitePtr)
  │     │          └── 构造 WRITE_WITH_NOTIFY Task → TS 调度队列
  │     └── NO  → HcclRemoteWriteWithNotify(...)   // 旧版 Transport 路径
  └── return
```

### 5.4 AICPU_TS (A5) 实现细节

**文件**：[src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc:549](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L549)

```cpp
if (threadPtr->IsDeviceA5()) {
    auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
    auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());

    // 1. 构建本地 RMA 缓冲区描述符（查内存注册表，填充 addr/size/lkey）
    Hccl::RmaBufferLite locRmaBuf;
    ret = transportLitePtr->BuildLocRmaBufferLite(reinterpret_cast<uintptr_t>(src), len, locRmaBuf);

    // 2. 构造远端缓冲区描述符（只需 addr+size）
    const Hccl::Buffer rmtBuf{reinterpret_cast<uintptr_t>(dst), len};

    // 3. 打包通知信息（类型 NORMAL + 远端索引）
    Hccl::WithNotifyIn withNotify{Hccl::TransportNotifyType::NORMAL, remoteNotifyIdx};

    // 4. 下发一体式 Task：写数据 + 发通知
    transportLitePtr->WriteWithNotify(locRmaBuf, rmtBuf, withNotify, *streamLitePtr);
}
```

**关键机制**：

1. `BuildLocRmaBufferLite`：将本地 src 地址构建为 RMA 缓冲区描述符（含地址、长度、访问密钥 lkey），查内存注册表填充
2. `Buffer rmtBuf`：远端描述符只需 addr+len，远端 rkey 由 Channel 管理
3. `WithNotifyIn`：封装通知类型（NORMAL）和远端通知索引
4. `WriteWithNotify`：将"写数据 + 发通知"封装为一个 `WRITE_WITH_NOTIFY` Task 描述符，写入 TS 调度队列
5. TS 硬件取走 Task → 从本地读 len 字节 → RDMA Write 到远端 → 发送 Notify 信号

### 5.5 数据流示意图

```
┌─────────────────────────────────────────────────────────────────┐
│                    WriteWithNotify 数据流 (AICPU_TS)             │
├─────────────────────────────────────────────────────────────────┤
│                                                                  │
│  ┌──────────────────────────────────────────────────────┐       │
│  │                    数据缓冲区                          │       │
│  │  ├─────────────────────────────────────────────────┤       │
│  │  │             整块数据 + Notify 标记                │       │
│  │  └─────────────────┬───────────────────────────────┘       │
│  │                    │   TransportLite::WriteWithNotify       │
│  │                    ▼                                        │
│  │             Task 描述符                                     │
│  │    ┌─────────────────────────────────────┐                  │
│  │    │  · 操作类型: WRITE_WITH_NOTIFY      │                  │
│  │    │  · 源地址/长度/lkey                  │                  │
│  │    │  · 目的地址/rkey                     │                  │
│  │    │  · Notify 类型/索引                  │                  │
│  │    └─────────────┬───────────────────────┘                  │
│  │                  │                                         │
│  │                  ▼                                         │
│  │          TS 调度队列 (SQ)                                   │
│  │                  │                                         │
│  │                  ▼                                         │
│  │          TS 调度器分发                                      │
│  │      ┌──────────┼──────────┐                               │
│  │      ▼          ▼          ▼                               │
│  │   SDMA/网卡  SDMA/网卡  SDMA/网卡                           │
│  │      │          │          │                               │
│  │      └──────────┴──────────┘                               │
│  │                  │                                         │
│  │                  ▼                                         │
│  │         对端 Device 内存 + Notify 信号                       │
│  └──────────────────────────────────────────────────────────────┘
│                                                                  │
│  ⚡ 单个 Task 描述符同时描述"数据搬移"和"通知发送"               │
│  ⚡ TS 硬件负责调度，不占 AI CPU 计算核                           │
└─────────────────────────────────────────────────────────────────┘
```

### 5.6 约束说明

- 需配合 `HcommChannelNotifyWaitOnThread` 使用
- 仅支持 AICPU_TS 模式（Device 侧调用）
- 支持协议：UBC_TP、UBC_CTP 等

---

## 6. HcommWriteWithNotifyNbiOnThread

### 6.1 声明与功能

**文件**：[include/hcomm_primitives.h:340](../../../include/hcomm_primitives.h#L340)

```c
int32_t HcommWriteWithNotifyNbiOnThread(ThreadHandle thread, ChannelHandle channel, void *dst, const void *src, uint64_t len, uint32_t remoteNotifyIdx);
```

**功能**：带通知的单边写操作（非阻塞版）。将 src 中 len 字节数据写入 dst，并发送同步信号。NBI = Non-Blocking Immediate / Non-Blocking Interface。

### 6.2 参数说明

| 参数 | 说明 |
|------|------|
| `thread` | 通信线程句柄，当前无作用，传入 0 即可 |
| `channel` | 通信通道句柄 |
| `dst` | 目的内存地址（对端通信内存） |
| `src` | 源内存地址（本端通信内存） |
| `len` | 数据长度（字节） |
| `remoteNotifyIdx` | 通信通道另一端的 Notify 索引 |

### 6.3 调用链分析

```
HcommWriteWithNotifyNbiOnThread
  ├── [AICPU_TS 端] → 返回 HCCL_E_NOT_SUPPORT
  │     └── 此接口在 AICPU_TS 引擎下不支持
  └── [CPU RoCE 端] → channelPtr->WriteWithNotify(...)
        └── 使用 `COMM_ENGINE_CPU` + `COMM_PROTOCOL_ROCE`
```

### 6.4 AICPU_TS 侧行为

此接口在 AICPU_TS 引擎（Device 侧）直接返回 `HCCL_E_NOT_SUPPORT`：

```cpp
// aicpu_ts_primitives_c_adpt.cc:796
int32_t HcommWriteWithNotifyNbiOnThread(...)
{
    return HCCL_E_NOT_SUPPORT;  // AICPU_TS 不支持 NBI 语义
}
```

原因：AICPU_TS 引擎通过 TS Task 描述符下发，本身即为异步非阻塞语义。如需显式确认写操作完成，应使用 `HcommChannelFenceOnThread`。

### 6.5 与普通版本的区别

| 特性 | `HcommWriteWithNotifyOnThread` | `HcommWriteWithNotifyNbiOnThread` |
|------|-------------------------------|----------------------------------|
| AICPU_TS 支持 | ✅ 完整支持（TransportLite） | ❌ 返回 NOT_SUPPORT |
| CPU RoCE 支持 | ✅ 通过 HcclRemoteWriteWithNotify | ✅ 通过 HostCpuRoceChannel |
| 完成保证 | TS Task 描述符异步执行 | 需配合 Fence 确认完成 |
| 使用建议 | Device 侧首选 | CPU RoCE 场景专用 |

### 6.6 约束说明

- AICPU_TS 引擎下**不支持此接口**，请使用 `HcommWriteWithNotifyOnThread`

---

## 7. HcommWriteReduceWithNotifyOnThread

### 7.1 声明与功能

**文件**：[include/hcomm_primitives.h:277](../../../include/hcomm_primitives.h#L277)

```c
int32_t HcommWriteReduceWithNotifyOnThread(ThreadHandle thread, ChannelHandle channel, void *dst,
    const void *src, uint64_t count, HcommDataType dataType, HcommReduceOp reduceOp, uint32_t remoteNotifyIdx);
```

**功能**：将 src 中数据与 dst 中数据进行 reduceOp 归约操作，结果写入 dst，并发送同步信号。即 RDMA Write + Reduce + Notify 的三合一操作。

### 7.2 参数说明

| 参数 | 说明 |
|------|------|
| `thread` | 通信线程句柄 |
| `channel` | 通信通道句柄 |
| `dst` | 目的内存地址（同时作为 Reduce 输入输出） |
| `src` | 源内存地址 |
| `count` | 元素个数 |
| `dataType` | 数据类型（FP32、FP16、INT8、INT16、INT32、BFP16 等） |
| `reduceOp` | 归约操作（SUM、MAX、MIN） |
| `remoteNotifyIdx` | 通信通道另一端的 Notify 索引 |

### 7.3 调用链分析

```
HcommWriteReduceWithNotifyOnThread
  ├── [ENABLE_EXPERIMENTAL] → PluginChannelWriteReduceWithNotify(channel, thread, ...)
  ├── [A5 - AICPU_TS]
  │     ├── transportLitePtr->BuildLocRmaBufferLite(...)
  │     ├── CheckDataTypeAndReduceOp(dataType, reduceOp)  // 类型检查
  │     └── transportLitePtr->WriteReduceWithNotify(locRmaBuf, rmtBuf, reduceIn, withNotify, *streamLitePtr)
  └── [其他]
        └── HCCL_E_NOT_SUPPORT (CPU 端不支持)
```

### 7.4 A5 实现细节

**文件**：[src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc:596](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L596)

```cpp
// A5 设备实现
if (threadPtr->IsDeviceA5()) {
    auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
    auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());

    // 构建本地 RMA 缓冲区描述
    Hccl::RmaBufferLite locRmaBuf;
    ret = transportLitePtr->BuildLocRmaBufferLite(reinterpret_cast<uintptr_t>(src), len, locRmaBuf);
    const Hccl::Buffer rmtBuf{reinterpret_cast<uintptr_t>(dst), len};

    // 校验数据格式和归约操作
    ret = CheckDataTypeAndReduceOp(dataType, reduceOp);
    Hccl::ReduceIn reduceIn{mapHcommDataTypeToA5.at(dataType), mapHcommReduceOpToA5.at(reduceOp)};

    // 携带 Notify 信息
    Hccl::WithNotifyIn withNotify{Hccl::TransportNotifyType::NORMAL, remoteNotifyIdx};

    // 下发 Write + Reduce + Notify 任务
    transportLitePtr->WriteReduceWithNotify(locRmaBuf, rmtBuf, reduceIn, withNotify, *streamLitePtr);
}
```

### 7.5 核心流程图

```
┌──────────────────────────────────────────────────────────────┐
│         HcommWriteReduceWithNotifyOnThread                   │
│                         │                                    │
│                         ▼                                    │
│                  参数校验 + 线程注册                           │
│                         │                                    │
│                         ▼                                    │
│              ┌──────────────────────┐                         │
│              │   A5 (AICPU_TS)     │  ── 其他 → NOT_SUPPORT  │
│              └──────────┬───────────┘                         │
│                         ▼                                    │
│          BuildLocRmaBufferLite(src, len)                      │
│                         │                                    │
│                         ▼                                    │
│          CheckDataTypeAndReduceOp(type, op)                   │
│                         │                                    │
│                         ▼                                    │
│          TransportLite::WriteReduceWithNotify(                │
│            locRmaBuf, rmtBuf,                                │
│            reduceIn,             // {dataType, reduceOp}      │
│            withNotify,           // {NOTIFY_TYPE, idx}        │
│            *streamLitePtr        // 任务流                    │
│          )                                                    │
│                         │                                    │
│                         ▼                                    │
│          对端硬件: 读远端数据 → Reduce → 写结果 + 通知        │
└──────────────────────────────────────────────────────────────┘
```

### 7.6 约束说明

- 仅支持 Ascend 950PR/950DT，AICPU_TS 模式（Device 侧调用）
- 支持数据类型：int8/int16/int32/uint8/uint16/uint32/float16/float32/bfp16
- 支持 Reduce 操作：SUM/MAX/MIN
- 需配合 `HcommChannelNotifyWaitOnThread` 使用

---

## 8. HcommChannelFenceOnThread

### 8.1 声明与功能

**文件**：[include/hcomm_primitives.h:497](../../../include/hcomm_primitives.h#L497)

```c
int32_t HcommChannelFenceOnThread(ThreadHandle thread, ChannelHandle channel);
```

**功能**：在指定通信线程和通信通道上插入内存屏障操作，确保屏障前的通道读写操作在屏障后的通道读写操作之前完成。

### 8.2 调用链分析（AICPU_TS）

```
HcommChannelFenceOnThread
  ├── threadPtr->IsDeviceA5() ?
  │     ├── YES → ubTransportLitePtr->Fence()
  │     │          └── UbTransportLite 插入屏障点，阻塞直到前序 Task 全部完成
  │     └── NO  → HCCL_E_NOT_SUPPORT
  │                └── Atlas A3/A2 系列不支持
  └── return
```

### 8.3 AICPU_TS (A5) 实现细节

**文件**：[src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc:997](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L997)

```cpp
int32_t HcommChannelFenceOnThread(ThreadHandle thread, ChannelHandle channel)
{
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    if (threadPtr->IsDeviceA5()) {
        auto *const ubTransportLitePtr = reinterpret_cast<Hccl::UbTransportLiteImpl *>(channel);
        // A5 设备通过 UbTransportLite 的 Fence 接口实现屏障
        CHK_RET(ubTransportLitePtr->Fence());
    }
    return HCCL_SUCCESS;
}
```

**关键机制**：

1. `UbTransportLiteImpl::Fence()` 在 TS 调度队列中插入一个屏障点
2. 该屏障确保之前所有下发的 Task 描述符（Write/Read/Reduce）全部执行完成后，才允许后续 Task 执行

### 8.4 Fence 机制示意图

```
┌────────────────────────────────────────────────────────────┐
│          HcommChannelFenceOnThread (AICPU_TS)               │
├────────────────────────────────────────────────────────────┤
│                                                             │
│  TS 调度队列 (SQ):                                          │
│                                                             │
│  ┌──────────────────────────────────────────────────┐      │
│  │ Task 1: Write(addrA, lenX)                       │      │
│  │ Task 2: Write(addrB, lenY)                       │      │
│  │ Task 3: WriteReduce(addrC, countD, SUM)          │      │
│  │                                                  │      │
│  │ ════════════════ FENCE ═══════════════════════   │      │
│  │                                                  │      │
│  │ Task 4: Read(addrE, lenZ)  ← 等 Task 1~3 完成   │      │
│  │ Task 5: NotifyRecord(idx)  ← 等 Task 1~3 完成   │      │
│  └──────────────────────────────────────────────────┘      │
│                                                             │
│  TS 硬件保证:                                                │
│  ✅ 前序 Task (1~3) 全部执行完毕                             │
│  ✅ 后续 Task (4,5) 获得一致的内存视图                        │
│                                                             │
└────────────────────────────────────────────────────────────┘
```

### 8.5 约束说明

- Ascend 950PR/950DT：支持 AICPU_TS 侧调用（`UbTransportLiteImpl::Fence()`）
- Atlas A3/A2 系列：不支持该接口
- Fence 作用域为单个 Channel，不影响其他 Channel 上的操作
- CPU RoCE 场景下 thread 传入 0 即可（通过 `HostCpuRoceChannel::ChannelFence()` 实现，本文不展开）

---

## 9. 应用场景与编排模式

### 9.1 集合通信场景：Point-to-Point 数据交换

```c
// ── 两端使用 Channel 进行点对点通信 ──

// 共同步骤：
// 1. 申请通信线程
HcclThreadAcquire(comm, engine, threadNum, notifyNumPerThread, &thread);

// 2. 申请通信通道
HcclChannelDescInit(&channelDesc, channelNum);
HcclChannelAcquire(comm, engine, &channelDesc, channelNum, &channel);

// 3. 获取通信内存
HcclGetHcclBuffer(comm, &localBuffer, &localBufferSize);
HcclChannelGetHcclBuffer(comm, channel, &remoteBuffer, &remoteBufferSize);

// ── 写端 ──
// 4a. 带通知写
HcommWriteWithNotifyOnThread(thread, channel, remoteBuffer, localBuffer, len, rmtNotifyIdx);

// ── 读端 ──
// 4b. 等待通知
HcommChannelNotifyWaitOnThread(thread, channel, lclNotifyIdx, notifyTimeout);

// 5. 读端读取数据（数据已在 remoteBuffer 中）
// ...
```

### 9.2 Host RoCE H2D 场景

**文件**：[docs/zh/api_ref/comm_opdev/data_plane_api/cpu-cpu_ts-aicpu_ts/communication_operations/HcommChannelFenceOnThread.md](../../docs/zh/api_ref/comm_opdev/data_plane_api/cpu-cpu_ts-aicpu_ts/communication_operations/HcommChannelFenceOnThread.md)

```c
// ── Server 端（接收端，Device 内存） ──
// 创建 Endpoint、注册 Device 内存、导出内存描述...

// 创建 Channel (engine=COMM_ENGINE_CPU, protocol=COMM_PROTOCOL_ROCE, role=SERVER)
HcommChannelCreate(serverEndpointHandle, COMM_ENGINE_CPU, &channelDesc, 1, &serverChannel);

// ── Client 端（发送端，Host 内存） ──
// 创建 Endpoint、注册 Host 内存、导入 Server 内存描述...

// 创建 Channel (engine=COMM_ENGINE_CPU, protocol=COMM_PROTOCOL_ROCE, role=CLIENT)
HcommChannelCreate(clientEndpointHandle, COMM_ENGINE_CPU, &channelDesc, 1, &clientChannel);

// 带通知写（NBI 非阻塞版本）
HcommWriteWithNotifyNbiOnThread(0, clientChannel, importedServerDeviceMem.addr, clientHostMem.addr, dataLen);

// Fence：等待写操作完成
HcommChannelFenceOnThread(0, clientChannel);
```

### 9.3 Reduce 聚合场景

```c
// ── 多节点 Reduce 聚合 ──
// 节点 A 数据归约到节点 B，并通知

// 节点 A 调用：
void *localBuffer;   // 本端数据
void *remoteBuffer;  // 对端数据
uint64_t count = len / sizeof(float);

HcommWriteReduceWithNotifyOnThread(thread, channel,
    remoteBuffer, localBuffer, count,
    HCOMM_DATA_TYPE_FP32, HCOMM_REDUCE_SUM, rmtNotifyIdx);

// 节点 B 调用：
HcommChannelNotifyWaitOnThread(thread, channel, lclNotifyIdx, timeout);
// 此时 remoteBuffer 中已包含 SUM 归约结果
```

### 9.4 生产者-消费者同步模式

```
┌─────────────┐          Channel          ┌─────────────┐
│  生产者      │──────────────────────────▶│  消费者      │
│  (Producer)  │                          │  (Consumer)  │
│              │    WriteWithNotify       │              │
│  ┌────────┐  │    + NotifyRecord        │  ┌────────┐  │
│  │ 内存 A  │──┤─────────────────────────▶│  │ 内存 A │  │
│  └────────┘  │                          │  └────────┘  │
│              │                          │              │
│  ┌────────┐  │    NotifyWait            │  ┌────────┐  │
│  │ 内存 B  │◀─┤─────────────────────────│  │ 内存 B │  │
│  └────────┘  │                          │  └────────┘  │
│              │    ChannelFence          │              │
│              │══════════════════════════▶│              │
└─────────────┘                          └─────────────┘

时序:
Producer: WriteWithNotify(数据+通知) ──┐
                                       ├── (网络传输) ──▶ Consumer: NotifyWait(收到通知)
Producer: ChannelFence(等待所有完成)    │                 Consumer: Read(使用数据)
                                       │
Producer: NotifyRecord(发送下一轮通知)  ◀── Consumer: Write(反馈)
```

---

## 10. 总结与约束

### 10.1 API 选择建议

| 场景 | 推荐 API 组合 (AICPU_TS) |
|------|--------------|
| 简单点对点写，需通知对端 | `WriteWithNotifyOnThread` + `NotifyWaitOnThread` |
| 数据需归约后再通知对端 | `WriteReduceWithNotifyOnThread` + `NotifyWaitOnThread` |
| 写和通知分离（灵活编排） | `WriteOnThread` + `NotifyRecordOnThread` + `NotifyWaitOnThread` |
| 需要确认所有操作完成 | 在任意组合后加 `ChannelFenceOnThread` |
| 批量多个传输操作 | `BatchTransferOnThread` |

### 10.2 统一约束汇总（AICPU_TS 引擎）

| 约束项 | 说明 |
|--------|------|
| 设备支持 | 950PR/950DT 全支持；A3/A2 仅支持 NotifyRecord/NotifyWait |
| 通信引擎 | AICPU_TS（Device 侧调用） |
| 通信协议 | UBC_TP、UBC_CTP、UBoE（视具体 API 而定） |
| 线程参数 | 必须有效，通过 `HcclThreadAcquire` 获取 |
| Notify 数量 | Channel 创建时 notifyNum 需 > 0 |
| Notify 索引 | remoteNotifyIdx/localNotifyIdx 需 < notifyNum |
| 同步关系 | NotifyRecord/WriteWithNotify 需配合 NotifyWait 使用 |
| Fence 作用域 | 作用于单个 Channel，不影响其他 Channel |
| 内存类型 | Device 内存（HBM），通过 `HcclGetHcclBuffer` 获取 |

> CPU RoCE 引擎（Host 侧）的约束差异参见 1.6 节的对比表，本文各 API 实现细节章节以 AICPU_TS 为主。

### 10.3 实现架构小结（AICPU_TS 聚焦）

```
┌───────────────────────────────────────────────────────────┐
│                   应用层 / 算子层                           │
├───────────────────────────────────────────────────────────┤
│                     HCOMM Primitives API                    │
│    (hcomm_primitives.h: 六大 API 声明)                      │
├───────────────────────────────────────────────────────────┤
│                AICPU_TS 适配层                              │
│    (aicpu_ts_primitives_c_adpt.cc)                         │
│    · AddThread(thread) — 注册线程上下文                    │
│    · IsDeviceA5() 分支 — 分发到不同实现                    │
├────────────────────────┬──────────────────────────────────┤
│                        ▼                                    │
│            TransportLite 实现                               │
│    · BaseTransportLiteImpl::WriteWithNotify()               │
│    · BaseTransportLiteImpl::WriteReduceWithNotify()         │
│    · BaseTransportLiteImpl::Post()                          │
│    · BaseTransportLiteImpl::WaitWithTimeout()               │
│    · UbTransportLiteImpl::Fence()                            │
├────────────────────────────────────────────────────────────┤
│                        ▼                                    │
│            TS Task 描述符 → TS 调度队列 (SQ)                │
│            TS 硬件调度器 → SDMA/网卡/执行器                  │
└────────────────────────────────────────────────────────────┘
```

### 10.4 相关代码文件

| 文件 | 内容 |
|------|------|
| [include/hcomm_primitives.h](../../../include/hcomm_primitives.h) | API 声明、数据结构定义 |
| [src/base_comm/primitives/api_c_adpt/cpu_primitives_c_adpt.cc](../../../src/base_comm/primitives/api_c_adpt/cpu_primitives_c_adpt.cc) | CPU 端实现 |
| [src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc) | AICPU_TS 端实现 |
| [src/base_comm/resources/endpoint_pairs/channels/channel.h](../../../src/base_comm/resources/endpoint_pairs/channels/channel.h) | Channel 抽象基类 |
| [experimental/base_comm/channel/host_cpu_roce_channel.cc](../../../experimental/base_comm/channel/host_cpu_roce_channel.cc) | CPU RoCE Channel 实现 |
| [experimental/base_comm/channel/host_cpu_roce_channel.h](../../../experimental/base_comm/channel/host_cpu_roce_channel.h) | CPU RoCE Channel 头文件 |
| [experimental/base_comm/channel/channel.h](../../../experimental/base_comm/channel/channel.h) | experimental Channel 抽象基类 |
| [docs/zh/architecture/architecture-brief.md](../../docs/zh/architecture/architecture-brief.md) | HCCL 架构简介 |
| [docs/zh/architecture/diagrams/sync_mechanism.excalidraw.svg](../../docs/zh/architecture/diagrams/sync_mechanism.excalidraw.svg) | 同步机制示意图 |
| [test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommChannelNotifyRecordOnThread.cc](../../../test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommChannelNotifyRecordOnThread.cc) | 单元测试 |
| [test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommChannelNotifyWaitOnThread.cc](../../../test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommChannelNotifyWaitOnThread.cc) | 单元测试 |
| [test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommWriteWithNotifyOnThread.cc](../../../test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommWriteWithNotifyOnThread.cc) | 单元测试 |
| [test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommWriteWithNotifyNbiOnThread.cc](../../../test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommWriteWithNotifyNbiOnThread.cc) | 单元测试 |
| [test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommWriteReduceWithNotifyOnThread.cc](../../../test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommWriteReduceWithNotifyOnThread.cc) | 单元测试 |
| [test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommChannelFenceOnThread.cc](../../../test/ut/framework/communicator/impl/independent_op/data_api/ut_aicpu_ts_HcommChannelFenceOnThread.cc) | 单元测试 |

---

> **文档版本**: v1.0  
> **最后更新**: 2026-07-03  
> **相关文档**: [HCCL 架构概述](../architecture-brief.md) | [基础通信模块](../base_comm/README.md) | [数据面接口文档](../../api_ref/comm_opdev/data_plane_api/cpu-cpu_ts-aicpu_ts/communication_operations/)
