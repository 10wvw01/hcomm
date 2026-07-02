# HcommAclrtNotifyRecordOnThread

## 产品支持情况

- Ascend 950PR/Ascend 950DT：不支持
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：支持
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：支持

## 功能说明

基于acl接口创建的Notify发送同步信号，需与HcommAclrtNotifyWaitOnThread配对使用。

## 函数原型

```c
int32_t HcommAclrtNotifyRecordOnThread(ThreadHandle thread, uint64_t dstNotifyId)
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| thread | 输入 | 线程句柄，为通过[HcclThreadAcquire](../../../control_plane_api/comms_domain_resource_mgmt/HcclThreadAcquire.md)接口获取到的threads。<br>ThreadHandle类型的定义请参见[ThreadHandle](../../../datatype_definition/ThreadHandle.md)。 |
| dstNotifyId | 输入 | 同步信号ID，为通过aclrtGetNotifyId接口获取到的notifyId。 |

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
| 接口声明 | `include/hcomm_primitives.h` | 204 |
| AICPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` | 220 |
| CPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/cpu_primitives_c_adpt.cc` | 187 |
| 非 A5 底层（dispatcher） | `src/legacy/ascend910/platform/comm_primitive/hccl_primitive_local.cc` | `HcclLocalBareNotifyRecord` 179 |

### 整体设计

该接口基于 acl 接口（`aclrtCreateNotify` + `aclrtGetNotifyId`）创建的 Notify 发送同步信号，与 [HcommAclrtNotifyWaitOnThread](HcommAclrtNotifyWaitOnThread.md) 配对使用。它与 [HcommThreadNotifyRecordOnThread](HcommThreadNotifyRecordOnThread.md) 的区别在于**直接使用裸 `notifyId`（`uint64_t` 数值）**，不经过 Thread 的 `LocalNotify` 槽位管理——因此常用于 Host↔Device 控制同步等需要跨模块共享 Notify id 的场景。

> 该接口在 Ascend 950PR/950DT 上**不支持**（产品支持情况见上）；主要在 Atlas A2/A3 上通过非 A5 dispatcher 路径生效。

### 调用链

**非 A5 路径（Atlas A2/A3，主路径）：**

```
HcommAclrtNotifyRecordOnThread(thread, dstNotifyId)
  -> stream = GetStream(thread)                              // thread.h:125
  -> HcclLocalBareNotifyRecord(stream, dstNotifyId)          // hccl_primitive_local.cc:179
     -> GetPubDispatcher(&dispatcherPtr)
     -> DispatcherPub::SignalRecord(*stream, dstNotifyId)    // 裸 notifyId 版本 SignalRecord
        -> (AICPU 环境为 DispatcherAiCpu，构造 NOTIFY_RECORD SQE，notifyId=dstNotifyId)
```

### 关键点说明

- **裸 Notify vs Thread Notify**：本接口入参是 `uint64_t dstNotifyId`（来自 `aclrtGetNotifyId`），直接传给 dispatcher 的 `SignalRecord(stream, notifyId)` 重载；而 `HcommThreadNotifyRecordOnThread` 需先经 `GetNotify(dstThread, idx)` 取 `LocalNotify` 再取其 `notifyId_`。二者最终都下发 NOTIFY_RECORD 类型 SQE，硬件机制一致。
- **配对约束**：必须与 `HcommAclrtNotifyWaitOnThread` 使用同一 `notifyId` 才能完成同步。
- **eager vs batch / 下发机制 / 返回值**：与 [HcommLocalCopyOnThread](HcommLocalCopyOnThread.md) 一致。适配层开头同样调用 `AddThread`/`AddThreadWithTag`（仅 batch 模式记录 thread）。

### 关键代码片段

**1. 适配层入口（CPU_TS，非 A5 主路径）**（`cpu_primitives_c_adpt.cc:187`）：

```cpp
int32_t HcommAclrtNotifyRecordOnThread(ThreadHandle thread, uint64_t dstNotifyId)
{
    AddThreadWithTag(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    Stream *stream = GetStream(thread);
    CHK_PTR_NULL(stream);
    // 直接把裸 notifyId 传给底层，不经 LocalNotify 槽位
    HcclResult ret = HcclLocalBareNotifyRecord(stream, dstNotifyId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[%s] FAIL. ...", __func__, ...), ret);
    return HCCL_SUCCESS;
}
```

> AICPU_TS 适配层（`aicpu_ts_primitives_c_adpt.cc:220`）另有 `IsDeviceA5()` 分支，A5 走 `threadPtr->LocalNotifyRecord(dstNotifyId)`，非 A5 走 `HcclLocalBareNotifyRecord`；但本接口在 950 上不支持，实际以非 A5 路径为准。

**2. 非 A5 底层：裸 notifyId 版本的 SignalRecord**（`hccl_primitive_local.cc:179`）：

```cpp
HcclResult HcclLocalBareNotifyRecord(StreamHandle streamHandle, uint64_t dstNotifyId)
{
    hccl::DispatcherPub* dispatcherPtr = nullptr;
    CHK_RET(GetPubDispatcher(&dispatcherPtr));
    hccl::Stream *stream = reinterpret_cast<hccl::Stream*>(streamHandle);
    // 直接用 notifyId 数值下发（区别于 SignalRecord(notify, ...) 的 LocalNotify 版本）
    return dispatcherPtr->SignalRecord(*stream, dstNotifyId);
}
```

底层 `DispatcherAiCpu::SignalRecord` 构造 NOTIFY_RECORD 类型 SQE，`notifyId` 直接取 `dstNotifyId`，硬件机制与 [HcommThreadNotifyRecordOnThread](HcommThreadNotifyRecordOnThread.md) 完全一致，差别仅在于 notifyId 的来源（acl 创建 vs Thread 的 Notify 槽）。
