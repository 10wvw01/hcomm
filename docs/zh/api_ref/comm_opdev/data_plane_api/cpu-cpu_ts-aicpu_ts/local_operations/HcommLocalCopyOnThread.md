# HcommLocalCopyOnThread

## 产品支持情况

- Ascend 950PR/Ascend 950DT：支持
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：支持
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：支持

## 功能说明

提供本地内存拷贝功能，将src指向的长度为len的内存数据，拷贝到dst所指向的相同长度的内存中。

## 函数原型

```c
int32_t HcommLocalCopyOnThread(ThreadHandle thread, void *dst, const void *src, uint64_t len)
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| thread | 输入 | 通信线程句柄，为通过[HcclThreadAcquire](../../../control_plane_api/comms_domain_resource_mgmt/HcclThreadAcquire.md)接口获取到的threads。<br>ThreadHandle的类型的定义请参见[ThreadHandle](../../../datatype_definition/ThreadHandle.md)。 |
| dst | 输出 | 目的内存地址，Device内存。 |
| src | 输入 | 源内存地址，Device内存。 |
| len | 输入 | 数据长度（字节）。 |

## 返回值

int32_t：接口成功返回0，其他失败。

## 约束说明

dst、src内存是申请的device内存。

在Ascend 950PR/Ascend 950DT上，仅支持AICPU_TS模式下、在Device侧调用该接口。

## 调用示例

```c
HcclComm comm;
CommEngine engine = COMM_ENGINE_CPU_TS;
aclrtStream stream;
aclrtCreateStream(&stream);
ThreadHandle thread;
HcclResult result = HcclThreadAcquireWithStream(comm, engine, stream, 2, &thread);

// 申请device内存
uint64_t memSize = 256;
s32 policy = static_cast<int>(ACL_MEM_TYPE_HIGH_BAND_WIDTH) | static_cast<int>(ACL_MEM_MALLOC_HUGE_FIRST);
aclrtMallocAttrValue moduleIdValue;
moduleIdValue.moduleId = HCCL;
aclrtMallocAttribute attrs{.attr = ACL_RT_MEM_ATTR_MODULE_ID, .value = moduleIdValue};
aclrtMallocConfig cfg{.attrs = &attrs, .numAttrs = 1};

void* inputMem;
void* outputMem;
aclrtMallocWithCfg(&inputMem, memSize, static_cast<aclrtMemMallocPolicy>(policy), &cfg);
aclrtMallocWithCfg(&outputMem, memSize, static_cast<aclrtMemMallocPolicy>(policy), &cfg);
// 执行D2D拷贝
HcommLocalCopyOnThread(thread, outputMem, inputMem, memSize);
```

在Ascend 950PR/Ascend 950DT上，该函数需要编译到Device侧使用：

```c
HcclComm comm;
CommEngine engine = COMM_ENGINE_AICPU_TS;

void *cclBufferAddr = nullptr;
uint64_t cclBufferSize = 0;
HcclGetHcclBuffer(comm, &cclBufferAddr, &cclBufferSize);
ThreadHandle thread;
HcclThreadAcquire(comm, engine, 1, 1, &thread);

// 其余资源申请
// 拷贝参数并Launch Kernel

// Device侧算法编排
uint64_t len = 256;
void *src = param.userIn;
void *dst = param.cclBuf;
// 执行D2D拷贝
HcommLocalCopyOnThread(thread, dst, src, len);
```

## 实现说明

### 源码位置

| 角色 | 文件 | 关键行 |
| --- | --- | --- |
| 接口声明 | `include/hcomm_primitives.h` | 151 |
| AICPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` | 106 |
| CPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/cpu_primitives_c_adpt.cc` | 69 |
| A5 底层（Thread） | `src/base_comm/resources/comm_engine_res/threads/aicpu_ts_thread.cc` | `LocalCopy` 291、`LocalProcess` 261 |
| A5 SQE 构造 | `src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc` | `SdmaCopy` 285 |
| 非 A5 底层（dispatcher） | `src/legacy/ascend910/platform/comm_primitive/hccl_primitive_local.cc` | `HcclLocalCopy` 32 |

### 整体设计

该接口是同设备（Device 内）异步内存拷贝原语。适配层（`HcommLocalCopyOnThread`）先做入参判空（`CHK_PTR_NULL(dst/src)`）与 `AddThread(thread)`（仅 batch 模式记录 thread，见下文），再把 `ThreadHandle`（本质是 `uint64_t`）`reinterpret_cast` 成 `hccl::Thread*`，随后按设备类型 `threadPtr->IsDeviceA5()` 二分派为两条实现路径。搬运统一走 **SDMA** 硬件通道，不占用 AI Core。

### 调用链

**A5 路径（Ascend 950，`IsDeviceA5()==true`）：**

```
HcommLocalCopyOnThread(thread, dst, src, len)
  -> AicpuTsThread::LocalCopy(dst, src, len)                    // aicpu_ts_thread.cc:291
     -> AicpuTsThread::LocalProcess(dst, src, len, SdmaCopy, reportOp)   // :261 按 4GB 分片循环
        -> IAicpuTsThread::SdmaCopy(dstAddr, srcAddr, realSize)          // aicpu_ts_thread_interface.cc:122
           -> StreamLite::GetRtsq()->SdmaCopy(srcAddr, dstAddr, size, 0) // rtsq_a5.cc:285
              -> BuildA5SqeSdmaCopy(streamId, taskId, opcode=0, sqeBuf)  // sqe_build_a5.h:150 构造 64B SQE
              -> RtsqA5::RefreshInfo()                                    // rtsq_a5.cc:219 eager 即发 / batch 攒批
```

**非 A5 路径（Atlas A2/A3，`IsDeviceA5()==false`）：**

```
HcommLocalCopyOnThread(thread, dst, src, len)
  -> stream = GetStream(thread)                                // thread.h:125 由 thread 取 Stream*
  -> HcclLocalCopy(stream, &dstBuf, &srcBuf)                    // hccl_primitive_local.cc:32
     -> GetPubDispatcher(&dispatcherPtr)                        // 取当前通信域 dispatcher 上下文
     -> DispatcherPub::MemcpyAsync(dstDevMem, srcDevMem, *stream)   // 生成 memcpy 任务/SQE
        -> (AICPU 环境为 DispatcherAiCpu::MemcpyAsync，构造 SDMA memcpy SQE)
```

### 关键点说明
 
- **参数含义**：`dst`/`src` 均为 Device 内存地址；`len` 为字节数。A5 路径把 `len` 按 `SDMA_SEND_MAX_SIZE = 4GB` 分片，逐片下发 SQE。
- **A5 SQE**：类型为 `RT_91095_SQE_TYPE_SDMA`，`opcode=0` 表示纯搬运（不带 reduce）。SQE 填入 `src/dstAddrLow/High`、`lengthMove=size`。由 STARS 引擎的 SDMA 通道执行 D2D 拷贝。
- **eager vs batch**：`RtsqA5::RefreshInfo()` 是分水岭——eager 模式（`launchFlag_==true && !IsBatchLaunchMode()`）每落一个 SQE 立即 `LaunchTask()` 敲 doorbell；batch 模式仅攒进本地 `locBuf`，攒满 128 个或 `HcommBatchModeEnd` 时统一下发。
- **下发机制**：`LaunchTask()` 把 `locBuf` 拷进 RTSQ 队列 VA，再 `ConfigSqTail()`（`halSqCqConfig` 写 SQ tail 寄存器）触发硬件消费，即 doorbell。
- **异常收敛**：A5 路径用 `EXCEPTION_CATCH` 包裹底层调用，把可能抛出的 C++ 异常收敛为 `HCCL_E_INTERNAL`，避免异常穿透 C 接口边界。
- **返回值**：成功返回 `HCCL_SUCCESS(0)`；指针空返回 `HCCL_E_PTR`；底层失败原样上抛错误码。

### 关键代码片段

**1. 适配层入口与双路径分派**（`aicpu_ts_primitives_c_adpt.cc:106`）：

```cpp
int32_t HcommLocalCopyOnThread(ThreadHandle thread, void *dst, const void *src, uint64_t len)
{
    CHK_PTR_NULL(dst);
    CHK_PTR_NULL(src);
    AddThread(thread);                                    // 仅 batch 模式记录 thread

    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);   // 句柄还原为对象指针
    CHK_PTR_NULL(threadPtr);

    HcclResult ret = HCCL_SUCCESS;
    if (threadPtr->IsDeviceA5()) {                        // A5(950) 路径
        EXCEPTION_CATCH(ret = threadPtr->LocalCopy(dst, src, len), ret = HCCL_E_INTERNAL);
    } else {                                              // 非 A5(A2/A3) 路径
        HcclBuf srcBuf{const_cast<void *>(src), len, nullptr};
        HcclBuf dstBuf{dst, len, nullptr};
        Stream *stream = GetStream(thread);
        CHK_PTR_NULL(stream);
        ret = HcclLocalCopy(stream, &dstBuf, &srcBuf);
    }
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[%s] FAIL. ...", __func__, ...), ret);
    return HCCL_SUCCESS;
}
```

**2. A5 底层：4GB 分片 + 构造 SDMA SQE**（`aicpu_ts_thread.cc:291` / `rtsq_a5.cc:285`）：

```cpp
// LocalProcess 模板：按 SDMA_SEND_MAX_SIZE(4GB) 分片循环下发
while (remainSize > 0) {
    uint64_t realSize = remainSize > SDMA_SEND_MAX_SIZE ? SDMA_SEND_MAX_SIZE : remainSize;
    u32 taskId = rtsq->GetTaskId();
    CHK_RET(op(dstAddr + doneSize, srcAddr + doneSize, realSize));   // op = SdmaCopy
    CHK_RET(reportOp(...));                                          // profiling 上报
    doneSize += realSize;  remainSize -= realSize;
}

// RtsqA5::SdmaCopy —— opcode 填 0 表示纯搬运（无 reduce）
void RtsqA5::SdmaCopy(u64 srcAddr, u64 dstAddr, u32 size, u32 partId)
{
    BuildA5SqeSdmaCopy(streamId_, taskId_, dstAddr, srcAddr, size, RTSQ_A5_PART_ID, 0, GetCurrSqeBuffer());
    RefreshInfo();                                        // eager 即发 / batch 攒批
}
```

**3. 64B SDMA SQE 构造**（`sqe_build_a5.h:150`）：

```cpp
inline void BuildA5SqeSdmaCopy(..., u32 opcode, uint8_t * const sqeIn)
{
    Rt91095StarsMemcpySqe *sqe = (Rt91095StarsMemcpySqe *)sqeIn;
    sqe->header.type = RT_91095_SQE_TYPE_SDMA;            // SDMA 类型
    sqe->opcode      = opcode;                            // 0=拷贝，非0=reduce(op|type)
    sqe->u.strideMode0.lengthMove  = size;
    sqe->u.strideMode0.srcAddrLow  = (uint32_t)(srcAddr & 0xffffffff);
    sqe->u.strideMode0.srcAddrHigh = (uint32_t)(srcAddr >> 32);
    sqe->u.strideMode0.dstAddrLow  = (uint32_t)(dstAddr & 0xffffffff);
    sqe->u.strideMode0.dstAddrHigh = (uint32_t)(dstAddr >> 32);
}
```

**4. 非 A5 底层：经 dispatcher 下发 MemcpyAsync**（`hccl_primitive_local.cc:32`）：

```cpp
HcclResult HcclLocalCopy(StreamHandle streamHandle, HcclBuf *dst, HcclBuf *src)
{
    hccl::DeviceMem srcDevMem(src->addr, src->len);
    hccl::DeviceMem dstDevMem(dst->addr, dst->len);
    hccl::Stream *stream = reinterpret_cast<hccl::Stream*>(streamHandle);

    hccl::DispatcherPub* dispatcherPtr = nullptr;
    CHK_RET(GetPubDispatcher(&dispatcherPtr));            // 取当前通信域 dispatcher 上下文
    return dispatcherPtr->MemcpyAsync(dstDevMem, srcDevMem, *stream);
}
```

**5. eager/batch 下发分水岭**（`rtsq_a5.cc:219`）：

```cpp
void RtsqA5::RefreshInfo()
{
    SetTaskIdBySqeId();                                   // taskId 前进（不足时批量领 1024 个）
    pendingSqeCnt++;
#ifdef CCL_KERNEL_AICPU
    if (launchFlag_ && !IsBatchLaunchMode()) {            // eager：每个 SQE 立即下发
        LaunchTask();
        return;
    }
#endif
    if (pendingSqeCnt != PER_LAUNCH_SQE_CNT) return;      // batch：攒够 128 个才下发
    LaunchTask();
}

// LaunchTask 真正触发硬件：拷入 RTSQ VA + 写 SQ tail 寄存器(doorbell)
void RtsqA5::LaunchTask()
{
    if (pendingSqeCnt == 0) return;
    MakeSureAvailableSpace();                             // 反压：确保队列有空槽
    CopyLocBufToSq();                                     // locBuf -> RTSQ 队列内存
    u32 newTail = (sqTail_ + pendingSqeCnt) % sqDepth_;
    ConfigSqTail(newTail);                                // halSqCqConfig 写 tail = doorbell
    sqTail_ = newTail;  pendingSqeCnt = 0;
}
```
