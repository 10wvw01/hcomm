# AICPU 通信代码流程梳理

> 本文基于 HCOMM 仓库源码，梳理 AICPU 通信引擎（`COMM_ENGINE_AICPU_TS`）的整体代码流程、核心接口与关键特性。配套阅读：[AI CPU 算子开发](./README.md)、[总体流程](./overall_flow.md)。

---

## 1. 概述

HCOMM 支持多种通信引擎，由 `CommEngine` 枚举区分（`include/hcomm_res_defs.h:110`）：

| 枚举值 | 取值 | 说明 |
| --- | ---: | --- |
| `COMM_ENGINE_CPU` | 0 | HOST CPU 引擎 |
| `COMM_ENGINE_CPU_TS` | 1 | HOST CPU TS 引擎 |
| `COMM_ENGINE_AICPU` | 2 | AICPU 引擎 |
| `COMM_ENGINE_AICPU_TS` | 3 | AICPU TS 引擎（本文主角） |
| `COMM_ENGINE_AIV` | 4 | AIV 引擎 |
| `COMM_ENGINE_CCU` | 5 | CCU 引擎 |

AICPU 通信的核心思路是：**Host 侧准备资源并把上下文序列化拷贝到 Device，然后下发 AICPU Kernel；Kernel 在 Device 的 AICPU 核上启动后，再做算法任务编排（数据搬运 + 同步）**。即 **Kernel 下发在前，任务编排在后**。

> 说明：`HcclThreadAcquire` 等接口内部通过 `ConvertEngineToTsType()`（`thread_c_adpt.cc:169`）把 `COMM_ENGINE_AICPU_TS` 归一为 `COMM_ENGINE_AICPU`，两者共用同一套底层管理逻辑，TS 后缀仅是调用方语义区分。

### 1.1 关于 “TS”（Task Scheduler）

引擎名中的 **TS = Task Scheduler（任务调度器）**，指昇腾芯片上专门负责任务调度的硬件单元及其固件（TSFW，TS Firmware）。带 `_TS` 后缀的引擎表示其执行模型为：**编排核心（AICPU 或 Host CPU）只负责把任务描述符入队，真正的硬件操作由 TS 调度器从任务队列中取出并驱动执行**。

| 引擎 | 含义 |
| --- | --- |
| `COMM_ENGINE_AICPU` | 任务由 AICPU 直接执行/管理 |
| `COMM_ENGINE_AICPU_TS` | AICPU 编排任务后，通过 **TS** 下发到硬件任务队列（RTSQ）调度执行 |
| `COMM_ENGINE_CPU_TS` | Host CPU 走 TS 调度路径 |

因此 AICPU 上的 `Hcomm*OnThread` 数据面原语**并不直接搬运数据**，而是构造 SQE（任务描述符）入队到 TS 管理的 **RTSQ（Runtime Task Schedule Queue）**，由 TS 硬件调度真正的 DMA / RDMA / Notify 操作。这正是第 6 节 Batch 模式“批量入队、统一刷新”的硬件基础。

代码层面的对应关系：

- **RTSQ 队列操作**：`aicpu_ts_thread.cc:231` 的 `rtsq->GetTaskId()`、`aicpu_ts_primitives_c_adpt.cc:1033/1041` 的 `QuerySqTail()` / `QuerySqHead()`——`HcommThreadJoin` 即通过轮询 RTSQ 的 `head == tail` 判断任务是否全部执行完成。
- **TS 交互接口**：`ts::APP_ABORT_KILL_FINISH` 等命名空间符号（`aicpu_communicator.cc:2830`）用于查询 TS 侧任务中止状态；NS 恢复（第 8 节）中 `StreamClean` 即轮询 TS 的 `OP_QUERY_ABORT_STATUS`。
- **异常上报**：任务异常监控发现异常 CQE 后，通过 `dlHalEschedSubmitEvent` 向 **TSFW** 发送 mbox 上报错误码。

---

## 2. 整体流程

```mermaid
sequenceDiagram
    participant H as Host 控制面
    participant RTS as RTS / 驱动
    participant K as AICPU Kernel (Device)
    participant D as Device 数据面

    Note over H: 1. 资源准备阶段
    H->>H: 查询拓扑、选择算法
    H->>H: HcclThreadAcquire (申请 Thread + Notify)
    H->>H: HcclChannelAcquire (建链, 各协议 Channel)
    H->>H: HcclEngineCtxCreate (Device 内存)
    H->>H: 构造资源 Context (host)
    H->>K: HcclEngineCtxCopy (hrtMemSyncCopy H2D)

    Note over H,K: 2. Kernel 下发阶段
    H->>K: Host Thread Record Notify (H2D 启动信号)
    H->>RTS: aclrtLaunchKernelWithConfig 下发 Kernel
    RTS->>K: 启动 AICPU Kernel
    H->>H: Host Thread 等待完成 Notify (阻塞)

    Note over K,D: 3. 任务编排阶段 (Device)
    K->>K: 反序列化资源 Context
    K->>D: HcommBatchModeStart(tag)
    K->>D: 等待 Host 启动 Notify
    K->>D: ExecOp: LocalCopy / Read / Write / Notify 编排
    K->>H: Record 完成 Notify (D2H)
    K->>D: HcommBatchModeEnd(tag) 刷新任务
```

---

## 3. Host 侧控制面流程

公开头文件位置：

| 头文件 | 作用 |
| --- | --- |
| `include/hccl/hccl_res.h` | Thread/Channel/EngineCtx 资源接口 |
| `include/hcomm_res_defs.h` | `CommEngine`、`CommProtocol`、`HcommChannelDesc`、`ThreadConfig` 等类型定义 |
| `include/hcomm_res.h` | Hcomm 层资源原语 |
| `include/hcomm_primitives.h` | 数据面原语（`Hcomm*OnThread` 系列） |
| `pkg_inc/hccl/hccl_res_expt.h` | 实验性扩展（`HcclThreadExportToCommEngine` 等） |

### 3.1 申请 Thread 与 Notify

```c
// include/hccl/hccl_res.h:149
HcclResult HcclThreadAcquire(HcclComm comm, CommEngine engine, uint32_t threadNum,
    uint32_t notifyNumPerThread, ThreadHandle *threads);
```

- 实现：`src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc:180`。
- 内部把 `COMM_ENGINE_AICPU_TS` 转成 `COMM_ENGINE_AICPU`，构造 `ThreadConfig[]` 后分派：
  - A5（DEV_TYPE_950）走 V2 路径 `engineResMgr->HcclThreadAcquireV2(...)`（`thread_c_adpt.cc:216`）。
  - 旧路径走 `engineResMgr.HcclThreadAcquire(...)`（`thread_c_adpt.cc:225`）。
- V2 实现：`ThreadMgr::HcclThreadAcquireV2`（`.../independent_op/resource/engine/thread_manager.cc:219`），按 `(engine, type)` 复用已有 Thread，不足时 `SupplementThread()` 创建 `AicpuTsThread` 并下发 `RunAicpuIndOpThreadInit` Kernel 完成 Device 侧初始化。

Thread 是单 rank 内任务的串/并行表达单元：同一 Thread 上任务串行，不同 Thread 上任务可并发。算法 Thread 通常由 1 个主 Thread + 若干从 Thread 组成，主从间用 **Thread Notify** 同步。

### 3.2 建立 Channel

```c
// include/hccl/hccl_res.h
static inline HcclResult HcclChannelDescInit(HcclChannelDesc *channelDesc, uint32_t descNum);   // :73
HcclResult HcclChannelAcquire(HcclComm comm, CommEngine engine,
    const HcclChannelDesc *channelDescs, uint32_t channelNum, ChannelHandle *channels);          // :197
HcclResult HcclChannelGetHcclBuffer(HcclComm comm, ChannelHandle channel,
    void **buffer, uint64_t *size);                                                              // :208
HcclResult HcclGetHcclBuffer(HcclComm comm, void **buffer, uint64_t *size);                      // :118
```

- `HcclChannelAcquire` 实现：`src/coll_communicator_mgr/api_c_adpt/coll_comm_res_c_adpt.cc:437`，A5 走 `myRank->CreateChannels(...)`，旧路径走 `channelMgr.ChannelCommCreate(...)`。
- Channel 连接本 rank 与远端 rank，用于跨 rank 数据传输与同步。其同步资源称为 **Channel Notify**（如 ACK / DATA_SIGNAL）。

### 3.3 创建并序列化资源 Context

```c
HcclResult HcclEngineCtxCreate(HcclComm comm, const char *ctxTag, CommEngine engine,
    uint64_t size, void **ctx);                                                       // hccl_res.h:224
HcclResult HcclEngineCtxGet(HcclComm comm, const char *ctxTag, CommEngine engine,
    void **ctx, uint64_t *size);                                                      // hccl_res.h:236
HcclResult HcclEngineCtxCopy(HcclComm comm, CommEngine engine, const char *ctxTag,
    const void *srcCtx, uint64_t size, uint64_t dstCtxOffset);                        // hccl_res.h:249
```

底层内存与序列化实现在 `src/base_comm/primitives/api_c_adpt/hcomm_c_adpt.cc`：

- `HcommEngineCtxCreate`（:696）：AICPU/AICPU_TS/AIV 引擎用 `hrtMalloc` **直接分配 Device 内存**；CPU/CCU 用 `malloc`。
- `HcommEngineCtxCopy`（:736，**序列化关键步骤**）：AICPU 引擎用 `hrtMemSyncCopy(..., HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE)` 同步拷贝到 Device。

典型用法：
1. `HcclEngineCtxCreate(comm, tag, COMM_ENGINE_AICPU, sizeof(Ctx), &devPtr)` → Device 分配内存；
2. 在 Host 构造 Context 结构体；
3. `HcclEngineCtxCopy(...)` → H2D 拷贝；
4. Device Kernel 直接从 `devPtr` 读取。

### 3.4 Host 与 AICPU 控制 Thread 同步

`AicpuTsThread::HostInit()`（`aicpu_ts_thread.cc:319`）在 Host 侧分配 `rtStream` + N 个 `LocalNotify`；A5 上额外分配 1 个 `HOST_NOTIFY`（`:343-349`）作为 host↔device 控制同步信号。Thread 的 stream/notify ID 经 `GetUniqueId()` 序列化为二进制 blob，随 `ThreadMgrAicpuParam` 一并 `hrtMemSyncCopy` 到 Device，Device 侧 `AicpuTsThread::DeviceInit()`（`:361`）反序列化恢复。

控制同步遵循 **H2D record + Kernel + D2H record → host wait** 模式（见 `AicpuKernelLaunchDirect`，`hccl_kernel_launch_aicpu.cc:198`）。

---

## 4. Kernel 下发流程

### 4.1 Kernel 二进制加载

AICPU Kernel 以独立 `.so` 形式存在，由算子信息库 JSON 描述：

```json
{
  "CustomAicpuKernel": {
    "opInfo": {
      "opKernelLib": "AICPUKernel",
      "kernelSo": "<aicpu_kernel_so_name>",
      "functionName": "<aicpu_kernel_func_name>"
    }
  }
}
```

- A5 新路径：`AicpuBinaryHolder::Load()`（`.../ascend950/framework/communicator/aicpu/launch_device.cc:100`）加载 `ccl_kernel.json` → `libccl_kernel.so`，解析 `HcclKernelEntrance` / `HcclUpdateCommKernelEntrance` 两个入口。
- A3 旧路径：`HcclCommunicator::LoadAICPUKernel`（`hccl_communicator_device.cc:1166`）等加载 `opp/built-in/op_impl/aicpu/config/ccl_kernel.json`。

### 4.2 Kernel 下发

两个底层下发函数都在 `src/legacy/ascend910/common/launch_aicpu/launch_aicpu.cc`：

- `AicpuAclKernelLaunch`（:101，V1）：用 `aclrtKernelArgsInit/Append/Finalize` 组织参数，再 `aclrtLaunchKernelWithConfig(funcHandle, blockDim=1, stm, &cfg, argsHandle, nullptr)`，通过 `ACL_RT_LAUNCH_KERNEL_ATTR_TIMEOUT` 设置超时。
- `AicpuAclKernelLaunchV2`（:173，V2）：参数打平进 host buffer，`aclrtLaunchKernelWithHostArgs(...)`。

上层封装：`KernelLaunchAicpuCustom`（`aicpu_launch_manager.cc:28`）；管理类 Kernel 名包括 `RunAicpuIndOpThreadInit`、`RunAicpuThreadInit`、`RunAicpuThreadSupplementNotify`、`RunAicpuThreadDestroy` 等。

新 API 路径 `HcclAicpuKernelLaunch`（`hccl_kernel_launch_aicpu.cc:240`）→ `AicpuKernelLaunchDirect`，依次下发 `RunAicpuNotifyWait`（H→D 同步）、实际 P2P 执行 Kernel、`RunAicpuNotifyRecord`（D→H 同步），最后 host 阻塞在 `HcommThreadNotifyWaitOnThreadWithDefaultTimeout`。

### 4.3 Device 侧 Kernel 入口

`libccl_kernel.so` 导出（`.../aicpu/kernel_entrance.cc`）：

- `HcclKernelEntrance`（:43）：主入口。注册 profiling 回调 → 按 `commIdIndex` 查 `CommunicatorImplLite` → 关联 AICPU 通信管理器 → 等通信域空闲 → `LoadWithOpBasedMode(kernelParam)` 执行算法 → 释放锁。
- `HcclUpdateCommKernelEntrance`（:88）：NS 恢复路径，调 `UpdateComm`。

自定义算子 Kernel 入口形如（见 [op_dispatch.md](./op_dispatch.md)）：

```c
extern "C" unsigned int HcclLaunchP2PAicpuKernel(OpParam *param)
{
    HcommAcquireComm(param->commName);
    ThreadHandle thread = param->resCtx->threadHandle;
    HcommBatchModeStart(param->tag);
    HcommAclrtNotifyWaitOnThread(thread, param->resCtx->notifyIds[0], CUSTOM_TIMEOUT); // 等 Host 启动
    ExecOp(*param, param->resCtx);                                                     // 任务编排
    HcommAclrtNotifyRecordOnThread(thread, param->resCtx->notifyIds[1]);              // 通知 Host
    HcommBatchModeEnd(param->tag);
    HcommReleaseComm(param->commName);
    return 0;
}
```

---

## 5. 任务编排与数据面原语

数据面原语统一声明于 `include/hcomm_primitives.h`，AICPU 实现统一在 `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc`。每个原语内部分两条路径：

- **A5 路径**（`threadPtr->IsDeviceA5()`）：调用 `Hccl::BaseTransportLiteImpl` 或 `Thread::Local*` 虚函数，经 `StreamLite` → RTSQ。
- **旧路径（A3/非 A5）**：调用 `HcclLocal*` / `HcclRemote*`（`hccl_primitive_local.cc` / `hccl_primitive_remote.cc`），经 `DispatcherPub` / `Transport`。

### 5.1 本地操作

| 接口 | 签名 | 作用 | 实现 |
| --- | --- | --- | --- |
| `HcommLocalCopyOnThread` | `(thread, dst, src, len)` | 同设备异步拷贝 | `aicpu_ts.cc:106` |
| `HcommLocalReduceOnThread` | `(thread, dst, src, count, dataType, reduceOp)` | 本地归约（sum/max/min） | `aicpu_ts.cc:132` |

### 5.2 通信（远端）操作

| 接口 | 作用 | 实现 |
| --- | --- | --- |
| `HcommWriteOnThread` | 单边 RDMA write | `aicpu_ts.cc:429` |
| `HcommWriteReduceOnThread` | write + 远端原子归约 | `aicpu_ts.cc:472` |
| `HcommWriteWithNotifyOnThread` | write + 远端 notify（融合，A5） | `aicpu_ts.cc:546` |
| `HcommWriteReduceWithNotifyOnThread` | write-reduce + notify（A5） | `aicpu_ts.cc:593` |
| `HcommReadOnThread` | 单边 RDMA read | `aicpu_ts.cc:642` |
| `HcommReadReduceOnThread` | read + 本地归约 | `aicpu_ts.cc:685` |
| `HcommBatchTransferOnThread` | 批量异构传输描述符 | `aicpu_ts.cc:740` |
| `HcommChannelDrainOnThread` | 阻塞 drain，等待通道操作完成 | `aicpu_ts.cc:1064` |

> NBI（非阻塞下发）系列 `HcommWriteNbiOnThread` 等目前均返回 `HCCL_E_NOT_SUPPORT`。

### 5.3 同步原语

**Thread Notify（同设备线程间）：**

| 接口 | 作用 | 实现 |
| --- | --- | --- |
| `HcommThreadNotifyRecordOnThread` | record 目标 Thread 的 notify 槽 | `aicpu_ts.cc:164` |
| `HcommThreadNotifyWaitOnThread` | 等本 Thread 的 notify（带超时） | `aicpu_ts.cc:193` |
| `HcommThreadNotifyWaitOnThreadWithDefaultTimeout` | 默认超时版 | `aicpu_ts.cc:409` |

**Channel Notify（跨设备，经 transport）：**

| 接口 | 作用 | 实现 |
| --- | --- | --- |
| `HcommChannelNotifyRecordOnThread` | signal 远端 notify | `aicpu_ts.cc:829` |
| `HcommChannelNotifyWaitOnThread` | 等本地 notify（远端 signal） | `aicpu_ts.cc:865` |
| `HcommChannelNotifyWaitOnThreadWithDefaultTimeout` | 默认超时版 | `aicpu_ts.cc:388` |

**AclRt 裸 Notify（不经 transport，用于 host↔device 控制同步）：**

| 接口 | 作用 | 实现 |
| --- | --- | --- |
| `HcommAclrtNotifyRecordOnThread` | record 裸 notify id | `aicpu_ts.cc:220` |
| `HcommAclrtNotifyWaitOnThread` | 等裸 notify id | `aicpu_ts.cc:242` |

### 5.4 编排步骤（典型 Send / Receive）

Send 侧：
```c
HcommLocalCopyOnThread(threadHandle, localAddr, inputPtr, size);        // 1 拷到中转内存
HcommChannelNotifyRecordOnThread(threadHandle, channelHandle, 0);       // 2 通知接收端就绪
HcommChannelNotifyWaitOnThread(threadHandle, channelHandle, 1, 1800);   // 3 等接收端读完
```

Receive 侧：
```c
HcommChannelNotifyWaitOnThread(threadHandle, channelHandle, 0, 1800);          // 1 等发送端就绪
HcommReadOnThread(threadHandle, channelHandle, outputPtr, remoteAddr, size);   // 2 读远端数据
HcommChannelNotifyRecordOnThread(threadHandle, channelHandle, 1);              // 3 通知发送端读完
```

---

## 6. Batch 模式（任务编排核心特性）

```c
int32_t HcommBatchModeStart(const char *batchTag);   // hcomm_primitives.h:449
int32_t HcommBatchModeEnd(const char *batchTag);     // hcomm_primitives.h:457
```

两者都是 `HcommSetLaunchMode` 的薄封装（`aicpu_ts_primitives_c_adpt.cc:915/920`）：

```c
int32_t HcommBatchModeStart(const char *batchTag) { return HcommSetLaunchMode(batchTag, HCOMM_LAUNCH_MODE_BATCH); }
int32_t HcommBatchModeEnd(const char *batchTag)   { return HcommSetLaunchMode(batchTag, HCOMM_LAUNCH_MODE_EAGER); }
```

状态保存在线程局部 `thread_local LaunchContext g_threadLaunchCtx`（`launch_context.h`）：

- `HCOMM_LAUNCH_MODE_BATCH`：累积 Thread 句柄到 `threadVec_`，**只入队 SQE 不触发硬件执行**；
- `HCOMM_LAUNCH_MODE_EAGER`：`HcommBatchModeEnd` 时 `HandleDispatchAllStreams()` → 对累积的每个 Thread 调 `Thread::TryLaunchTask()`（A5）统一刷新提交；
- 默认 notify 等待超时 `NOTIFY_WAIT_TIMEOUT_DEFAULT = 1836` 秒。

意义：把编排期间的所有同步与搬运任务延迟到批结束时一次性下发，减少逐任务下发开销，并支持基于 `batchTag` 的 FFTS+ 子图复用。

通信域绑定：`HcommAcquireComm(commId)`（`aicpu_ts.cc:925`）把通信域 dispatcher 上下文绑定到当前 Thread；`HcommReleaseComm`（:968）解绑。

---

## 7. Channel 协议与传输层

### 7.1 协议枚举（`CommProtocol`，`hcomm_res_defs.h:124`）

| 枚举 | 值 | 说明 |
| --- | ---: | --- |
| `COMM_PROTOCOL_HCCS` | 0 | HCCS（机内缓存一致总线） |
| `COMM_PROTOCOL_ROCE` | 1 | RDMA over Converged Ethernet |
| `COMM_PROTOCOL_PCIE` | 2 | PCIe P2P |
| `COMM_PROTOCOL_SIO` | 3 | SIO |
| `COMM_PROTOCOL_UBC_CTP` | 4 | 华为统一总线 UBC_CTP |
| `COMM_PROTOCOL_UBC_TP` | 5 | 华为统一总线 UBC_TP |
| `COMM_PROTOCOL_UB_MEM` | 6 | UB_MEM |
| `COMM_PROTOCOL_UBOE` | 7 | UBoE（UB over Ethernet） |
| `COMM_PROTOCOL_HCCS_ONLY` | 8 | 一卡双 DIE 走 HCCS |

### 7.2 Host 侧 Channel 类（`src/base_comm/resources/endpoint_pairs/channels/aicpu/`）

全部继承抽象基类 `Channel`（`channel.h:81`）。`Channel::CreateChannel`（`channel.cc:30`）按 `engine + remoteEndpoint.protocol + 设备类型` 选择具体类：

| 协议 | 设备 | Channel 类 | HcommChannelKind |
| --- | --- | --- | --- |
| HCCS (0) | 任意 | `AicpuTsHccsChannel` | `AICPU_TS_HCCS (3)` |
| ROCE (1) | DEV_TYPE_950 | `AicpuTsRoceChannelV2` | `AICPU_TS_ROCE_V2 (7)` |
| ROCE (1) | 其他 | `AicpuTsRoceChannel` | `AICPU_TS_ROCE (2)` |
| PCIE (2) | 任意 | `AicpuTsP2pChannel` | — |
| UBC_CTP/TP (4/5) | 任意 | `AicpuTsUrmaChannel` | `AICPU_TS_URMA (1)` |
| UBOE (7) | 任意 | `AicpuTsUboeChannel` | `AICPU_TS_UBOE (6)` |

各 Channel 的数据面方法（Write/Read/Notify）在 Host 侧统一返回 `HCCL_E_NOT_SUPPORT`——实际数据搬运由 Device 侧 Kernel 驱动。Host 侧 Channel 主要负责建链（socket 控制面、QP/连接建立、内存注册与授权）并通过 `Serialize`/`H2DResPack` 把连接信息打包成 Device 内存 blob。

- `AicpuTsRoceChannelV2`：A5 上的新设计，直接管理裸 QP/CQ/SQ，状态机 `RdmaStatus`（INIT→SOCKET_OK→QP_CREATED→DATA_EXCHANGE→QP_MODIFIED→CONN_OK），`BuildAndGetDevChannelEntity`（:819）构建给 Kernel 消费的 `ChannelEntity` 连续内存。
- `AicpuTsUrmaChannel`：封装 `UbMemTransport`，支持 `Clean`/`Resume` 恢复。
- `AicpuTsUboeChannel`：直接管理 UB 连接，14 态异步状态机（含 EID 交换）。

### 7.3 Device 侧 Channel 管理与分发

- 抽象基类 `DevAicpuTsChannel`（`device/dev_aicpu_ts_channel.h:17`），含 `Create(blob, ...)` / `Destroy(handle)`。
- 单例 `DevAicpuTsChannelMgr`（`dev_aicpu_ts_channel_mgr.h:20`）按 `HcommChannelKind` 缓存工厂：ROCE→`DevAicpuTsRoceChannel`、HCCS→`DevAicpuTsHccsChannel`、ROCE_V2→`DevAicpuTsRoceChannelV2`。
- `AicpuChannelProcess`（`device/aicpu_channel_process.h:23`）是 Device 侧初始化分发器：URMA/UB 走 `InitUrmaChannel`→`UbTransportLiteImpl`；HCOMM 资源通道走 `InitHcommChannelRes`→ 按 kind 取工厂 `Create(blob, ...)` 反序列化重建 Device 侧 transport。

### 7.4 `endpoints` 与 `endpoint_pairs` 的职责边界

`src/base_comm/resources/endpoints` 和 `src/base_comm/resources/endpoint_pairs` 都属于通信资源层，但抽象粒度不同：

| 目录 | 核心抽象 | 粒度 | 主要职责 | 是否进入 AICPU 数据面 |
| --- | --- | --- | --- | --- |
| `endpoints` | `Endpoint` | 单端、本 rank 设备或 Host 网卡 | 管理本地通信端点上下文、RDMA/UB 等设备句柄、注册内存、server listen、内存 export/import/grant | 不直接进入 |
| `endpoint_pairs` | `EndpointPair` / `Channel` | 本端到远端的一条连接关系 | 管理一对 endpoint 的 socket 建链、Channel 创建、通知资源、远端内存信息交换、Channel 序列化和 Device 侧 handle 回填 | Channel/transport 进入 |

`Endpoint` 的职责定义在 `endpoints/endpoint.h:25`：它是通信设备端点的抽象，保存 `EndpointDesc`、`ctxHandle_` 和 `regedMemMgr_`，并提供 `RegisterMemory`、`MemoryExport`、`MemoryImport`、`ServerSocketListen` 等单端资源接口。具体实现由 `Endpoint::CreateEndpointBase` 按协议和位置选择，例如 ROCE + DEVICE 创建 `AicpuTsRoceEndpoint`，HCCS + DEVICE 创建 `AicpuTsHccsEndpoint`。

`EndpointPair` 的职责定义在 `endpoint_pairs/endpoint_pair.h:66`：它持有 `localEndpointDesc_` 和 `remoteEndpointDesc_`，管理这对端点之间的 socket 和 Channel。`EndpointPair::CreateChannel` 会调用 `HcommCollectiveChannelCreate`，最终进入 `ChannelProcess::CreateChannelsLoop`，再由 `Channel::CreateChannel(endpointHandle, engine, channelDesc, ...)` 根据 `CommEngine + remoteEndpoint.protocol + 设备类型` 创建具体 Channel。

资源流转可以概括为：

```text
Endpoint
  -> 提供本地端点描述、RDMA/设备句柄、注册内存管理、listen 能力
EndpointPair
  -> 组合 local/remote EndpointDesc，完成 socket 建链和 Channel 复用
Channel(host)
  -> 使用 EndpointHandle 读取本地 Endpoint 能力，建立 QP/notify/buffer 等连接资源
  -> Serialize/H2DResPack，把数据面所需连接信息打包到 Device
AicpuChannelProcess(device)
  -> 解析 blob，创建 Device 侧 transport，回填 ChannelHandle
Hcomm*OnThread(device data plane)
  -> 只拿 ChannelHandle 调 BaseTransportLiteImpl/UbTransportLiteImpl 等 transport
```

因此，当前 AICPU 数据面没有把 `endpoints` 目录下的 endpoint 对象或 endpoint 代码拷贝到 Device 侧执行。Endpoint 主要停留在 Host 控制面，用于资源准备、内存注册、监听和建链辅助。真正被拷贝到 Device 的是 Channel 侧序列化后的连接数据，例如 `ChannelProcess::LaunchChannelKernelCommon` 中 `H2DResPack` 生成的 buffer，或者 `LaunchCommonChannelKernel` 中 `Channel::Serialize` 生成的 device blob。

Device 侧 AICPU 数据面接口也印证了这一点：`HcommWriteOnThread`、`HcommReadOnThread`、`HcommChannelNotifyRecordOnThread`、`HcommChannelNotifyWaitOnThread` 等在 A5 路径中把 `ChannelHandle` 直接解释为 `Hccl::BaseTransportLiteImpl *` 或 `Hccl::UbTransportLiteImpl *`，随后调用 `Write`、`Read`、`Post`、`WaitWithTimeout` 等 transport 方法；这里不会再回到 `Endpoint`。`Endpoint` 的信息如果数据面需要，已经在 Channel 初始化阶段被提取并序列化进 Device 侧 transport 所需的结构里。

---

## 8. AICPU DFX（维测）

Device 侧统一由 `AicpuDaemonService`（`.../aicpu/daemon/aicpu_daemon_service.cpp`）后台线程每 10ms 轮询各 `DaemonFunc::Call()`。

| 模块 | 路径 | 作用 |
| --- | --- | --- |
| 任务异常 | `dfx/taskException/aicpu/hcclCommTaskExceptionLite.*` | 轮询 CQ，发现异常 CQE 后定位失败任务、打印上下文、上报错误并向 TSFW 发 mbox |
| Profiling | `dfx/profiling/aicpu/hcclCommProfilingLite.*` | 读取 mirror-task 环形缓冲，上报任务时序；`RunAicpuDfxOpInfoInitV2` 注册算子 DFX 信息 |
| NS 恢复 | `dfx/ns_recovery/aicpu/ns_recovery_*.cc` | 经 HDC 共享内存收 `KfcCommand`，两步握手（`NS_STOP_LAUNCH`→`NS_CLEAN`）做节点切换恢复 |

---

## 9. 关键源码位置速查

| 角色 | 路径 |
| --- | --- |
| 公开类型定义 | `include/hcomm_res_defs.h` |
| 资源接口（Thread/Channel/Ctx） | `include/hccl/hccl_res.h` |
| 数据面原语声明 | `include/hcomm_primitives.h` |
| 数据面原语 AICPU 实现 | `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` |
| Batch/Launch 状态机 | `src/base_comm/primitives/launch_context.{h,cc}` |
| EngineCtx 内存与序列化 | `src/base_comm/primitives/api_c_adpt/hcomm_c_adpt.cc` |
| Thread C 适配 | `src/coll_communicator_mgr/api_c_adpt/resource/thread_c_adpt.cc` |
| Channel C 适配 | `src/coll_communicator_mgr/api_c_adpt/coll_comm_res_c_adpt.cc` |
| AICPU Channel（Host） | `src/base_comm/resources/endpoint_pairs/channels/aicpu/` |
| AICPU Channel（Device） | `src/base_comm/resources/endpoint_pairs/channels/aicpu/device/` |
| Kernel 下发底层 | `src/legacy/ascend910/common/launch_aicpu/launch_aicpu.cc` |
| Kernel 下发管理（独立算子） | `.../independent_op/resource/engine/aicpu_launch_manager.cc` |
| Kernel 下发（新 API） | `src/coll_communicator_mgr/resource_mgr/local/my_rank/comm_engine_reses/kernel_launch/hccl_kernel_launch_aicpu.cc` |
| Device Kernel 入口（A5） | `src/legacy/ascend950/framework/communicator/aicpu/kernel_entrance.cc` |
| AICPU DFX | `src/coll_communicator_mgr/dfx/{taskException,profiling,ns_recovery}/aicpu/` |

---

## 10. 小结

AICPU 通信流程可归纳为三阶段：

1. **Host 资源准备**：申请 Thread/Notify/Channel，创建 Device 端 EngineCtx，把资源上下文 `hrtMemSyncCopy` 序列化到 Device。
2. **Kernel 下发**：加载 `libccl_kernel.so`，Host 与 AICPU 控制 Thread 建立启动同步，`aclrtLaunchKernelWithConfig` 下发 Kernel，Host 阻塞等待完成。
3. **Device 任务编排**：Kernel 反序列化上下文，`HcommBatchModeStart` 进入批模式，调用 `Hcomm*OnThread` 数据面原语编排本地拷贝、跨 rank Read/Write 与同步，`HcommBatchModeEnd` 一次性刷新下发。

核心特性：多协议 Channel（HCCS/ROCE/PCIE/URMA/UBOE）统一抽象、Thread + 双类 Notify 的并发同步模型、Batch 延迟下发与 FFTS+ 子图复用、A5 与旧设备双路径兼容，以及 Daemon 驱动的任务异常/Profiling/NS 恢复维测能力。

## 11. 关键代码解析

### 11.1 `RtsqA5::CopyLocBufToSq`

源码位置：`src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc:123`。

`CopyLocBufToSq()` 的作用是：把 `RtsqA5` 临时缓存在 `locBuf` 里的 pending SQE 拷贝到硬件 RTSQ 的 SQ 队列内存中。它只负责“把 SQE 写入 SQ 内存”，不负责更新 tail，也不直接触发硬件执行。真正触发硬件消费发生在调用方后续执行 `ConfigSqTail(newTail)`。

典型调用链如下：

```text
构造某个 SQE
  -> GetCurrSqeBuffer() 返回 locBuf 当前写入位置
  -> RefreshInfo() 增加 pendingSqeCnt
  -> LaunchTask()/TryLaunchTask()
       -> CopyLocBufToSq()
       -> ConfigSqTail(newTail)   // 更新 tail 后，硬件开始消费 SQE
       -> 清空 pendingSqeCnt 和 locBuf
```

关键变量：

| 变量 | 含义 |
| --- | --- |
| `sqBaseAddr_` | 硬件 RTSQ 队列起始地址 |
| `sqDepth_` | SQ 环形队列深度，单位是 SQE 个数 |
| `sqHead_` | 硬件消费位置 |
| `sqTail_` | 软件生产位置 |
| `pendingSqeCnt` | `locBuf` 中待提交的 SQE 个数 |
| `locBuf` | 本地 SQE 缓冲区，大小为 `RTSQ_SQE_SIZE * PER_LAUNCH_SQE_CNT` |

`locBuf` 定义在 `rtsq_a5.h:87`：

```cpp
u8 locBuf[RTSQ_SQE_SIZE * PER_LAUNCH_SQE_CNT]{0};
```

其中 `RTSQ_SQE_SIZE = 64`，`PER_LAUNCH_SQE_CNT = 128`，因此 `locBuf` 最多缓存 128 个 SQE。

#### 11.1.1 计算本次写入地址

```cpp
u8 *sqCurrAddr = reinterpret_cast<u8 *>(sqBaseAddr_) + sqTail_ * RTSQ_SQE_SIZE;
```

`sqTail_` 是当前软件写入位置，所以本次拷贝的目的地址是：

```text
SQ base + tail index * 每个 SQE 大小
```

也就是从环形 SQ 队列的 tail 位置开始写入 pending SQE。

#### 11.1.2 `sqTail_ >= sqHead_` 场景

```cpp
if (sqTail_ >= sqHead_) {
    u32 depthLeft = sqDepth_ - sqTail_;
    ...
}
```

这是环形队列中 tail 在 head 后方或相等的状态。此时可写空间可能分成两段：

```text
[tail, sqDepth_) + [0, head)
```

示意：

```text
0                    head         tail              depth
|--------------------|XXXXXXXXXXXX|------------------|
 可写第二段             已占用        可写第一段
```

`depthLeft = sqDepth_ - sqTail_` 表示从当前 tail 到队列末尾还剩多少个 SQE 槽位。

如果待提交数量不超过队尾剩余空间：

```cpp
if (pendingSqeCnt <= depthLeft) {
    int ret = memcpy_sp(sqCurrAddr,
                        pendingSqeCnt * AC_SQE_SIZE,
                        locBuf,
                        pendingSqeCnt * RTSQ_SQE_SIZE);
}
```

说明不发生回绕，只需要一次拷贝：

```text
locBuf[0 ... pendingSqeCnt)
    -> SQ[tail ... tail + pendingSqeCnt)
```

如果 `pendingSqeCnt > depthLeft`，说明 tail 到队列末尾放不下全部 SQE，需要分两段拷贝：

```cpp
// 先填满队尾
int ret = memcpy_sp(sqCurrAddr,
                    depthLeft * AC_SQE_SIZE,
                    locBuf,
                    depthLeft * RTSQ_SQE_SIZE);

// 再从队列开头写剩余 SQE
ret = memcpy_sp(reinterpret_cast<u8 *>(sqBaseAddr_),
                sqHead_ * RTSQ_SQE_SIZE,
                locBuf + depthLeft * RTSQ_SQE_SIZE,
                (pendingSqeCnt - depthLeft) * AC_SQE_SIZE);
```

对应逻辑：

```text
locBuf[0 ... depthLeft)
    -> SQ[tail ... sqDepth_)

locBuf[depthLeft ... pendingSqeCnt)
    -> SQ[0 ... pendingSqeCnt - depthLeft)
```

第二次拷贝的目的 buffer 长度使用 `sqHead_ * RTSQ_SQE_SIZE`，因为在 `tail >= head` 场景下，队列开头 `[0, head)` 是可写空间。调用 `CopyLocBufToSq()` 前，`MakeSureAvailableSpace()` 已经确认整体空间足够。

#### 11.1.3 `sqTail_ < sqHead_` 场景

```cpp
} else {
    int ret = memcpy_sp(sqCurrAddr,
                        pendingSqeCnt * AC_SQE_SIZE,
                        locBuf,
                        pendingSqeCnt * RTSQ_SQE_SIZE);
}
```

此时可写空间是连续的一段：

```text
[tail, head)
```

示意：

```text
0          tail                  head             depth
|XXXXXXXXXX|---------------------|XXXXXXXXXXXXXXXX|
 已占用       可写连续空间          已占用
```

因此只需要一次拷贝：

```text
locBuf[0 ... pendingSqeCnt)
    -> SQ[tail ... tail + pendingSqeCnt)
```

#### 11.1.4 与 `LaunchTask` / `TryLaunchTask` 的关系

`CopyLocBufToSq()` 不更新硬件 tail。`LaunchTask()` 中的完整提交顺序是：

```cpp
MakeSureAvailableSpace();
CopyLocBufToSq();

u32 newTail = (sqTail_ + pendingSqeCnt) % sqDepth_;
ConfigSqTail(newTail);
sqTail_ = newTail;

pendingSqeCnt = 0;
memset_s(locBuf, RTSQ_SQE_SIZE * PER_LAUNCH_SQE_CNT, 0,
         RTSQ_SQE_SIZE * PER_LAUNCH_SQE_CNT);
```

顺序含义：

1. `MakeSureAvailableSpace()` 确认硬件 SQ 有足够空间容纳 pending SQE。
2. `CopyLocBufToSq()` 把 SQE 内容写入硬件 SQ 内存。
3. `ConfigSqTail(newTail)` 更新 tail，硬件看到 tail 前进后才开始消费这些 SQE。
4. 清空 `pendingSqeCnt` 和 `locBuf`，准备缓存下一批 SQE。

因此，`CopyLocBufToSq()` 是 A5 RTSQ 提交流程中“把本地批量 SQE 缓冲区刷到硬件环形 SQ 队列”的关键函数，并且专门处理了环形队列尾部回绕时的一次拷贝或两次拷贝。
