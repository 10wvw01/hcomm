"# HcommSendWithImm 接口实现修改方案

## 1. 概述
本文档描述了在 AICPU TS 侧新增 `HcommSendWithImmOnThread` 接口的完整修改方案。
该接口支持带立即数（Immediate Data）的数据发送，属于纯双边语义（对端通过特殊 CQE 接收立即数）。
根据需求，本方案去除了不必要的远端地址参数，仅需基于 A5 芯片路径支持。

## 2. 调用链路

> **重要提示**: `HcommSendWithImmOnThread` 的代码逻辑完全参考 `HcommWriteOnThread`，
> 仅在底层 WQE 构建时使用 `UDMA_OPC_SEND_WITH_IMM` 操作码并填充 immData 字段。
> `HcommWriteOnThread` 的完整调用链参见 [附录 A](#附录-a-hcommwriteonthread-调用链)。

### A5 芯片路径（`IsDeviceA5()` 为 true）

```
HcommSendWithImmOnThread (aicpu_ts_primitives_c_adpt.cc)
  └─ reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel)
  └─ threadPtr->GetStreamLitePtr() 获取 StreamLite
  └─ transportLitePtr->BuildLocRmaBufferLite(src, len, locRmaBuf)  构建本地 RMA buffer
  └─ transportLitePtr->SendWithImm(locRmaBuf, immData, *streamLitePtr)
       └─ UbTransportLiteImpl::SendWithImm (ub_transport_lite_impl.cc)
            └─ GetRmaBufSlicelite(loc)  获取本地地址切片
            └─ connVec[0]->SendWithImm(locRmaBufSlicelite, immData, cfg, stream, connOut)
                 └─ UbConnLite::SendWithImm (ub_conn_lite.cc)
                      └─ ProcessSlices(loc, dummyRmt, lambda)  本端数据分片（远端用 dummyRmt 占位）
                           └─ FillCommSqe(&(sqe->comm), rmtSlice, cfg, UDMA_OPC_SEND_WITH_IMM, cqeEnable)
                                填充通用 SQE，设置 Opcode 为 SEND_WITH_IMM
                           └─ FillLocalSgeSqe(&(sqe->u.sge), locSlice)  填充本地 SGE
                           └─ sqe.comm.immData.immDataLow = immData  填充立即数
                           └─ ProcessOneWqe(&sqe, UDMA_OPC_SEND_WITH_IMM, stream)  写入硬件 WQE 队列
            └─ BuildUbDbSendTask(stream, connVec[0]->GetUbJettyLiteId(), connOut.pi)  敲 doorbell
```

### 非 A5 芯片路径（`IsDeviceA5()` 为 false）

直接返回 `HCCL_E_NOT_SUPPORT`。

### 与 HcommWriteOnThread 的差异

| 对比项 | HcommWriteOnThread | HcommSendWithImmOnThread |
|--------|--------------------|--------------------------|
| 远端地址 | 需要，构造 `rmtBuf` 并传入 | 不需要，无 `dst` 参数 |
| 底层 opcode | `UDMA_OPC_WRITE` | `UDMA_OPC_SEND_WITH_IMM` |
| immData 填充 | 无 | `sqe.comm.immData.immDataLow = immData` |
| ProcessSlices 远端参数 | 真实远端地址切片 | `dummyRmt(0,0,0,0,0,0)` 占位 |
| 非 A5 分支 | 走 `HcclRemoteWrite` 旧路径 | 直接返回 `HCCL_E_NOT_SUPPORT` |

## 3. 涉及文件清单
修改涉及以下 8 个文件：
1. `include/hcomm_primitives.h`
2. `src/legacy/ascend950/unified_platform/resource/transport/aicpu/base_transport_lite_impl.h`
3. `src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.h`
4. `src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc`
5. `src/legacy/ascend950/unified_platform/resource/connection/aicpu/udma_data_struct.h`
6. `src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.h`
7. `src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc`
8. `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc`

## 4. 详细修改步骤

### 4.1 API 层：新增接口声明
**文件**: `include/hcomm_primitives.h`
**操作**: 在数据读写相关接口区域，新增 C 接口声明。

```c
/**
 * @brief 带立即数发送数据到对端（纯双边语义，对端通过特殊CQE接收立即数）
 * @param[in] thread   线程句柄
 * @param[in] channel  通道句柄
 * @param[in] src      本端源内存地址
 * @param[in] len      发送数据长度
 * @param[in] immData  携带的立即数 (32-bit)
 * @return int32_t 执行结果状态码
 */
extern int32_t HcommSendWithImmOnThread(
    ThreadHandle thread, ChannelHandle channel, const void *src, uint64_t len, uint32_t immData);
```

### 4.2 传输层基类：新增虚函数声明
**文件**: `src/legacy/ascend950/unified_platform/resource/transport/aicpu/base_transport_lite_impl.h`
**操作**: 在 `BaseTransportLiteImpl` 类中新增 `SendWithImm` 虚函数（空实现）。

```cpp
    virtual void SendWithImm(const RmaBufferLite &loc, uint32_t immData, const StreamLite &stream)
    {
        (void)loc;
        (void)immData;
        (void)stream;
    }
```

### 4.3 底层传输层：`UbTransportLiteImpl` 扩展
**文件**: `src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.h`
**操作**: 在类中添加 `override` 方法声明。

```cpp
    void SendWithImm(const RmaBufferLite &loc, uint32_t immData, const StreamLite &stream) override;
```

**文件**: `src/legacy/ascend950/unified_platform/resource/transport/aicpu/ub_transport_lite_impl.cc`
**操作**: 实现该方法，仅需提取本端地址切片，无需远端切片。

```cpp
void UbTransportLiteImpl::SendWithImm(const RmaBufferLite &loc, uint32_t immData, const StreamLite &stream)
{
    SqeConfigLite cfg;
    SetFenceConfig(cfg);
    auto taskId = stream.GetRtsq()->GetTaskId();

    auto locRmaBufSlicelite = GetRmaBufSlicelite(loc);
    
    // 调用底层 UbConnLite 的 SendWithImm 方法，无需传入远端地址
    connVec[0]->SendWithImm(locRmaBufSlicelite, immData, cfg, stream, connOut);
    BuildUbDbSendTask(stream, connVec[0]->GetUbJettyLiteId(), connOut.pi);

    // 预留 Profiling 上报逻辑
    // ProfilingProcess(...)
}
```

### 4.4 数据结构修改：`UdmaSqeCommon` 支持 immData 字段
**文件**: `src/legacy/ascend950/unified_platform/resource/connection/aicpu/udma_data_struct.h`
**操作**: 将 `UdmaSqeCommon` 中的 `rmtAddrLow`/`rmtAddrHigh` 字段重构为 union，同时支持 `rmtAddr` 和 `immData` 两种语义。

```cpp
    union {
        struct {
            uint32_t rmtAddrLow;
            uint32_t rmtAddrHigh;
        } rmtAddr;
        struct {
            uint32_t immDataLow;
            uint32_t immDataHigh;
        } immData;
    };
```

> **注意**: `UdmaSqe` 结构体不需要此修改，保持原有的 `rmtAddrLow`/`rmtAddrHigh` 字段不变。

### 4.5 底层连接层：`UbConnLite` 具体实现（核心修改）
**文件**: `src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.h`
**操作**: 新增 `SendWithImm` 方法声明。

```cpp
    void SendWithImm(const RmaBufSliceLite &loc, uint32_t immData, const SqeConfigLite &cfg,
                     const StreamLite &stream, ConnLiteOperationOut &out);
```

**文件**: `src/legacy/ascend950/unified_platform/resource/connection/aicpu/ub_conn_lite.cc`
**操作**: 实现 WQE 构建逻辑，复用 `UdmaSqeWrite` 结构，填充 `UDMA_OPC_SEND_WITH_IMM` 操作码，并将立即数填入 `immData` 字段。

```cpp
void UbConnLite::SendWithImm(const RmaBufSliceLite &loc, uint32_t immData, const SqeConfigLite &cfg,
                             const StreamLite &stream, ConnLiteOperationOut &out)
{
    HCCL_INFO("[UbConnLite::%s] start, immData[%u]", __func__, immData);

    // 双边语义无需远端地址，构造全0的dummyRmt仅为满足FillCommSqe函数签名
    RmtRmaBufSliceLite dummyRmt(0, 0, 0, 0, 0, 0);

    // 复用 ProcessSlices 逻辑进行本端数据分片
    ProcessSlices(loc, dummyRmt, [&](const RmaBufSliceLite &locSlice, const RmtRmaBufSliceLite &rmtSlice, u32 cqeEnable) {
        UdmaSqeWrite sqe{};
        sqe.comm.inlineEn = 0;
        
        // 填充通用 SQE 字段，设置 Opcode 为 SEND_WITH_IMM
        FillCommSqe(&(sqe.comm), rmtSlice, cfg, UdmaSqOpcode::UDMA_OPC_SEND_WITH_IMM, cqeEnable);
        
        // 填充本地 SGE
        FillLocalSgeSqe(&(sqe.u.sge), locSlice);
        if (sqe.u.sge.length == 0) {
            sqe.comm.sgeNum = 0;
        }

        // 将 32 位立即数填入 immData 字段，供硬件组装 CQE 使用
        sqe.comm.immData.immDataLow = immData;
        sqe.comm.immData.immDataHigh = 0;

        // 写入硬件 WQE 队列
        ProcessOneWqe(&sqe, UdmaSqOpcode::UDMA_OPC_SEND_WITH_IMM, stream);
    });

    out.pi = pi;
    HCCL_INFO("[UbConnLite::%s] end, ConnLiteOperationOut.pi = %u, conn[%s]", __func__, out.pi, Describe().c_str());
}
```

### 4.6 适配层：实现 C API 逻辑
**文件**: `src/base_comm/primitives/api_c_adpt/aicpu_ts_primitives_c_adpt.cc`
**操作**: 严格参考 `HcommWriteOnThread` 的实现模式实现 `HcommSendWithImmOnThread`，仅实现 `IsDeviceA5()` 分支，非 A5 分支返回 `HCCL_E_NOT_SUPPORT`。

```cpp
int32_t HcommSendWithImmOnThread(ThreadHandle thread, ChannelHandle channel, const void *src, uint64_t len, uint32_t immData)
{
    HCCL_INFO("[%s] START. thread[0x%llx], channel[0x%llx], src[0x%llx], len[%llu], immData[%u].",
        __func__, thread, channel, src, len, immData);

    CHK_PTR_NULL(src);
    AddThread(thread);

    Thread *const threadPtr = reinterpret_cast<Thread *>(thread);
    CHK_PTR_NULL(threadPtr);

    HcclResult ret = HCCL_SUCCESS;
    if (threadPtr->IsDeviceA5()) {
        auto *const transportLitePtr = reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel);
        CHK_PTR_NULL(transportLitePtr);
        auto *const streamLitePtr = static_cast<Hccl::StreamLite *>(threadPtr->GetStreamLitePtr());
        CHK_PTR_NULL(streamLitePtr);

        Hccl::RmaBufferLite locRmaBuf;
        ret = transportLitePtr->BuildLocRmaBufferLite(reinterpret_cast<uintptr_t>(src), len, locRmaBuf);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s] FAIL at BuildLocRmaBufferLite. thread[0x%llx], channel[0x%llx], src[0x%llx], len[%llu], immData[%u].",
            __func__, thread, channel, src, len, immData), ret);

        EXCEPTION_CATCH(transportLitePtr->SendWithImm(locRmaBuf, immData, *streamLitePtr), ret = HCCL_E_INTERNAL);
    } else {
        ret = HCCL_E_NOT_SUPPORT;
    }
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[%s] FAIL. thread[0x%llx], channel[0x%llx], src[0x%llx], len[%llu], immData[%u].",
        __func__, thread, channel, src, len, immData), ret);
    HCCL_INFO("[%s] SUCCESS.", __func__);
    return HCCL_SUCCESS;
}
```
"

## 附录 A: HcommWriteOnThread 调用链

### A5 芯片路径（`IsDeviceA5()` 为 true）

```
HcommWriteOnThread (aicpu_ts_primitives_c_adpt.cc)
  └─ reinterpret_cast<Hccl::BaseTransportLiteImpl *>(channel)
  └─ threadPtr->GetStreamLitePtr() 获取 StreamLite
  └─ transportLitePtr->BuildLocRmaBufferLite(src, len, locRmaBuf)  构建本地 RMA buffer
  └─ const Hccl::Buffer rmtBuf{reinterpret_cast<uintptr_t>(dst), len}  构造远端 Buffer
  └─ transportLitePtr->Write(locRmaBuf, rmtBuf, *streamLitePtr)
       └─ UbTransportLiteImpl::Write (ub_transport_lite_impl.cc)
            └─ GetRmaBufSlicelite(loc)  获取本地地址切片
            └─ GetRmtRmaBufSliceLite(rmt)  获取远端地址切片
            └─ connVec[0]->Write(locRmaBufSlicelite, rmtRmaBufSlicelite, cfg, stream, connOut)
                 └─ UbConnLite::Write (ub_conn_lite.cc)
                      └─ ProcessSlices(loc, rmt, lambda)  数据分片
                           └─ FillOneSqeWrite(locSlice, rmtSlice, cfg, &sqe, UDMA_OPC_WRITE, cqeEnable)
                                └─ FillCommSqe(&(sqe->comm), rmt, cfg, UDMA_OPC_WRITE, cqeEnable)
                                     填充通用 SQE，设置 Opcode 为 WRITE
                                └─ FillLocalSgeSqe(&(sqe->u.sge), loc)  填充本地 SGE
                           └─ ProcessOneWqe(&sqe, UDMA_OPC_WRITE, stream)  写入硬件 WQE 队列
            └─ BuildUbDbSendTask(stream, connVec[0]->GetUbJettyLiteId(), connOut.pi)  敲 doorbell
            └─ ProfilingProcess(...)  上报 profiling
```

### 非 A5 芯片路径（`IsDeviceA5()` 为 false）

```
HcommWriteOnThread (aicpu_ts_primitives_c_adpt.cc)
  └─ GetStream(thread) 获取 Stream
  └─ HcclRemoteWrite(stream, channel, &rmtBuf, &locBuf)
```
