# HcommThreadNotifyWaitOnThread

## 产品支持情况

- Ascend 950PR/Ascend 950DT：支持
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：支持
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：支持

## 功能说明

等待同步信号，该接口会阻塞等待Thread的运行，直到指定的Notify被record完成。

## 函数原型

```c
int32_t HcommThreadNotifyWaitOnThread(ThreadHandle thread, uint32_t notifyIdx, uint32_t timeout)
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| thread | 输入 | 线程句柄，为通过[HcclThreadAcquire](../../../control_plane_api/comms_domain_resource_mgmt/HcclThreadAcquire.md)接口获取到的threads。<br>ThreadHandle类型的定义请参见[ThreadHandle](../../../datatype_definition/ThreadHandle.md)。 |
| notifyIdx | 输入 | 需等待的Notify通知索引。<br>取值范围为：[0, [HcclThreadAcquire](../../../control_plane_api/comms_domain_resource_mgmt/HcclThreadAcquire.md)接口传入的notifyNumPerThread参数的值)。 |
| timeout | 输入 | 超时时间，单位：秒。<br>  - 0：表示永久等待。<br>  - >0：配置的具体超时时间。<br> |

## 返回值

int32_t：接口成功返回0，其他失败。

## 约束说明

该接口需要配合[HcommThreadNotifyRecordOnThread](HcommThreadNotifyRecordOnThread.md)使用。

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
| 接口声明 | `include/hcomm_primitives.h` | 190 |
| AICPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` | 193 |
| CPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/cpu_primitives_c_adpt.cc` | 160 |
| A5 底层（Thread） | `src/base_comm/resources/comm_engine_res/threads/aicpu_ts_thread.cc` | `LocalNotifyWait` 246 |
| A5 SQE 构造 | `src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc` | `NotifyWait` 243 |
| 非 A5 底层（dispatcher） | `src/legacy/ascend910/platform/comm_primitive/hccl_primitive_local.cc` | `HcclLocalNotifyWait` 129 |

### 整体设计

该接口是 [HcommThreadNotifyRecordOnThread](HcommThreadNotifyRecordOnThread.md) 的配对消费者：在当前 `thread` 上下发一个 wait 任务，阻塞等待本 Thread 第 `notifyIdx` 个 Notify 被 record 置位，或到达 `timeOut`（秒）超时。等待任务会**阻塞该 SQ 后续任务**的执行顺序，实现流内保序同步。

### 调用链

**A5 路径（Ascend 950）：**

```
HcommThreadNotifyWaitOnThread(thread, notifyIdx, timeOut)
  -> notifyPtr = threadPtr->GetNotify(notifyIdx)              // 取本 Thread 的 Notify
  -> notifyId = notifyPtr->notifyId_
  -> AicpuTsThread::LocalNotifyWait(notifyId, timeOut)        // aicpu_ts_thread.cc:246
     -> IAicpuTsThread::NotifyWait(notifyId, timeOut)         // aicpu_ts_thread_interface.cc:98
        -> RtsqA5::NotifyWait(notifyId, timeOut)              // rtsq_a5.cc:243
           -> BuildA5SqeNotifyWait(streamId, taskId, notifyId, timeout, sqeBuf)  // sqe_build_a5.h:47
           -> RefreshInfo()
  -> ReportAicpuNotifyWaitTask(...)                           // profiling 上报
```

**非 A5 路径（Atlas A2/A3）：**

```
HcommThreadNotifyWaitOnThread(thread, notifyIdx, timeOut)
  -> stream = GetStream(thread)
  -> notify = GetNotify(thread, notifyIdx)
  -> HcclLocalNotifyWait(stream, notify, timeOut)             // hccl_primitive_local.cc:129
     -> DispatcherPub::SignalWait(localNotify->ptr(), *stream, ..., localNotify->notifyId_, timeOut)
        -> (AICPU 环境为 DispatcherAiCpu::SignalWait，dispatcher_aicpu.cc:258)
           -> 构造 NOTIFY_WAIT SQE，写入 notifyId 与超时配置
```

### 关键点说明

- **A5 SQE**：类型 `RT_91095_SQE_TYPE_NOTIFY_WAIT`，`subType=NOTIFY_SUB_TYPE_SINGLE_NOTIFY_WAIT`，`clrFlag=true`（等到后清零 Notify），`cntFlag=false`（单 Notify 非计数模式）。关键：`kernelCredit = RT_STARS_NEVER_TIMEOUT_KERNEL_CREDIT(0xff)`——wait 任务本身在硬件层面设为不超时，`timeout` 字段作为软件侧超时监测（否则即使对端已 record 也可能 wait 不到）。
- **timeout 语义**：单位秒；`0` 表示永久等待，`>0` 为具体超时。带默认超时的封装接口 [HcommThreadNotifyWaitOnThreadWithDefaultTimeout](HcommThreadNotifyWaitOnThreadWithDefaultTimeout.md) 通过 `g_threadLaunchCtx.GetNotifyWaitTimeOut()` 取默认值（`NOTIFY_WAIT_TIMEOUT_DEFAULT = 1836` 秒），可用 `HcommSetNotifyWaitTimeOut` 修改。
- **eager vs batch / 下发机制 / 异常收敛 / 返回值**：与 [HcommLocalCopyOnThread](HcommLocalCopyOnThread.md) 一致。

### 关键代码片段

**1. 适配层入口：取本 Thread 的 Notify + 双路径分派**（`aicpu_ts_primitives_c_adpt.cc:193`）：

```cpp
int32_t HcommThreadNotifyWaitOnThread(ThreadHandle thread, uint32_t notifyIdx, uint32_t timeOut)
{
    AddThread(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    HcclResult ret = HCCL_SUCCESS;
    if (threadPtr->IsDeviceA5()) {                        // A5 路径
        LocalNotify *const notifyPtr = threadPtr->GetNotify(notifyIdx);   // 取本 Thread 的 Notify 槽
        CHK_PTR_NULL(notifyPtr);
        const uint32_t notifyId = notifyPtr->notifyId_;
        EXCEPTION_CATCH(ret = threadPtr->LocalNotifyWait(notifyId, timeOut), ret = HCCL_E_INTERNAL);
    } else {                                              // 非 A5 路径
        Stream *stream = GetStream(thread);
        CHK_PTR_NULL(stream);
        LocalNotify *notify = GetNotify(thread, notifyIdx);
        CHK_PTR_NULL(notify);
        ret = HcclLocalNotifyWait(stream, notify, timeOut);
    }
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[%s] FAIL. ...", __func__, ...), ret);
    return HCCL_SUCCESS;
}
```

**2. A5 底层：下发 NOTIFY_WAIT SQE**（`aicpu_ts_thread.cc:246` / `rtsq_a5.cc:243`）：

```cpp
HcclResult AicpuTsThread::LocalNotifyWait(uint32_t notifyId, uint32_t timeout) const
{
    Hccl::StreamLite *streamLite = static_cast<Hccl::StreamLite *>(GetStreamLitePtr());
    u32 taskId = streamLite->GetRtsq()->GetTaskId();
    CHK_RET(pImpl_->NotifyWait(notifyId, timeout));       // -> RtsqA5::NotifyWait
    CHK_RET(ReportAicpuNotifyWaitTask(notifyId, beginTime, taskId, streamLite->GetSqId()));
    return HCCL_SUCCESS;
}

void RtsqA5::NotifyWait(u32 notifyId, u32 timeout)
{
    BuildA5SqeNotifyWait(streamId_, taskId_, notifyId, timeout, GetCurrSqeBuffer());
    RefreshInfo();
}
```

**3. NOTIFY_WAIT SQE 构造（wait 任务设为不超时）**（`sqe_build_a5.h:47`）：

```cpp
inline void BuildA5SqeNotifyWait(u32 streamId, u32 taskId, u32 notifyId, u32 timeout, uint8_t * const sqeIn)
{
    Rt91095StarsNotifySqe *sqe = (Rt91095StarsNotifySqe *)sqeIn;
    sqe->header.type  = RT_91095_SQE_TYPE_NOTIFY_WAIT;
    // wait 任务需设为 0xff，否则会触发 rtsq 的超时机制，即使 record 了也 wait 不到
    sqe->kernelCredit = RT_STARS_NEVER_TIMEOUT_KERNEL_CREDIT;
    sqe->cntFlag      = false;                            // 单 Notify 非计数模式
    sqe->clrFlag      = true;                             // 等到后清零 Notify
    sqe->subType      = NOTIFY_SUB_TYPE_SINGLE_NOTIFY_WAIT;
    sqe->notifyId     = notifyId;
    sqe->timeout      = timeout;                          // 软件侧超时监测
}
```

**4. 非 A5 底层：经 dispatcher 下发 SignalWait**（`hccl_primitive_local.cc:129`）：

```cpp
HcclResult HcclLocalNotifyWait(StreamHandle streamHandle, aclrtNotify notify, const uint32_t timeOut)
{
    hccl::DispatcherPub* dispatcherPtr = nullptr;
    CHK_RET(GetPubDispatcher(&dispatcherPtr));
    hccl::LocalNotify *localNotify = reinterpret_cast<hccl::LocalNotify *>(notify);
    hccl::Stream *stream = reinterpret_cast<hccl::Stream*>(streamHandle);
    return dispatcherPtr->SignalWait(localNotify->ptr(), *stream,
        INVALID_VALUE_RANKID, INVALID_VALUE_RANKID, INVALID_VALUE_STAGE, true, localNotify->notifyId_, timeOut);
}
```
