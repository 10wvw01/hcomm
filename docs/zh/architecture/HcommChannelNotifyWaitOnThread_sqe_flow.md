# HcommChannelNotifyWaitOnThread —— 从 API 到硬件 SQE 下发全链路

> 本文只讲 `HcommChannelNotifyWaitOnThread` 这一个接口（AICPU_TS 场景），一步步追到硬件 SQE 下发。每段代码都附带指向源文件对应位置的链接。
>
> 建议先读 [HcommChannelNotifyRecordOnThread 的分析](HcommChannelNotifyRecordOnThread_sqe_flow.md)——本文多处与之对照。

---

## 核心结论先行：Wait 比 Record 简单得多

`HcommChannelNotifyWaitOnThread` 和 `HcommChannelNotifyRecordOnThread` 有一个**本质区别**：

| | NotifyRecord（发通知） | NotifyWait（等通知） |
|---|---|---|
| 涉及几个队列 | **两个**：网卡 SQ（写 WQE）+ RTS SQ（敲门铃） | **一个**：只有 RTS SQ |
| 碰网卡吗 | 碰——要往 UB/RDMA 网卡的 SQ 写 WQE | **不碰网卡** |
| UB / RoCE 差异 | 大——WQE 结构、doorbell 形式都不同 | **几乎无差异——最后都调同一个 `RtsqA5::NotifyWait`** |

**原因**：发通知需要"往对端内存写一个值"，必须驱动网卡做远程写；而等通知只是"盯着本地某个 notify 是否被置位"——这是 TS 硬件调度器的本地能力，不需要网卡参与。所以 Wait 路径既短、UB 和 RoCE 又高度统一。

---

## 全景图

```
HcommChannelNotifyWaitOnThread                          [API 入口]
  │  channel(uint64_t) → BaseTransportLiteImpl*（虚函数分派）
  ▼
UbTransportLiteImpl::WaitWithTimeout   ← 若是 UB 通道    ┐
  或                                                      ├─ 殊途同归
RoceTransportLiteImpl::WaitWithTimeout ← 若是 RoCE 通道  ┘
  │  notifyId = 本地 NotifyLite 的 id
  ▼
RtsqA5::NotifyWait(notifyId, timeout)                   [构造 NotifyWait SQE]
  └─ BuildA5SqeNotifyWait   构造 NOTIFY_WAIT 型 RTS SQE（notifyId + timeout）
  └─ RefreshInfo → LaunchTask
        └─ CopyLocBufToSq   memcpy RTS SQE 到 RTS SQ 内存(sqBaseAddr_)
        └─ ConfigSqTail → halSqCqConfig  写 SQ tail 寄存器【触发芯片】
                                    │
                                    ▼
                     TS 硬件盯住该 notify，阻塞 stream 直到被置位或超时
```

只有一个队列——RTS SQ。没有网卡 SQ、没有 WQE、没有 doorbell。

---

## 第 0 步：API 入口

**文件**：[aicpu_ts_primitives_c_adpt.cc:868](../../../src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc#L868)

```cpp
int32_t HcommChannelNotifyWaitOnThread(ThreadHandle thread, ChannelHandle channel,
    uint32_t localNotifyIdx, uint32_t timeOut)
{
    AddThread(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    if (threadPtr->IsDeviceA5()) {
        auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
        auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());
        EXCEPTION_CATCH(transportLitePtr->WaitWithTimeout(localNotifyIdx, *streamLitePtr, timeOut),
            ret = HCCL_E_INTERNAL);
    }
    // ...
}
```

- 和 NotifyRecord 一样：`channel` 是建链时创建的传输对象地址，cast 成基类 `BaseTransportLiteImpl*`，调用虚函数 `WaitWithTimeout`，运行时按对象真实类型分派。
- 差异点：这里传的是 **`localNotifyIdx`**（本地 notify 索引，等自己的 notify）和 **`timeOut`**，而 NotifyRecord 传的是 `remoteNotifyIdx`（对端索引）。
- 调用的是 `WaitWithTimeout` 而非 `Post`。

---

## 第 1 步：传输层 WaitWithTimeout（UB / RoCE 殊途同归）

### UB 通道

**文件**：[ub_transport_lite_impl.cc:387](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc#L387)

```cpp
void UbTransportLiteImpl::WaitWithTimeout(u32 index, const StreamLite &stream, u32 timeout)
{
    auto notifyId = locNotifyVec[index]->GetId();      // 本地第 index 个 notify 的 id
    stream.GetRtsq()->NotifyWait(notifyId, timeout);   // ★下发 NotifyWait 到 RTS 队列

    if (!IsReportTask()) return;                        // 下面是维测旁路，正常跑跳过
    TaskParam taskParam{};
    taskParam.taskType = TaskParamType::TASK_NOTIFY_WAIT;
    taskParam.taskPara.Notify.notifyID = notifyId;
    AddTaskCallback(stream, taskId, taskParam);         // profiling/异常检测时上报
}
```

### RoCE 通道

**文件**：[roce_transport_lite_impl.cc:337](../../../src/legacy/ascend950/unified_platform/resource/transport/aicpu/roce_transport_lite_impl.cc#L337)

```cpp
void RoceTransportLiteImpl::WaitWithTimeout(u32 index, const StreamLite &stream, u32 timeout)
{
    auto notifyId = localNotifies_[index]->GetId();    // 本地第 index 个 notify 的 id
    BuildNotifyWaitTask(notifyId, stream, timeout);
}

// roce_transport_lite_impl.cc:350
void RoceTransportLiteImpl::BuildNotifyWaitTask(u32 notifyId, const StreamLite &stream, u32 timeout) const
{
    stream.GetRtsq()->NotifyWait(notifyId, timeout);   // ★同样下发 NotifyWait 到 RTS 队列
}
```

**对照**：

| | UB | RoCE |
|---|---|---|
| notify 来源 | `locNotifyVec[index]` | `localNotifies_[index]` |
| notify 类型 | `NotifyLite`（同一个类） | `NotifyLite`（同一个类） |
| 核心调用 | `stream.GetRtsq()->NotifyWait(notifyId, timeout)` | 同左，完全一样 |
| 维测旁路 | 有（IsReportTask/AddTaskCallback） | 无 |

两者拿到本地 notify 的 id 后，**都调用同一个 `RtsqA5::NotifyWait(notifyId, timeout)`**。从这里开始完全合流，后续路径唯一。

> 对比 NotifyRecord：Record 里 UB 走 `InlineWrite`+UB doorbell、RoCE 走 RDMA `Write`+RDMA doorbell，差异巨大；而 Wait 这里 UB/RoCE 立刻合流——因为等通知不碰网卡，是纯 TS 调度器操作。

`notifyId` 来自本地的 `NotifyLite` 对象（建链时分配的本地 notify 资源）。`localNotifyIdx` 就是选本地第几个 notify 来等。

---

## 第 2 步：构造 NotifyWait SQE

### 2.1 RtsqA5::NotifyWait

**文件**：[rtsq_a5.cc:243](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc#L243)

```cpp
void RtsqA5::NotifyWait(u32 notifyId, u32 timeout)
{
    BuildA5SqeNotifyWait(streamId_, taskId_, notifyId, timeout, GetCurrSqeBuffer());  // 构造 SQE 到本地缓冲
    RefreshInfo();
}
```

`GetCurrSqeBuffer()` 返回本地缓冲 `locBuf`（同 NotifyRecord），SQE 先攒着。

### 2.2 BuildA5SqeNotifyWait：构造 NOTIFY_WAIT 型 RTS SQE

**文件**：[sqe_build_a5.h:47](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/sqe_build_a5.h#L47)

```cpp
inline void BuildA5SqeNotifyWait(u32 streamId, u32 taskId, u32 notifyId, u32 timeout, uint8_t * const sqeIn)
{
    Rt91095StarsNotifySqe *sqe = (Rt91095StarsNotifySqe *)sqeIn;   // ★Notify 型 RTS SQE
    SetSqeHeaderTaskFields(sqe, taskId);

    sqe->header.type  = RT_91095_SQE_TYPE_NOTIFY_WAIT;             // ★NOTIFY_WAIT 类型
    sqe->kernelCredit = RT_STARS_NEVER_TIMEOUT_KERNEL_CREDIT;      // ★0xff，见下方注释
    sqe->cntFlag      = false;
    sqe->clrFlag      = true;                                      // 等到后清零 notify
    sqe->subType      = NOTIFY_SUB_TYPE_SINGLE_NOTIFY_WAIT;        // 单 notify 等待
    sqe->notifyId     = notifyId;                                  // 等哪个 notify
    sqe->timeout      = timeout;                                   // 超时时间
}
```

关键字段：
- `type = RT_91095_SQE_TYPE_NOTIFY_WAIT`：这是一个"等 notify"任务，和 NotifyRecord 的 `WRITE`/`WRITE_VALUE` 型完全不同。
- `notifyId`：盯住哪个本地 notify。
- `timeout`：等多久超时。
- `clrFlag = true`：等到之后把 notify 清零，为下次复用。
- `kernelCredit = RT_STARS_NEVER_TIMEOUT_KERNEL_CREDIT`（0xff）：源码注释原文——
  > "wait任务需要设置为0xff，否则会触发rtsq的超时机制，即使record了也wait不到"

  即：wait 任务在 RTS 层面必须设成"永不超时"，让 TS 一直盯着，真正的超时由 SQE 里的 `timeout` 字段控制，而不是 RTS 的任务超时机制。

对比 NotifyRecord/Write：Record 构造的是"写数据/写值"型 SQE，交给硬件后很快执行完；Wait 构造的是"等待"型 SQE，硬件会**卡在这里**直到条件满足或超时。

---

## 第 3 步：写进 RTS SQ 并触发芯片

这一步和 NotifyRecord **完全一样**（共用 `RtsqA5` 的下发逻辑）。

### 3.1 RefreshInfo：立即下发 or 攒批

**文件**：[rtsq_a5.cc:219](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc#L219)

```cpp
void RtsqA5::RefreshInfo()
{
    SetTaskIdBySqeId();
    pendingSqeCnt++;
    if (launchFlag_ && !IsBatchLaunchMode()) { LaunchTask(); return; }  // eager：立即下发
    if (pendingSqeCnt != PER_LAUNCH_SQE_CNT) return;                    // batch：攒够 128 个
    LaunchTask();
}
```

### 3.2 LaunchTask → CopyLocBufToSq → ConfigSqTail

**文件**：[rtsq_a5.cc:163](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc#L163)

```cpp
void RtsqA5::LaunchTask()
{
    if (pendingSqeCnt == 0) return;
    MakeSureAvailableSpace();
    CopyLocBufToSq();                             // locBuf → RTS SQ 内存(sqBaseAddr_)
    u32 newTail = (sqTail_ + pendingSqeCnt) % sqDepth_;
    ConfigSqTail(newTail);                        // 更新 tail 寄存器【触发芯片】
    sqTail_ = newTail;
    pendingSqeCnt = 0;
}
```

### 3.3 ConfigSqTail → halSqCqConfig：写寄存器触发硬件

**文件**：[rtsq_base.cc:131](../../../src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_base.cc#L131)

```cpp
void RtsqBase::ConfigSqTail(u32 value)
{
    ConfigSqStatusByType(drvSqCqPropType_t::DRV_SQCQ_PROP_SQ_TAIL, value);
    //  └─ halSqCqConfig(localDevId_, &configInfo);  // 写 RTS SQ tail 寄存器
}
```

tail 一更新，TS/STARS 硬件就知道队列里有新任务（一个 NotifyWait），开始处理。这是软件的最后一步。

---

## 第 4 步：硬件行为（代码之外）

`ConfigSqTail` 之后由硬件/固件完成，本仓看不到，仅根据 SQE 字段语义（`NOTIFY_WAIT`、`notifyId`、`timeout`）推断：

1. TS/STARS 硬件从 RTS SQ 取走这个 NOTIFY_WAIT SQE。
2. 开始盯住 `notifyId` 对应的本地 notify（内存/寄存器）。
3. **阻塞当前 stream 的后续任务**，直到：
   - 该 notify 被置位（对端通过 `HcommChannelNotifyRecordOnThread` 发来的写把它置 1）→ 满足，`clrFlag` 清零，继续；
   - 或到达 `timeout` → 超时。
4. 满足后 stream 继续执行后面的任务。

对端"置位"这一半，正是另一台设备执行 NotifyRecord 时，通过网卡把值写到这里——两个接口在这个 notify 内存上"会合"。

---

## NotifyWait vs NotifyRecord 全景对照

```
NotifyRecord（发通知，要碰网卡）：
  Post
   ├─① 写 WQE 到网卡 SQ（UB:InlineWrite / RoCE:RDMA Write）  ← 网卡队列
   └─② 敲门铃 SQE 到 RTS SQ（UB:DOORBELL / RoCE:WRITE_VALUE）← RTS 队列
                                                              两个队列，UB/RoCE 差异大

NotifyWait（等通知，不碰网卡）：
  WaitWithTimeout（UB/RoCE 合流）
   └─ NotifyWait SQE 到 RTS SQ（NOTIFY_WAIT 型）             ← 只有 RTS 队列
                                                              一个队列，UB/RoCE 相同
```

| 维度 | NotifyRecord | NotifyWait |
|------|-------------|------------|
| notify 索引 | `remoteNotifyIdx`（对端） | `localNotifyIdx`（本地） |
| 队列数 | 2（网卡 SQ + RTS SQ） | 1（RTS SQ） |
| RTS SQE 类型 | UB: UBDMA-DOORBELL / RoCE: WRITE_VALUE | NOTIFY_WAIT |
| 是否碰网卡 | 是 | 否 |
| UB/RoCE 实现 | 差异大 | 合流到同一个 `RtsqA5::NotifyWait` |
| 硬件行为 | 提交即完成（异步发射） | 阻塞等待直到置位/超时 |

---

## 代码可确认 vs 代码之外

**代码里能确认的**（每步都有文件:行号）：

| 阶段 | 动作 | 位置 |
|------|------|------|
| API 分派 | channel → WaitWithTimeout（虚函数） | aicpu_ts_primitives_c_adpt.cc:868 |
| UB 传输层 | 取本地 notifyId → NotifyWait | ub_transport_lite_impl.cc:387 |
| RoCE 传输层 | 取本地 notifyId → NotifyWait（合流） | roce_transport_lite_impl.cc:337, :350 |
| 构造 SQE | NOTIFY_WAIT 型，带 notifyId/timeout | sqe_build_a5.h:47 |
| RtsqA5 下发 | NotifyWait → RefreshInfo | rtsq_a5.cc:243 |
| 写 RTS SQ | memcpy SQE 到 sqBaseAddr_ | rtsq_a5.cc:163, :123 |
| 触发芯片 | ConfigSqTail → halSqCqConfig | rtsq_base.cc:131 |

**代码之外、无法从本仓确认的**：
- `halSqCqConfig` 内部如何写寄存器（外部驱动接口，本仓只调用）。
- TS/STARS 硬件取走 NOTIFY_WAIT SQE 后，物理上如何盯住 notify、如何阻塞 stream、如何判定超时（硬件/固件行为）。

这两部分属于驱动仓和硬件手册范畴，不在本份代码内。

---

> **相关文档**：[NotifyRecord 全链路](HcommChannelNotifyRecordOnThread_sqe_flow.md) | [数据面接口深度解析](data_plane_notify_fence_apis.md) | [问答记录](qa_archive_data_plane_apis.md)
