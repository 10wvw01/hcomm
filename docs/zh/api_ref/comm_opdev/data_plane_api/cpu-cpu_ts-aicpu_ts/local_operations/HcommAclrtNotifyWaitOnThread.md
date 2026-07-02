# HcommAclrtNotifyWaitOnThread

## 产品支持情况

- Ascend 950PR/Ascend 950DT：不支持
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：支持
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：支持

## 功能说明

基于acl接口创建的Notify等待同步信号，须与[HcommAclrtNotifyRecordOnThread](HcommAclrtNotifyRecordOnThread.md)配对使用。

## 函数原型

```c
int32_t HcommAclrtNotifyWaitOnThread(ThreadHandle thread, uint64_t notifyId, uint32_t timeOut)
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| thread | 输入 | 线程句柄，为通过[HcclThreadAcquire](../../../control_plane_api/comms_domain_resource_mgmt/HcclThreadAcquire.md)接口获取到的threads。<br>ThreadHandle类型的定义请参见[ThreadHandle](../../../datatype_definition/ThreadHandle.md)。 |
| notifyId | 输入 | 同步信号ID，为通过aclrtGetNotifyId接口获取到的notifyId。 |
| timeOut | 输入 | 超时时间，单位：毫秒。<br>  - 0：表示永久等待。<br>  - >0：配置的具体超时时间。 |

## 返回值

int32_t：接口成功返回0，其他失败。

## 约束说明

无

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
aclrtNotify notify;
uint32_t notifyId;
aclrtCreateNotify(&(notify), ACL_NOTIFY_DEFAULT);
aclrtGetNotifyId(notify, &(notifyId));
// 发送同步信号
HcommAclrtNotifyRecordOnThread(threads[0], notifyId);
// 等待同步信号
uint32_t timeout = 1;
HcommAclrtNotifyWaitOnThread(threads[1], notifyId, timeout);
```

## 实现说明

### 源码位置

| 角色 | 文件 | 关键行 |
| --- | --- | --- |
| 接口声明 | `include/hcomm_primitives.h` | 213 |
| AICPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` | 242 |
| CPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/cpu_primitives_c_adpt.cc` | 205 |
| 非 A5 底层（dispatcher） | `src/legacy/ascend910/platform/comm_primitive/hccl_primitive_local.cc` | `HcclLocalBareNotifyWait` 190 |

### 整体设计

该接口是 [HcommAclrtNotifyRecordOnThread](HcommAclrtNotifyRecordOnThread.md) 的配对消费者：在当前 `thread` 上下发一个 wait 任务，阻塞等待裸 `notifyId` 被 record 置位，或到达 `timeOut` 超时。同样直接使用 acl 创建的裸 `notifyId`（`uint64_t`），不经过 Thread 的 `LocalNotify` 槽位管理。

> 该接口在 Ascend 950PR/950DT 上**不支持**；主要在 Atlas A2/A3 上通过非 A5 dispatcher 路径生效。

### 调用链

**非 A5 路径（Atlas A2/A3，主路径）：**

```
HcommAclrtNotifyWaitOnThread(thread, notifyId, timeOut)
  -> stream = GetStream(thread)                              // thread.h:125
  -> HcclLocalBareNotifyWait(stream, notifyId, timeOut)      // hccl_primitive_local.cc:190
     -> GetPubDispatcher(&dispatcherPtr)
     -> DispatcherPub::SignalWait(*stream, notifyId, timeOut)   // 裸 notifyId 版本 SignalWait
        -> (AICPU 环境为 DispatcherAiCpu::SignalWait，构造 NOTIFY_WAIT SQE)
```

### 关键点说明

- **timeout 语义**：**单位毫秒**（注意与 `HcommThreadNotifyWaitOnThread` 的秒不同）；`0` 表示永久等待，`>0` 为具体超时。
- **wait 保序**：下发的 NOTIFY_WAIT SQE 会阻塞该 SQ 后续任务，直到 `notifyId` 被对应 record 置位或超时。
- **裸 Notify vs Thread Notify**：入参 `uint64_t notifyId` 直接传给 dispatcher 的 `SignalWait(stream, notifyId, timeOut)` 重载，与 `HcommThreadNotifyWaitOnThread` 经 `LocalNotify` 的路径互补，底层同为 NOTIFY_WAIT 硬件信号机制。
- **eager vs batch / 下发机制 / 返回值**：与 [HcommLocalCopyOnThread](HcommLocalCopyOnThread.md) 一致。

### 关键代码片段

**1. 适配层入口（CPU_TS，非 A5 主路径）**（`cpu_primitives_c_adpt.cc:205`）：

```cpp
int32_t HcommAclrtNotifyWaitOnThread(ThreadHandle thread, uint64_t notifyId, uint32_t timeOut)
{
    AddThreadWithTag(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    Stream *stream = GetStream(thread);
    CHK_PTR_NULL(stream);
    // 直接把裸 notifyId 传给底层，不经 LocalNotify 槽位
    HcclResult ret = HcclLocalBareNotifyWait(stream, notifyId, timeOut);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[%s] FAIL. ...", __func__, ...), ret);
    return HCCL_SUCCESS;
}
```

> AICPU_TS 适配层（`aicpu_ts_primitives_c_adpt.cc:242`）另有 `IsDeviceA5()` 分支，A5 走 `threadPtr->LocalNotifyWait(notifyId, timeOut)`，非 A5 走 `HcclLocalBareNotifyWait`；但本接口在 950 上不支持，实际以非 A5 路径为准。

**2. 非 A5 底层：裸 notifyId 版本的 SignalWait**（`hccl_primitive_local.cc:190`）：

```cpp
HcclResult HcclLocalBareNotifyWait(StreamHandle streamHandle, uint64_t notifyId, uint32_t timeOut)
{
    hccl::DispatcherPub* dispatcherPtr = nullptr;
    CHK_RET(GetPubDispatcher(&dispatcherPtr));
    hccl::Stream *stream = reinterpret_cast<hccl::Stream*>(streamHandle);
    // 直接用 notifyId 数值下发（区别于 SignalWait(notify, ...) 的 LocalNotify 版本）
    return dispatcherPtr->SignalWait(*stream, notifyId, timeOut);
}
```

底层 `DispatcherAiCpu::SignalWait` 构造 NOTIFY_WAIT 类型 SQE，写入 `notifyId` 与超时配置。等待任务会阻塞该 SQ 后续任务，直到 `notifyId` 被对应 record 置位或超时。硬件机制与 [HcommThreadNotifyWaitOnThread](HcommThreadNotifyWaitOnThread.md) 一致，注意 **timeOut 单位为毫秒**。
