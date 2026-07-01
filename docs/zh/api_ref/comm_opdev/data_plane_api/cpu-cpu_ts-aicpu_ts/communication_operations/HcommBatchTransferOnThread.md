# HcommBatchTransferOnThread

## 产品支持情况

- Ascend 950PR/Ascend 950DT：支持
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：支持
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：支持

## 功能说明

在指定线程和通道上异步提交一组传输任务。每个传输任务由[HcommBatchTransferDesc](../../../datatype_definition/HcommBatchTransferDesc.md)描述，支持单边写、单边读、写规约、带通知的写以及通知记录/等待等操作类型。

- 针对Atlas A3 /Atlas A2 ，支持单边写（HCOMM_TRANSFER_TYPE_WRITE）和单边读（HCOMM_TRANSFER_TYPE_READ）。
- 针对Ascend 950PR/Ascend 950DT，支持单边写（HCOMM_TRANSFER_TYPE_WRITE）、单边读（HCOMM_TRANSFER_TYPE_READ）、写规约（HCOMM_TRANSFER_TYPE_WRITE_REDUCE）、读规约（HCOMM_TRANSFER_TYPE_READ_REDUCE）、带通知的写（HCOMM_TRANSFER_TYPE_WRITE_WITH_NOTIFY）、带通知的写规约（HCOMM_TRANSFER_TYPE_WRITE_REDUCE_WITH_NOTIFY）以及通知记录（HCOMM_TRANSFER_TYPE_NOTIFY_RECORD）。

## 函数原型

```c
int32_t HcommBatchTransferOnThread(ThreadHandle thread, ChannelHandle channel,
    const HcommBatchTransferDesc *transferDescs, uint32_t transferDescNum)
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| thread | 输入 | 通信线程句柄。<br>ThreadHandle类型的定义可参见[ThreadHandle](../../../datatype_definition/ThreadHandle.md)。 |
| channel | 输入 | 通信通道句柄。<br>ChannelHandle类型的定义可参见[ChannelHandle](../../../datatype_definition/ChannelHandle.md)。 |
| transferDescs | 输入 | 批量传输描述符数组，数组中每个元素描述一个传输任务，按数组顺序依次提交。描述符定义参见[HcommBatchTransferDesc](../../../datatype_definition/HcommBatchTransferDesc.md)。 |
| transferDescNum | 输入 | 描述符数量，须大于0。 |

## 返回值

int32_t：接口成功返回0，其他失败。

## 约束说明

- 针对Atlas A3/Atlas A2 ，仅支持Device RoCE场景，且仅支持HCOMM_TRANSFER_TYPE_WRITE和HCOMM_TRANSFER_TYPE_READ类型，其他类型返回HCCL_E_NOT_SUPPORT。
- 针对Ascend 950PR/Ascend 950DT，仅支持AICPU_TS模式下UB场景、在Device侧调用该接口。

## 调用示例

**Atlas A3 /Atlas A2 示例**

```c
// 申请通信线程资源和通道资源（略）
// 获取本端和对端通信内存信息（略）

// 构造批量传输描述符
HcommBatchTransferDesc descs[2];

// 描述符1：单边写
descs[0].transType = HCOMM_TRANSFER_TYPE_WRITE;
descs[0].transferInfo.write.len = 4096;
descs[0].transferInfo.write.dst = remoteBuffer;    // 远端地址
descs[0].transferInfo.write.src = localBuffer;     // 本地地址

// 描述符2：单边写（带通知）
descs[1].transType = HCOMM_TRANSFER_TYPE_WRITE_WITH_NOTIFY;
descs[1].transferInfo.writeWithNotify.len = 8192;
descs[1].transferInfo.writeWithNotify.dst = remoteBuffer2;    // 远端地址
descs[1].transferInfo.writeWithNotify.src = localBuffer2;     // 本地地址
descs[1].transferInfo.writeWithNotify.notifyIdx = 0;          // 通知索引
// 提交批量传输
HcommBatchTransferOnThread(thread, channel, descs, 2);
```

**Ascend 950PR/Ascend 950DT示例**
```c

HcclComm comm;
// 通信域初始化（略）

// 申请通信线程资源
CommEngine engine = CommEngine::COMM_ENGINE_AICPU_TS;
uint32_t threadNum = 1;
uint32_t notifyNumPerThread = 2;
ThreadHandle thread;
HcclThreadAcquire(comm, engine, threadNum, notifyNumPerThread, &thread);

// 申请通信通道资源
uint32_t channelNum = 1;
HcclChannelDesc channelDesc;
HcclChannelDescInit(&channelDesc, channelNum);
ChannelHandle channel;
HcclChannelAcquire(comm, engine, &channelDesc, channelNum, &channel);

// 获取本端通信内存信息
void *localBuffer;
uint64_t localBufferSize;
HcclGetHcclBuffer(comm, &localBuffer, &localBufferSize);

// 获取对端通信内存信息
void *remoteBuffer;
uint64_t remoteBufferSize;
HcclChannelGetHcclBuffer(comm, channel, &remoteBuffer, &remoteBufferSize);

// 构造批量传输描述符
HcommBatchTransferDesc descs[2];

// 描述符1：单边写
descs[0].transType = HCOMM_TRANSFER_TYPE_WRITE;
descs[0].transferInfo.write.len = 4096;
descs[0].transferInfo.write.dst = remoteBuffer;
descs[0].transferInfo.write.src = localBuffer;

// 描述符2：带通知的写规约
uint64_t count = localBufferSize / sizeof(float);
descs[1].transType = HCOMM_TRANSFER_TYPE_WRITE_REDUCE_WITH_NOTIFY;
descs[1].transferInfo.writeReduceWithNotify.count = count;
descs[1].transferInfo.writeReduceWithNotify.dst = remoteBuffer;
descs[1].transferInfo.writeReduceWithNotify.src = localBuffer;
descs[1].transferInfo.writeReduceWithNotify.dataType = HCOMM_DATA_TYPE_FP32;
descs[1].transferInfo.writeReduceWithNotify.reduceOp = HCOMM_REDUCE_SUM;
descs[1].transferInfo.writeReduceWithNotify.notifyIdx = 0;

// 提交批量传输
HcommBatchTransferOnThread(thread, channel, descs, 2);

// 数据面操作
// ...

// 等待对端通知本端
uint32_t lclNotifyIdx = 0;
uint32_t notifyTimeout = 1800;
HcommChannelNotifyWaitOnThread(thread, channel, lclNotifyIdx, notifyTimeout);
```
