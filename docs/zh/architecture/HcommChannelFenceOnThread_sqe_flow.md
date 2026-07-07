# HcommChannelFenceOnThread —— 从 API 到硬件的实现全链路

> 本文只讲 `HcommChannelFenceOnThread` 这一个接口（AICPU_TS 场景），完全按代码分析。每段代码都附带指向源文件对应位置的链接。
>
> **重要更正**：早前 [问答记录 Q7](qa_archive_data_plane_apis.md) 里曾推测 Fence "在 TS 调度队列插入屏障点、阻塞等待前序完成"。**按实际代码，这是错的**——本文以源码为准，见下方"核心结论"。

---

## 核心结论先行（与前几个接口本质不同）

前面分析的 NotifyRecord / NotifyWait / WriteWithNotify / WriteReduceWithNotify，最终都会走到 `ConfigSqTail` **下发一个 SQE 触发芯片**。`HcommChannelFenceOnThread` **完全不一样**：

> **它自己不下发任何 SQE，也不阻塞、不等待。它只做一件事：把一个标志位 `fence_` 置为 `true`，然后立即返回。**

真正的"保序"效果是**延迟生效**的：这个 `fence_` 标志会被**下一个数据操作**（Write / WriteWithNotify / WriteReduce...）取走，设进那个操作的 WQE 的 fence 比特位；UB 网卡执行带 fence 位的 WQE 时，会等前序操作完成才执行。

一句话：**Fence 不是"立即插一道栅栏并等待"，而是"给下一个操作贴一张'你要等前面做完'的标签"**。

另外两个要点：
- **只有 UB 有 Fence**。`RoceTransportLiteImpl` 和基类都没有 `Fence()` 方法。API 入口直接把 channel 当 `UbTransportLiteImpl*` 用。
- 因此本文只有 UB 一条路径，且没有"SQE 下发到硬件"这一步——Fence 本身不产生 SQE。

---

## 全景图

```
HcommChannelFenceOnThread                               [API 入口]
  │  channel(uint64_t) → UbTransportLiteImpl*（直接 cast，非虚函数）
  ▼
UbTransportLiteImpl::Fence()
  │  fence_ = true;   ← 只置标志，立即返回。无 SQE、无等待
  ▼
（本次调用到此结束）


────────── 之后，下一个数据操作时 ──────────

UbTransportLiteImpl::WriteWithNotify / Write / WriteReduce...
  │  SetFenceConfig(cfg)
  │    └─ if (fence_) { cfg.fence = UB_FENCE_ENABLED; ... } fence_ = false;
  ▼
UbConnLite 组装 WQE
  │  FillCommSqe: sqe->fence = cfg.fence;   ← fence 位写进 WQE
  ▼
（该 WQE 正常走 ProcessOneWqe → doorbell → 硬件）
  │
  ▼
UB 网卡执行带 fence 位的 WQE：等前序操作完成才执行本 WQE
```

Fence 调用本身只覆盖上半部分（置标志）；下半部分是它"埋"的效果，在后续操作里兑现。

---

## 第 0 步：API 入口

**文件**：[aicpu_ts_primitives_c_adpt.cc:997](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L997)

```cpp
int32_t HcommChannelFenceOnThread(ThreadHandle thread, ChannelHandle channel)
{
    HCCL_DEBUG("[%s] thread[0x%llx], channel[0x%llx].", __func__, thread, channel);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);
    if (threadPtr->IsDeviceA5()) {
        auto *const ubTransportLitePtr = reinterpret_cast<Hccl::UbTransportLiteImpl *>(channel);  // ★直接当 UB
        CHK_PTR_NULL(ubTransportLitePtr);
        CHK_RET(ubTransportLitePtr->Fence());
    }
    return HCCL_SUCCESS;
}
```

和前几个接口的入口对比，几个明显不同：

| 对比点 | NotifyRecord/Write 等 | ChannelFenceOnThread |
|--------|----------------------|---------------------|
| 是否 `AddThread(thread)` | 是 | **否** |
| 是否取 `GetStreamLitePtr()` | 是（要拿 stream 下发 SQE） | **否**（不下发 SQE，不需要 stream） |
| cast 目标类型 | `BaseTransportLiteImpl*`（基类，虚函数分派） | **`UbTransportLiteImpl*`（子类，直接调）** |
| 是否 `EXCEPTION_CATCH` | 是 | **否**（用 `CHK_RET`） |
| 非 A5 分支 | 各异 | 空操作，直接 `return HCCL_SUCCESS` |
| 日志级别 | `HCCL_INFO` | `HCCL_DEBUG` |

**为什么直接 cast 成 `UbTransportLiteImpl*` 而不是基类？** 因为 `Fence()` **不是虚函数**——它只在 `UbTransportLiteImpl` 上定义，基类 `BaseTransportLiteImpl` 和 `RoceTransportLiteImpl` 都没有。所以不能走虚函数分派，只能直接把 channel 当 UB 对象用。这也意味着：**这个接口在代码实现上假定 channel 是 UB 通道**。

> 严格说明：这里是无条件 `reinterpret_cast` 成 `UbTransportLiteImpl*`。若 channel 实际是 RoCE 对象，这样调 `Fence()` 是把 UB 的方法用在 RoCE 对象上——代码层面没有保护。从代码本身无法确认是否存在"在 RoCE 通道上调 Fence"的合法用法；能确认的是：**Fence 的实现是 UB 专有的**。

---

## 第 1 步：UbTransportLiteImpl::Fence —— 只置一个标志

**文件**：[ub_transport_lite_impl.cc:1023](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc#L1023)

```cpp
HcclResult UbTransportLiteImpl::Fence()
{
    fence_ = true;                                        // ★全部工作就这一行
    HCCL_INFO("[%s] SUCCESS. fence[%d]", __func__, fence_);
    return HCCL_SUCCESS;
}
```

这就是 Fence 的全部实现。`fence_` 是 `UbTransportLiteImpl` 的一个 `bool` 成员。到此 `HcommChannelFenceOnThread` 就返回了——**没有构造 WQE、没有写 SQ、没有敲门铃、没有等待**。

对比 NotifyRecord 的 `Post`（构造 WQE + 敲门铃 + 触发芯片），Fence 的"下发链路"短到几乎没有——它不是一个"任务"，而是一个"给后续任务的修饰"。

---

## 第 2 步：标志被下一个操作取走 —— SetFenceConfig

`fence_` 置位后，直到**下一次**调用 `Write` / `WriteWithNotify` / `WriteReduce` / `WriteReduceWithNotify` / `Read` 等操作时才生效。这些操作开头都会调 `SetFenceConfig`（共 10 处调用点）。

**文件**：[ub_transport_lite_impl.cc:1030](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc#L1030)

```cpp
void UbTransportLiteImpl::SetFenceConfig(SqeConfigLite &cfg)
{
    if (fence_) {
        cfg.fence     = UB_FENCE_ENABLED;    // ★把 fence 使能写进本次操作的 cfg
        cfg.placeOdr  = UB_STRONG_ORDER;     // 强保序
        cfg.compOrder = UB_COMPLETION;       // 完成序
    }
    fence_ = false;                          // ★用完即清：fence 只对紧接着的一个操作生效
}
```

关键语义：
- `fence_` 为真时，把本次操作的 `cfg.fence` 设为 `UB_FENCE_ENABLED`，并配上强保序（`STRONG_ORDER`）和完成序（`UB_COMPLETION`）。
- **`fence_ = false`**：用一次就清掉。所以 `HcommChannelFenceOnThread` 的效果**只作用于它之后紧接着的那一个数据操作**，不是持续的。
- 如果 Fence 之后没有任何数据操作，这个标志就一直挂着（不产生任何硬件动作），直到下一个操作来取。

例如 `WriteWithNotify` 开头（[ub_transport_lite_impl.cc:897](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc#L897) 附近）：

```cpp
void UbTransportLiteImpl::WriteWithNotify(...)
{
    SqeConfigLite cfg;
    SetFenceConfig(cfg);    // ★这里取走 fence_，若之前调过 Fence，本次 WQE 就带 fence 位
    // ... 后续用 cfg 组装 WQE ...
}
```

---

## 第 3 步：fence 位写进 WQE

`cfg.fence` 最终由 `FillCommSqe` 写进 WQE 的 fence 字段。

**文件**：[ub_conn_lite.cc:41](../../../src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc#L41)（`FillCommSqe`，第 49-53 行）

```cpp
sqe->placeOdr  = cfg.placeOdr;   // 保序要求
sqe->compOrder = cfg.compOrder;
// 表示是否使能fence保序。为1时表示使能，为0时表示不使能。对于send/write/atomic SQE
// 当fence为1时需要等待前面所有read和Atomic完成才开始执行，即等待前面发出的read或Atomic接收到所有response。
sqe->fence = cfg.fence;          // ★fence 位落到 WQE
```

源码注释（原文）明确了硬件语义：
> "当 fence 为 1 时需要等待前面所有 read 和 Atomic 完成才开始执行，即等待前面发出的 read 或 Atomic 接收到所有 response。"

即：带 fence 位的 WQE，UB 网卡执行它之前，会等前序的 read/atomic 操作全部完成。这就是"保序"的硬件实现。

之后这个 WQE 就跟着它所属的操作（如 WriteWithNotify）正常走：`ProcessOneWqe` 写进 UB SQ → `BuildUbDbSendTask` 敲门铃 → `ConfigSqTail` 触发芯片（见 [NotifyRecord 全链路](HcommChannelNotifyRecordOnThread_sqe_flow.md)）。**Fence 没有自己的 SQE，它是"搭"在下一个操作的 WQE 上的一个比特。**

---

## 第 4 步：硬件行为（代码之外）

`fence` 位随 WQE 下发后，由 UB 网卡/固件处理，本仓看不到，仅据 WQE 字段和源码注释推断：

1. UB 网卡取到 `fence = 1` 的 WQE。
2. 先等该连接上前序的 read/atomic 操作收到全部 response（完成）。
3. 再执行本 WQE。

因此"屏障前的操作先完成、屏障后的再执行"这个保序语义，是通过**给屏障后第一个操作的 WQE 打 fence 位**、由网卡硬件保证的，而不是软件侧插一个独立的等待任务。

---

## 完整链路总结

```
HcommChannelFenceOnThread(thread, channel)
  │
  ├─ reinterpret_cast<Thread*>(thread) + CHK_PTR_NULL
  ├─ IsDeviceA5() ?
  │   ├─ YES → reinterpret_cast<UbTransportLiteImpl*>(channel)
  │   │        └─ Fence()：fence_ = true; return    ← 全部工作，无 SQE、无等待
  │   └─ NO  → 空操作
  └─ return HCCL_SUCCESS
                    ┊
                    ┊ （标志挂着，等下一个数据操作）
                    ▼
下一个 Write/WriteWithNotify/WriteReduce...
  ├─ SetFenceConfig(cfg)：fence_ → cfg.fence=UB_FENCE_ENABLED；fence_=false（用一次即清）
  ├─ FillCommSqe：sqe->fence = cfg.fence   ← fence 位进 WQE
  └─ 该 WQE 正常下发（ProcessOneWqe → doorbell → 触发芯片）
                    ▼
UB 网卡：执行该 WQE 前，等前序 read/atomic 完成
```

---

## 和前几个接口的本质区别

```
NotifyRecord / NotifyWait / Write / WriteWithNotify / WriteReduceWithNotify:
    构造 SQE → 写队列 → ConfigSqTail 触发芯片      ← 都会真正下发一个任务

ChannelFenceOnThread:
    fence_ = true; return                          ← 不下发任何任务，只置一个标志
    （效果延迟到下一个操作的 WQE fence 位上兑现）
```

| 维度 | 其他 5 个接口 | ChannelFenceOnThread |
|------|--------------|---------------------|
| 是否下发 SQE | 是 | **否** |
| 是否触发芯片 | 是（ConfigSqTail） | **否** |
| 是否阻塞/等待 | NotifyWait 会阻塞；others 异步 | **否，立即返回** |
| 效果何时生效 | 调用时 | **延迟到下一个数据操作** |
| 作用范围 | 本次操作 | 紧接着的**一个**操作（用后即清） |
| UB/RoCE | 多数两者都有 | **仅 UB** |

---

## 代码可确认 vs 代码之外

**代码里能确认的**（每步都有文件:行号）：

| 阶段 | 动作 | 位置 |
|------|------|------|
| API 入口 | 直接 cast UbTransportLiteImpl*，调 Fence() | aicpu_ts_primitives_c_adpt.cc:997 |
| Fence 实现 | 仅 `fence_ = true`，立即返回，无 SQE | ub_transport_lite_impl.cc:1023 |
| 标志被取走 | SetFenceConfig：fence_→cfg.fence，用后清 | ub_transport_lite_impl.cc:1030 |
| fence 位入 WQE | `sqe->fence = cfg.fence` | ub_conn_lite.cc:41（:53） |
| RoCE/基类 | 无 Fence 方法（Fence 是 UB 专有） | roce_transport_lite_impl.h / base_transport_lite_impl.h（无） |

**代码之外、无法从本仓确认的**：
- UB 网卡看到 WQE 的 fence 位后，物理上如何等待前序 read/atomic 完成（硬件/固件行为）。
- API 无条件 cast 成 `UbTransportLiteImpl*` 的前提下，是否存在"在 RoCE 通道上调 Fence"的实际用法（属于上层调用约定，本仓代码内无法判定）。

---

> **相关文档**：[NotifyRecord 全链路](HcommChannelNotifyRecordOnThread_sqe_flow.md) | [NotifyWait 全链路](HcommChannelNotifyWaitOnThread_sqe_flow.md) | [WriteWithNotify 全链路](HcommWriteWithNotifyOnThread_sqe_flow.md) | [WriteReduceWithNotify 全链路](HcommWriteReduceWithNotifyOnThread_sqe_flow.md) | [数据面接口深度解析](data_plane_notify_fence_apis.md) | [问答记录](qa_archive_data_plane_apis.md)
