# HcommThreadNotifyRecordOnThread

## 产品支持情况

- Ascend 950PR/Ascend 950DT：支持
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：支持
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：支持

## 功能说明

向其他Thread发送同步信号，主要用于多Thread之间的同步等待场景。

## 函数原型

```c
int32_t HcommThreadNotifyRecordOnThread(ThreadHandle thread, ThreadHandle dstThread, uint32_t dstNotifyIdx)
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| thread | 输入 | 通信线程句柄，为通过[HcclThreadAcquire](../../../control_plane_api/comms_domain_resource_mgmt/HcclThreadAcquire.md)接口获取到的threads。<br>ThreadHandle类型的定义请参见[ThreadHandle](.././../../datatype_definition/ThreadHandle.md)。 |
| dstThread | 输入 | 目标通信线程句柄，为通过[HcclThreadAcquire](../../../control_plane_api/comms_domain_resource_mgmt/HcclThreadAcquire.md)接口获取到的threads。<br>ThreadHandle类型的定义请参见[ThreadHandle](../../../datatype_definition/ThreadHandle.md)。 |
| dstNotifyIdx | 输入 | 目标Notify索引。<br>取值范围为：[0, [HcclThreadAcquire](../../../control_plane_api/comms_domain_resource_mgmt/HcclThreadAcquire.md)接口传入的notifyNumPerThread参数的值)。 |

## 返回值

int32_t：接口成功返回0，其他失败。

## 约束说明

该接口需要配合[HcommThreadNotifyWaitOnThread](HcommThreadNotifyWaitOnThread.md)使用。

在Ascend 950PR/Ascend 950DT上，仅支持AICPU_TS模式下、在Device侧调用该接口。

## 调用示例

```c
HcclComm comm;
CommEngine engine = COMM_ENGINE_CPU_TS;
aclrtStream streams[2];
ThreadHandle threads[2];
// 申请2条流，每条流2个Notify
aclrtCreateStream(&streams[0]);
aclrtCreateStream(&streams[1]);
HcclResult result = HcclThreadAcquireWithStream(comm, engine, streams[0], 2, &threads[0]);
result = HcclThreadAcquireWithStream(comm, engine, streams[1], 2, &threads[1]);
uint32_t notifyIdx = 0;
// 发送同步信号
HcommThreadNotifyRecordOnThread(threads[0], threads[1], notifyIdx);
uint32_t timeout = 1;
// 等待同步信号
HcommThreadNotifyWaitOnThread(threads[1], notifyIdx, timeout);
```

在Ascend 950PR/Ascend 950DT上，该函数需要编译到Device侧使用：

```c
HcclComm comm;
CommEngine engine = COMM_ENGINE_AICPU_TS;
ThreadHandle threads[2];
uint32_t notifyNumPerThread = 2;
HcclThreadAcquire(comm, engine, 1, notifyNumPerThread, &threads[0]);
HcclThreadAcquire(comm, engine, 1, notifyNumPerThread, &threads[1]);

// 其余资源申请
// 拷贝参数并Launch Kernel

// Device侧算法编排
uint32_t notifyIdx = 0;
// 发送同步信号
HcommThreadNotifyRecordOnThread(threads[0], threads[1], notifyIdx);
uint32_t timeout = 1;
// 等待同步信号
HcommThreadNotifyWaitOnThread(threads[1], notifyIdx, timeout);
```

## 实现说明

### 源码位置

| 角色 | 文件 | 关键行 |
| --- | --- | --- |
| 接口声明 | `include/hcomm_primitives.h` | 180 |
| AICPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` | 164 |
| CPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/cpu_primitives_c_adpt.cc` | 131 |
| A5 底层（Thread） | `src/base_comm/resources/comm_engine_res/threads/aicpu_ts_thread.cc` | `LocalNotifyRecord` 226 |
| A5 SQE 构造 | `src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc` | `NotifyRecordLoc` 250 |
| 非 A5 底层（dispatcher） | `src/legacy/ascend910/platform/comm_primitive/hccl_primitive_local.cc` | `HcclLocalNotifyRecord` 114 |

### 整体设计

该接口用于**同设备线程间同步**：在当前 `thread` 上下发一个 record 任务，对目标 `dstThread` 第 `dstNotifyIdx` 个 Notify 槽做置位（signal）。它与 [HcommThreadNotifyWaitOnThread](HcommThreadNotifyWaitOnThread.md) 配对使用，构成生产者/消费者同步。底层依赖硬件 **Notify（signal）** 机制，Notify 资源由 Host 侧申请、随资源上下文序列化到 Device。

Notify 对象通过 `Thread::GetNotify(idx)` 从 thread 的 `notifys_`（`vector<unique_ptr<LocalNotify>>`）取出，其中 `LocalNotify::notifyId_` 即 Notify 的逻辑资源 id（`resId`），是最终写入 SQE 的 `notifyId`。

### 调用链

**A5 路径（Ascend 950）：**

```
HcommThreadNotifyRecordOnThread(thread, dstThread, dstNotifyIdx)
  -> notifyPtr = dstThreadPtr->GetNotify(dstNotifyIdx)         // aicpu_ts_thread.cc:192 取目标 Notify
  -> notifyId = notifyPtr->notifyId_                           // 即 resId
  -> AicpuTsThread::LocalNotifyRecord(notifyId)                // aicpu_ts_thread.cc:226
     -> IAicpuTsThread::NotifyRecordLoc(notifyId)              // aicpu_ts_thread_interface.cc:110
        -> RtsqA5::NotifyRecordLoc(notifyId)                   // rtsq_a5.cc:250
           -> BuildA5SqeNotifyRecord(streamId, taskId, notifyId, sqeBuf)  // sqe_build_a5.h:64
           -> RefreshInfo()                                    // eager 即发 / batch 攒批
  -> ReportAicpuNotifyRecordTask(...)                          // profiling 上报
```

**非 A5 路径（Atlas A2/A3）：**

```
HcommThreadNotifyRecordOnThread(thread, dstThread, dstNotifyIdx)
  -> stream = GetStream(thread)
  -> notify = GetNotify(dstThread, dstNotifyIdx)               // thread.h:135 -> LocalNotify*
  -> HcclLocalNotifyRecord(stream, notify)                     // hccl_primitive_local.cc:114
     -> DispatcherPub::SignalRecord(localNotify->ptr(), *stream, ..., inchip=true, localNotify->notifyId_)
        -> (AICPU 环境为 DispatcherAiCpu::SignalRecord，dispatcher_aicpu.cc:169)
           -> inchip 分支 addOneRecordSqe_(streamId, taskId, notifyId, ...)   // 构造 NOTIFY_RECORD SQE
```

### 关键点说明

- **A5 SQE**：类型 `RT_91095_SQE_TYPE_NOTIFY_RECORD`，`subType=NOTIFY_SUB_TYPE_SINGLE_NOTIFY_RECORD`，`notifyId` 写入 17bit 字段。STARS 引擎执行时对该 Notify 硬件寄存器置位/加计数。
- **inchip 语义**：非 A5 路径 `inchip=true` 表示同片内 Notify（对应 `addOneRecordSqe_`）；跨设备的 record 走 `addOneWriteValueRecordSqe_`（write-value 语义，本接口不涉及）。
- **`dstNotifyIdx` 取值范围**：`[0, notifyNumPerThread)`，`notifyNumPerThread` 为 `HcclThreadAcquire` 申请时传入的每 Thread Notify 数；越界时 `GetNotify` 返回 `nullptr` 并被 `CHK_PTR_NULL` 拦截。
- **eager vs batch / 下发机制 / 异常收敛 / 返回值**：与 [HcommLocalCopyOnThread](HcommLocalCopyOnThread.md) 一致。

### 关键代码片段

**1. 适配层入口：取目标 Notify + 双路径分派**（`aicpu_ts_primitives_c_adpt.cc:164`）：

```cpp
int32_t HcommThreadNotifyRecordOnThread(ThreadHandle thread, ThreadHandle dstThread, uint32_t dstNotifyIdx)
{
    AddThread(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);
    Thread *const dstThreadPtr = reinterpret_cast<Thread *>(dstThread);
    CHK_PTR_NULL(dstThreadPtr);

    HcclResult ret = HCCL_SUCCESS;
    if (threadPtr->IsDeviceA5()) {                        // A5 路径
        LocalNotify *const notifyPtr = dstThreadPtr->GetNotify(dstNotifyIdx);   // 取目标 Notify 槽
        CHK_PTR_NULL(notifyPtr);
        const uint32_t notifyId = notifyPtr->notifyId_;   // notifyId_ 即逻辑资源 id(resId)
        EXCEPTION_CATCH(ret = threadPtr->LocalNotifyRecord(notifyId), ret = HCCL_E_INTERNAL);
    } else {                                              // 非 A5 路径
        Stream *stream = GetStream(thread);
        CHK_PTR_NULL(stream);
        LocalNotify *notify = GetNotify(dstThread, dstNotifyIdx);
        CHK_PTR_NULL(notify);
        ret = HcclLocalNotifyRecord(stream, notify);
    }
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[%s] FAIL. ...", __func__, ...), ret);
    return HCCL_SUCCESS;
}
```

**2. A5 底层：下发 NOTIFY_RECORD SQE**（`aicpu_ts_thread.cc:226` / `rtsq_a5.cc:250`）：

```cpp
HcclResult AicpuTsThread::LocalNotifyRecord(uint32_t notifyId) const
{
    Hccl::StreamLite *streamLite = static_cast<Hccl::StreamLite *>(GetStreamLitePtr());
    u32 taskId = streamLite->GetRtsq()->GetTaskId();      // 供 profiling 上报
    CHK_RET(pImpl_->NotifyRecordLoc(notifyId));           // -> RtsqA5::NotifyRecordLoc
    CHK_RET(ReportAicpuNotifyRecordTask(notifyId, beginTime, taskId, streamLite->GetSqId()));
    return HCCL_SUCCESS;
}

void RtsqA5::NotifyRecordLoc(u32 notifyId)
{
    BuildA5SqeNotifyRecord(streamId_, taskId_, notifyId, GetCurrSqeBuffer());
    RefreshInfo();                                        // eager 即发 / batch 攒批
}
```

**3. NOTIFY_RECORD SQE 构造**（`sqe_build_a5.h`）：

```cpp
inline void BuildA5SqeNotifyRecord(u32 streamId, u32 taskId, u32 notifyId, uint8_t * const sqeIn)
{
    Rt91095StarsNotifySqe *sqe = (Rt91095StarsNotifySqe *)sqeIn;
    sqe->header.type  = RT_91095_SQE_TYPE_NOTIFY_RECORD;
    sqe->kernelCredit = RT_STARS_DEFAULT_KERNEL_CREDIT;
    sqe->subType      = NOTIFY_SUB_TYPE_SINGLE_NOTIFY_RECORD;
    sqe->notifyId     = notifyId;                         // STARS 引擎执行时对该 Notify 硬件寄存器置位
}
```

**4. 非 A5 底层：经 dispatcher 下发 SignalRecord（inchip=true）**（`hccl_primitive_local.cc:114`）：

```cpp
HcclResult HcclLocalNotifyRecord(StreamHandle streamHandle, aclrtNotify notify)
{
    hccl::DispatcherPub* dispatcherPtr = nullptr;
    CHK_RET(GetPubDispatcher(&dispatcherPtr));
    hccl::Stream *stream = reinterpret_cast<hccl::Stream*>(streamHandle);
    hccl::LocalNotify *localNotify = reinterpret_cast<hccl::LocalNotify *>(notify);
    // inchip=true 表示片内 Notify；DispatcherAiCpu 走 addOneRecordSqe_ 构造 NOTIFY_RECORD SQE
    return dispatcherPtr->SignalRecord(localNotify->ptr(), *stream,
        INVALID_VALUE_RANKID, INVALID_U64, INVALID_VALUE_STAGE, true, INVALID_U64, localNotify->notifyId_);
}
```
