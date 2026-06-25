/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "local_ub_rma_buffer.h"

#include "sal.h"
#include "rma_buffer.h"
#include "null_ptr_exception.h"
#include "invalid_params_exception.h"
#include "exchange_ub_buffer_dto.h"
#include "rdma_handle_manager.h"
#include "inner_net_dev_manager.h"

namespace Hccl {

constexpr u32 TEN_MILLISECOND_OF_USLEEP = 10000;

LocalUbRmaBuffer::LocalUbRmaBuffer(std::shared_ptr<Buffer> buf, RdmaHandle rdmaHandle)
    : LocalUbRmaBufferBase(buf), rdmaHandle(rdmaHandle)
{
    if (rdmaHandle == nullptr) {
        THROW<NullPtrException>("LocalUbRmaBuffer's rdmaHandle is nullptr");
    }
    std::pair<u64, u64> alignBuf = BufAlign(buf->GetAddr(), buf->GetSize());

    const auto &tokenIdInfoPair = RdmaHandleManager::GetInstance().GetTokenIdInfo(rdmaHandle,
        BufferKey<uintptr_t, u64>{alignBuf.first, alignBuf.second});
    tokenIdHandle = tokenIdInfoPair.first;
    tokenId       = tokenIdInfoPair.second;
    tokenValue    = GetUbToken();
    HrtRaUbLocMemRegParam lmemReg{alignBuf.first, alignBuf.second, tokenValue, tokenIdHandle, 1};
    reqReg     = HrtRaUbLocalMemReg(rdmaHandle, lmemReg);
    memcpy_s(key, HRT_UB_MEM_KEY_MAX_LEN, reqReg.key, HRT_UB_MEM_KEY_MAX_LEN);

    HCCL_INFO("[LocalUbRmaBuffer::%s] end, rdmaHandle[%p], lmemHandle[0x%llx], reqReg.keySize[%u]", __func__, rdmaHandle,
               reqReg.handle, reqReg.keySize);
}

LocalUbRmaBuffer::LocalUbRmaBuffer(std::shared_ptr<Buffer> buf, RdmaHandle rdmaHandle,
    const LocalUbRmaBuffer &parent)
    : LocalUbRmaBufferBase(buf, true),
      rdmaHandle(rdmaHandle),
      tokenValue(parent.tokenValue),
      tokenId(parent.tokenId),
      tokenIdHandle(parent.tokenIdHandle),
      reqReg(parent.reqReg)
{
    if (rdmaHandle == nullptr) {
        THROW<NullPtrException>("LocalUbRmaBuffer alias rdmaHandle is nullptr");
    }

    auto ret = memcpy_s(key, HRT_UB_MEM_KEY_MAX_LEN, parent.key, HRT_UB_MEM_KEY_MAX_LEN);
    if (ret != EOK) {
        THROW<InvalidParamsException>("LocalUbRmaBuffer alias copy key failed");
    }

    HCCL_INFO("[LocalUbRmaBuffer::%s] alias, rdmaHandle[%p], lmemHandle[0x%llx], keySize[%u]", __func__, rdmaHandle,
               reqReg.handle, reqReg.keySize);
}

LocalUbRmaBuffer::LocalUbRmaBuffer(std::shared_ptr<Buffer> buf, void *netDevice, bool flag) : LocalUbRmaBufferBase(buf)
{
    (void)flag;
    if (netDevice == nullptr) {
        THROW<NullPtrException>("LocalUbRmaBuffer's netDevice is nullptr");
    }
    tokenValue = GetUbToken();
    netDev     = reinterpret_cast<HcclNetDevice *>(netDevice);
    rdmaHandle = netDev->GetRdmaHandle();

    std::pair<u64, u64> alignBuf = BufAlign(buf->GetAddr(), buf->GetSize());

    const auto &tokenIdInfoPair = netDev->GetTokenIdInfo(BufferKey<uintptr_t, u64>{alignBuf.first, alignBuf.second});
    tokenIdHandle               = tokenIdInfoPair.first;
    tokenId                     = tokenIdInfoPair.second;
    tokenValue                  = GetUbToken();
    HrtRaUbLocMemRegParam lmemReg{alignBuf.first, alignBuf.second, tokenValue, tokenIdHandle, 1};
    reqReg    = HrtRaUbLocalMemReg(rdmaHandle, lmemReg);
    memcpy_s(key, HRT_UB_MEM_KEY_MAX_LEN, reqReg.key, HRT_UB_MEM_KEY_MAX_LEN);
    HCCL_INFO("[LocalUbRmaBuffer::%s] end, rdmaHandle[%p], lmemHandle[0x%llx], reqReg.keySize[%u]", __func__, rdmaHandle,
              reqReg.handle, reqReg.keySize);
}

LocalUbRmaBuffer::LocalUbRmaBuffer(std::shared_ptr<Buffer> buf) : LocalUbRmaBufferBase(buf), rdmaHandle(nullptr)
{
    rtMemUbTokenInfo info;
    info.va   = buf->GetAddr();
    info.size = buf->GetSize();
    HrtUbDevQueryInfo(QUERY_PROCESS_TOKEN, &info);
    tokenId    = info.tokenId;
    tokenValue = info.tokenValue; // 未处理tokenIdHandle
    HCCL_INFO("LocalUbRmaBuffer Construct: buf=[%s]", buf->Describe().c_str());
}

string LocalUbRmaBuffer::Describe() const
{
    return StringFormat("LocalUbRmaBuffer[rdmaHandle=%p, buf=%s, reqReg.handle=0x%llx]",
                        rdmaHandle, buf->Describe().c_str(),
                        static_cast<unsigned long long>(reqReg.handle));
}

std::unique_ptr<Serializable> LocalUbRmaBuffer::GetExchangeDto()
{
    std::unique_ptr<ExchangeUbBufferDto> dto = make_unique<ExchangeUbBufferDto>(buf->GetAddr(),
        buf->GetSize(),
        buf->GetMemType(),
        buf->GetMemInfo().c_str(),
        tokenValue,
        tokenId,
        reqReg.keySize);
    (void)memcpy_s(dto->key, HRT_UB_MEM_KEY_MAX_LEN, key, HRT_UB_MEM_KEY_MAX_LEN);
    dto->segVa = reqReg.targetSegVa;
    return std::unique_ptr<Serializable>(dto.release());
}

LocalUbRmaBuffer::~LocalUbRmaBuffer()
{
    if (rdmaHandle != nullptr && reqReg.handle != 0 && !isAlias_) {
        HCCL_INFO("[LocalUbRmaBuffer::%s] rdmaHandle[%p], lmemHandle[0x%llx]", __func__, rdmaHandle, reqReg.handle);
        DECTOR_TRY_CATCH("LocalUbRmaBuffer", HrtRaUbLocalMemUnreg(rdmaHandle, reqReg.handle));
    }
}

u32 LocalUbRmaBuffer::GetTokenId() const
{
    return tokenId;
}

u32 LocalUbRmaBuffer::GetTokenValue() const
{
    return tokenValue;
}

TokenIdHandle LocalUbRmaBuffer::GetTokenIdHandle() const
{
    return tokenIdHandle;
}

static bool isInitialized = false;  // 标记是否已经初始化
static u32 token = 0;  // 存储生成的随机数
static std::mutex ubTokenMutex;
u32 GetUbToken()
{
    std::lock_guard<std::mutex> lock(ubTokenMutex);
    if (!isInitialized) {
        s32 devLogicId = HrtGetDevice();
        u32 devPhyId = HrtGetDevicePhyIdByIndex(devLogicId);
        HrtRaGetSecRandom(&token, devPhyId);
        isInitialized = true;
    }
    return token;
}

LocalUbAggregatedRmaBuffer::LocalUbAggregatedRmaBuffer(std::shared_ptr<Buffer> buf, const std::vector<RdmaHandle> &handles)
    : LocalUbRmaBufferBase(buf)
{
    if (handles.empty()) {
        THROW<NullPtrException>("LocalUbAggregatedRmaBuffer's handles is empty");
    }

    std::pair<u64, u64> alignBuf = BufAlign(buf->GetAddr(), buf->GetSize());

    for (const auto &handle : handles) {
        if (handle == nullptr) {
            THROW<NullPtrException>("LocalUbAggregatedRmaBuffer's rdmaHandle is NULL");
        }

        PortAggregationContext ctx;
        ctx.rdmaHandle = handle;
        ctx.tokenValue = GetUbToken();

        HrtRaUbLocMemRegParam lmemReg{alignBuf.first, alignBuf.second, ctx.tokenValue, 0, 0};
        ctx.param = HrtRaUbLocalMemReg(handle, lmemReg);
        ctx.memHandle = ctx.param.handle;
        ctx.segVa = ctx.param.targetSegVa;

        portCtxs_.push_back(ctx);

        HCCL_INFO("[LocalUbAggregatedRmaBuffer::%s] register handle[%p], lmemHandle[0x%llx], keySize[%u], tokenValue[%u]",
                  __func__, handle, ctx.memHandle, ctx.param.keySize, ctx.tokenValue);
    }

    HCCL_INFO("[LocalUbAggregatedRmaBuffer::%s] end, handleCount[%zu]", __func__, handles.size());
}

LocalUbAggregatedRmaBuffer::LocalUbAggregatedRmaBuffer(std::shared_ptr<Buffer> buf, const std::vector<RdmaHandle> &handles,
    const LocalUbAggregatedRmaBuffer &parent)
    : LocalUbRmaBufferBase(buf, true), portCtxs_(parent.portCtxs_)
{
    if (portCtxs_.empty()) {
        THROW<NullPtrException>("LocalUbAggregatedRmaBuffer alias portCtx is empty");
    }
    HCCL_INFO("[LocalUbRmaBuffer::%s] alias, port[0] rdmaHandle[%p]", __func__, portCtxs_[0].rdmaHandle);
}

LocalUbAggregatedRmaBuffer::~LocalUbAggregatedRmaBuffer()
{
    if (isAlias_) {
        return;
    }
    for (size_t i = 0; i < portCtxs_.size(); ++i) {
        const auto &ctx = portCtxs_[i];
        if (ctx.rdmaHandle != nullptr && ctx.memHandle != 0) {
            HCCL_INFO("[LocalUbAggregatedRmaBuffer::%s] port[%zu] rdmaHandle[%p], lmemHandle[0x%llx]",
                      __func__, i, ctx.rdmaHandle, ctx.memHandle);
            DECTOR_TRY_CATCH("LocalUbAggregatedRmaBuffer", HrtRaUbLocalMemUnreg(ctx.rdmaHandle, ctx.memHandle));
        }
    }
}

string LocalUbAggregatedRmaBuffer::Describe() const
{
    return StringFormat("LocalUbAggregatedRmaBuffer[handleCount=%zu, buf=%s]",
                        portCtxs_.size(), buf->Describe().c_str());
}

std::unique_ptr<Serializable> LocalUbAggregatedRmaBuffer::GetExchangeDto()
{
    auto dto = make_unique<ExchangeAggregatedUbBufferDto>(
        buf->GetAddr(),
        buf->GetSize(),
        buf->GetMemType(),
		buf->GetMemInfo().c_str());

    dto->portDtos.reserve(portCtxs_.size());

    for (const auto &ctx : portCtxs_) {
        ExchangeAggregatedUbBufferDto::PortDto portDto;
        portDto.tokenValue = ctx.tokenValue;
        portDto.tokenId = ctx.tokenId;
        portDto.keySize = ctx.param.keySize;
        portDto.segVa = ctx.segVa;
        memcpy_s(portDto.key, HRT_UB_MEM_KEY_MAX_LEN, ctx.param.key, HRT_UB_MEM_KEY_MAX_LEN);
        dto->portDtos.push_back(portDto);
    }

    return std::unique_ptr<Serializable>(dto.release());
}

u64 LocalUbAggregatedRmaBuffer::GetMemHandleByPortIdx(uint8_t idx)
{
    if (idx >= portCtxs_.size()) {
        HCCL_ERROR("[LocalUbAggregatedRmaBuffer::%s] invalid port idx[%u], total ports[%zu]",
                   __func__, idx, portCtxs_.size());
        return 0;
    }
    return portCtxs_[idx].memHandle;
}

std::vector<u64> LocalUbAggregatedRmaBuffer::GetAllTargetSeg() const
{
    std::vector<u64> allTargetSeg;
    allTargetSeg.reserve(portCtxs_.size());
    for (const auto &ctx : portCtxs_) {
        allTargetSeg.push_back(ctx.param.targetSegVa);
    }
    return allTargetSeg;
}

} // namespace Hccl
