# HcommLocalReduceOnThread

## 产品支持情况

- Ascend 950PR/Ascend 950DT：支持
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：支持
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：支持

## 功能说明

提供本地归约操作，将src指向的长度为count\*sizeof\(dataType\)的内存数据，与dst所指向的相同长度的内存数据进行reduceOp操作，并将结果输出到dst中。

## 函数原型

```c
int32_t HcommLocalReduceOnThread(ThreadHandle thread, void *dst, const void *src, uint64_t count, HcommDataType dataType, HcommReduceOp reduceOp)
```

## 参数说明

| 参数名 | 输入/输出 | 描述 |
| --- | --- | --- |
| thread | 输入 | 通信线程句柄，为通过[HcclThreadAcquire](../../../control_plane_api/comms_domain_resource_mgmt/HcclThreadAcquire.md)接口获取到的threads。<br>ThreadHandle类型的定义请参见[ThreadHandle](../../../datatype_definition/ThreadHandle.md)。 |
| dst | 输出 | 目的地址，Device内存。 |
| src | 输入 | 源地址，Device内存。 |
| count | 输入 | 元素个数。 |
| dataType | 输入 | 数据类型，支持：int8、int16、int32、float16、float32、bfp16。<br>HcommDataType类型的定义请参见[HcommDataType](../../../datatype_definition/HcommDataType.md)。 |
| reduceOp | 输入 | 归约操作类型，支持：sum、max、min。<br>HcommReduceOp类型的定义请参见[HcommReduceOp](../../../datatype_definition/HcommReduceOp.md)。 |

## 返回值

int32_t：接口成功返回0，其他失败。

## 约束说明

dst、src内存需要为device内存。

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
// 执行Device侧的Reduce操作
uint64_t count = memSize / SIZE_TABLE[HCCL_DATA_TYPE_FP32];
HcommLocalReduceOnThread(thread, outputMem, inputMem, count, HCCL_DATA_TYPE_FP32, HCCL_REDUCE_SUM);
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
uint64_t sizeOfFP32 = 4;
uint64_t count = len / sizeOfFP32;
HcommLocalReduceOnThread(thread, dst, src, count, HCOMM_DATA_TYPE_FP32, HCOMM_REDUCE_SUM);
```

## 实现说明

### 源码位置

| 角色 | 文件 | 关键行 |
| --- | --- | --- |
| 接口声明 | `include/hcomm_primitives.h` | 163 |
| AICPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc` | 132 |
| CPU_TS 适配实现 | `src/base_comm/primitives/api_c_adpt/cpu_primitives_c_adpt.cc` | 96 |
| A5 底层（Thread） | `src/base_comm/resources/comm_engine_res/threads/aicpu_ts_thread.cc` | `LocalReduce` 303 |
| A5 SQE 构造 | `src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_a5.cc` | `SdmaReduce` 309 |
| 非 A5 底层（dispatcher） | `src/legacy/ascend910/platform/comm_primitive/hccl_primitive_local.cc` | `HcclLocalCopyReduce` 49 |

### 整体设计

该接口是同设备本地归约原语，将 `src` 与 `dst` 两块 Device 内存按 `reduceOp` 归约后写回 `dst`。适配层先判空并把字节数换算为 `len = count * SIZE_TABLE[dataType]`（`SIZE_TABLE` 为数据类型→字节数查表，定义于 `pkg_inc/hccl/dtype_common.h`）。归约与拷贝共用同一条 **SDMA memcpy SQE**，区别仅在于 SQE 的 `opcode` 字段非 0——**reduce 是在 SDMA 硬件通道搬运途中 inline 完成的**，不占用 AI Core。

### 数据类型与归约类型支持

- 非 A5 路径用 `IsSupportReduce()`（`aicpu_ts.cc:64` / `cpu_ts.cc:43`）校验：`dataType∈{FP32,FP16,INT8,INT16,INT32,BFP16}` 且 `reduceOp∈{SUM,MAX,MIN}` 才支持（不含 PROD）。
- A5 路径经 `mapHcommDataTypeToA5` / `mapHcommReduceOpToA5`（`aicpu_ts.cc:330/352`）映射到 `Hccl::DataType`/`Hccl::ReduceOp`，并用 `CheckDataTypeAndReduceOp` 校验（A5 侧 map 含 PROD）。

### 调用链

**A5 路径（Ascend 950）：**

```
HcommLocalReduceOnThread(thread, dst, src, count, dataType, reduceOp)
  -> len = count * SIZE_TABLE[dataType]
  -> AicpuTsThread::LocalReduce(dst, src, len, dataType, reduceOp)      // aicpu_ts_thread.cc:303
     -> LocalProcess(dst, src, len, SdmaReduce, ReportAicpuLocalReduceTask)   // :261 按 4GB 分片
        -> IAicpuTsThread::SdmaReduce(...)  // 校验+映射 u32->DataType/ReduceOp   aicpu_ts_thread_interface.cc:143
           -> RtsqA5::SdmaReduce(src, dst, size, 0, reduceIn)          // rtsq_a5.cc:309
              -> opcode = (starsOp | starsType)                        // ReduceOp/DataType -> STARS 硬件枚举
              -> BuildA5SqeSdmaCopy(streamId, taskId, opcode, sqeBuf)  // 复用 memcpy SQE，opcode!=0
              -> RefreshInfo()                                          // eager 即发 / batch 攒批
```

**非 A5 路径（Atlas A2/A3）：**

```
HcommLocalReduceOnThread(...)
  -> IsSupportReduce(dataType, reduceOp) 校验
  -> stream = GetStream(thread)
  -> HcclLocalCopyReduce(stream, &dstBuf, &srcBuf, reduceInfo)         // hccl_primitive_local.cc:49
     -> DispatcherPub::InlineReduceAsync(src, count, dataType, reduceOp, *stream, dst, ...)
        -> (AICPU 环境为 DispatcherAiCpu::InlineReduceAsync，dispatcher_aicpu.cc:875)
           -> 按 4GB 分片 addOneMemcpySqe_(..., rtReduceOp, ...)       // 构造带 reduce 的 SDMA SQE
```

### 关键点说明

- **inline reduce**：无论 A5 还是非 A5，归约都由 SDMA 引擎在搬运时完成（profiling 上报为 `TASK_REDUCE_INLINE`），`opcode`/`rtReduceOp` 携带归约算子与数据类型。
- **分片**：数据超过 4GB（`SDMA_SEND_MAX_SIZE` / `HCCL_SDMA_MAX_COUNT_4GB`）按 4GB 切片循环下发多个 SQE。
- **eager vs batch / 下发机制 / 异常收敛 / 返回值**：与 [HcommLocalCopyOnThread](HcommLocalCopyOnThread.md) 一致。

### 关键代码片段

**1. 适配层入口：字节数换算 + 双路径分派**（`aicpu_ts_primitives_c_adpt.cc:132`）：

```cpp
int32_t HcommLocalReduceOnThread(ThreadHandle thread, void *dst, const void *src, uint64_t count,
    HcommDataType dataType, HcommReduceOp reduceOp)
{
    CHK_PTR_NULL(dst);  CHK_PTR_NULL(src);
    AddThread(thread);
    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    uint64_t len = count * SIZE_TABLE[dataType];          // 元素个数 -> 字节数

    HcclResult ret = HCCL_SUCCESS;
    if (threadPtr->IsDeviceA5()) {                        // A5 路径
        EXCEPTION_CATCH(ret = threadPtr->LocalReduce(dst, src, len, dataType, reduceOp), ret = HCCL_E_INTERNAL);
    } else {                                              // 非 A5 路径
        CHK_PRT_RET(!IsSupportReduce(dataType, reduceOp), HCCL_ERROR("Not support reduce ..."), HCCL_E_PARA);
        HcclBuf srcBuf{const_cast<void *>(src), len, nullptr};
        HcclBuf dstBuf{dst, len, nullptr};
        HcclReduceInfo reduceInfo{static_cast<HcclDataType>(dataType), static_cast<HcclReduceOp>(reduceOp)};
        Stream *stream = GetStream(thread);
        CHK_PTR_NULL(stream);
        ret = HcclLocalCopyReduce(stream, &dstBuf, &srcBuf, reduceInfo);
    }
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[%s] FAIL. ...", __func__, ...), ret);
    return HCCL_SUCCESS;
}
```

**2. A5 底层：reduceOp/dataType 映射为 STARS 硬件枚举，构造带 reduce 的 SDMA SQE**（`rtsq_a5.cc:295`、`:309`）：

```cpp
// 逻辑 ReduceOp -> STARS 内存搬运操作枚举
const std::unordered_map<ReduceOp, RtStarsMemcpyAsyncOperationKind, ...> ReduceOpToStarsOpKindMap = {
    {ReduceOp::SUM, RT_STARS_MEMCPY_ASYNC_OP_KIND_ADD},
    {ReduceOp::MAX, RT_STARS_MEMCPY_ASYNC_OP_KIND_MAX},
    {ReduceOp::MIN, RT_STARS_MEMCPY_ASYNC_OP_KIND_MIN}, ...};

void RtsqA5::SdmaReduce(u64 srcAddr, u64 dstAddr, u32 size, u32 partId, const ReduceIn &reduceIn)
{
    // 不支持的组合直接抛异常（被上层 EXCEPTION_CATCH 收敛为 HCCL_E_INTERNAL）
    if (UNLIKELY(未命中映射表)) { THROW<InternalException>("Sdma does not support reduceOp ... dataType ..."); }

    u8 op   = ReduceOpToStarsOpKindMap.at(reduceIn.reduceOp);
    u8 type = DataTypeToStarsDataTypeMap.at(reduceIn.dataType);
    // 与 SdmaCopy 复用同一构造函数，仅 opcode 非 0 = (op | type)
    BuildA5SqeSdmaCopy(streamId_, taskId_, dstAddr, srcAddr, size, RTSQ_A5_PART_ID, (op | type), GetCurrSqeBuffer());
    RefreshInfo();
}
```

**3. 非 A5 底层：经 dispatcher 下发 InlineReduceAsync**（`hccl_primitive_local.cc:49`）：

```cpp
HcclResult HcclLocalCopyReduce(StreamHandle streamHandle, HcclBuf *dst, HcclBuf *src, HcclReduceInfo reduceInfo)
{
    hccl::DispatcherPub* dispatcherPtr = nullptr;
    CHK_RET(GetPubDispatcher(&dispatcherPtr));
    hccl::Stream *stream = reinterpret_cast<hccl::Stream*>(streamHandle);
    // 元素个数 = 字节数 / 单元素字节；linkType = LINK_ONCHIP 表示片内
    return dispatcherPtr->InlineReduceAsync(src->addr, src->len / SIZE_TABLE[reduceInfo.dataType],
        reduceInfo.dataType, reduceInfo.reduceOp, *stream, dst->addr, INVALID_VALUE_RANKID, hccl::LinkType::LINK_ONCHIP);
}
```

`DispatcherAiCpu::InlineReduceAsync`（`dispatcher_aicpu.cc:875`）内部同样按 4GB 分片循环，逐片 `addOneMemcpySqe_(..., rtReduceOp, ...)` 构造带 reduce 的 SDMA memcpy SQE。
