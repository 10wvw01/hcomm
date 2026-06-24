/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "remote_rma_buffer.h"
#include "not_support_exception.h"
#include "null_ptr_exception.h"
#include "invalid_params_exception.h"
#include "exchange_ub_buffer_dto.h"
#include "exchange_ipc_buffer_dto.h"
#include "exchange_rdma_buffer_dto.h"
namespace Hccl {
RemoteIpcRmaBuffer::RemoteIpcRmaBuffer() : RemoteRmaBuffer(RmaType::IPC), isOpened(false)
{
}

RemoteIpcRmaBuffer::RemoteIpcRmaBuffer(const Serializable &rmtDto) : RemoteRmaBuffer(RmaType::IPC), isOpened(false)
{
    const auto &dto = dynamic_cast<const ExchangeIpcBufferDto &>(rmtDto);
    remotePid       = dto.pid;
    ipcAddr         = dto.addr;
    ipcOffset       = dto.offset;
    size            = dto.size;
    memInfo          = dto.memInfo;
    (void)memcpy_s(ipcName, RTS_IPC_MEM_NAME_LEN, dto.name, RTS_IPC_MEM_NAME_LEN);
    HCCL_INFO("[RemoteIpcRmaBuffer][RemoteIpcRmaBuffer]ipcAddr[%llu] ipcOffset[%llu] ipcName[%s] memInfo[%s]",
              ipcAddr, ipcOffset, ipcName, memInfo.c_str());
    myPid = HrtDeviceGetBareTgid();
    if (myPid == remotePid) {
        HCCL_INFO("RemoteIpcRmaBuffer: myPid is equal to remotePid, do not need to open memory");
        HrtMemPrefetchToDevice(reinterpret_cast<void*>(ipcAddr + ipcOffset) , size);
        addr = ipcAddr + ipcOffset;
    } else {
        HCCL_INFO("RemoteIpcRmaBuffer: open memory.");
        ipcPtr   = HrtIpcOpenMemory(ipcName);
        addr     = reinterpret_cast<uintptr_t>(ipcPtr) + ipcOffset;
        isOpened = true;
    }
}

RemoteIpcRmaBuffer::RemoteIpcRmaBuffer(const Serializable &rmtDto, const string tag) : RemoteRmaBuffer(RmaType::IPC), isOpened(true)
{
    const auto &dto = dynamic_cast<const ExchangeIpcBufferDto &>(rmtDto);
    HCCL_INFO("[RemoteIpcRmaBuffer][RemoteIpcRmaBuffer] dtoName[%s]", dto.name);
    ipcAddr         = dto.addr;
    ipcOffset       = dto.offset;
    size            = dto.size;
    memInfo          = dto.memInfo;
    (void)memcpy_s(ipcName, RTS_IPC_MEM_NAME_LEN, dto.name, RTS_IPC_MEM_NAME_LEN);
    HCCL_INFO("[RemoteIpcRmaBuffer][RemoteIpcRmaBuffer] tag[%s] ipcAddr[%llu] ipcOffset[%llu] ipcName[%s] memInfo[%s]", tag.c_str(),
              ipcAddr, ipcOffset, ipcName, memInfo.c_str());
    ipcPtr   = HrtIpcOpenMemory(ipcName);
    addr     = reinterpret_cast<uintptr_t>(ipcPtr) + ipcOffset;
    isOpened = true;
}

void RemoteIpcRmaBuffer::Close() const
{
    if (isOpened) {
        HrtIpcCloseMemory(ipcName);
    }
}

RemoteIpcRmaBuffer::~RemoteIpcRmaBuffer()
{
    DECTOR_TRY_CATCH("RemoteIpcRmaBuffer", Close());
}

string RemoteIpcRmaBuffer::Describe() const
{
    return StringFormat("RemoteIpcRmaBuffer[addr=0x%llx, size=0x%llx, myPid=%u, "
                        "remotePid=%u, ipcAddr=0x%llx, ipcOffset=0x%llx, ipcPtr=%p, ipcName=%s, "
                        "isOpened=%d]",
                        addr, size, myPid, remotePid, ipcAddr, ipcOffset, ipcPtr, ipcName,
                        isOpened);
}

RemoteRdmaRmaBuffer::RemoteRdmaRmaBuffer(RdmaHandle rdmaHandle)
    : RemoteRmaBuffer(RmaType::RDMA), rdmaHandle(rdmaHandle), keyValidLen(RDMA_MEM_KEY_LEN_ROCE)
{
    if (rdmaHandle == nullptr) { // 使用rdmaHandle调用 HCCP 新接口 import/unimport 接口，获取和销毁key
        THROW<NullPtrException>("RemoteRdmaRmaBuffer's rdmaHandle is nullptr");
    }
    // 待修改: 利用 rdmaHandle 从 HCCP 新接口获取keyValidLen, 暂定固定值 ROCE
}

RemoteRdmaRmaBuffer::RemoteRdmaRmaBuffer(RdmaHandle rdmaHandle, const Serializable &rmtDto)
    : RemoteRmaBuffer(RmaType::RDMA), rdmaHandle(rdmaHandle)
{
    auto dto = dynamic_cast<const ExchangeRdmaBufferDto &>(rmtDto);
    addr = dto.addr;
    size = dto.size;
    rkey = dto.rkey;
    memInfo = dto.memInfo;
    HCCL_INFO("[RemoteRdmaRmaBuffer]addr = 0x%llx; size = 0x%llx; memInfo = %s", addr, size, memInfo.c_str());
}

RemoteRdmaRmaBuffer::~RemoteRdmaRmaBuffer()
{
    // 待修改:  使用rdmaHandle调用 HCCP 新接口 unimport 接口，销毁key
}

string RemoteRdmaRmaBuffer::Describe() const
{
    return StringFormat("RemoteRdmaRmaBuffer[addr=0x%llx, size=0x%llx]", addr, size);
}

RemoteUbRmaBuffer::RemoteUbRmaBuffer(RdmaHandle rdmaHandle) : RemoteUbRmaBufferBase(), rdmaHandle(rdmaHandle)
{
    if (rdmaHandle == nullptr) {
        THROW<NullPtrException>("RemoteUbRmaBuffer's rdmaHandle is nullptr");
    }
}

RemoteUbRmaBuffer::~RemoteUbRmaBuffer()
{
    if (memHandle != 0) {
        DECTOR_TRY_CATCH("RemoteUbRmaBuffer", HrtRaUbRemoteMemUnimport(rdmaHandle, memHandle));
    }
}

RemoteUbRmaBufferBase::RemoteUbRmaBufferBase(uintptr_t addr, u64 size, u32 tokenId, u32 tokenValue, HcclMemType memType, const std::string &memInfo)
 : RemoteRmaBuffer(RmaType::UB), tokenId(tokenId), tokenValue(tokenValue)
{
    this->addr = addr;
    this->size = size;
    this->memType = memType;
    this->memInfo = memInfo;
    HCCL_INFO("[RemoteRdmaRmaBuffer]addr = 0x%llx; size = 0x%llx; memInfo = %s", addr, size, memInfo.c_str());
}

RemoteUbRmaBufferBase::~RemoteUbRmaBufferBase()
{
    // 暂时为空
}

RemoteUbRmaBuffer::RemoteUbRmaBuffer(RdmaHandle rdmaHandle1, const Serializable &rmtDto) :
      RemoteUbRmaBufferBase(), rdmaHandle(rdmaHandle1)
{ // 从 DTO 取得数据，然后生成 memHandle
    auto dto = dynamic_cast<const ExchangeUbBufferDto &>(rmtDto);
    memcpy_s(key, HRT_UB_MEM_KEY_MAX_LEN, dto.key, HRT_UB_MEM_KEY_MAX_LEN);
    addr       = dto.addr;
    size       = dto.size;
    memType    = dto.memType;
    memInfo     = dto.memInfo;
    tokenId    = dto.tokenId;
    tokenValue = dto.tokenValue;
    keySize    = dto.keySize;
    notifyId   = dto.notifyId;
    
    if (keySize != 0) {
        auto res        = HrtRaUbRemoteMemImport(rdmaHandle1, key, keySize, tokenValue);
        memHandle       = res.handle;
        segVa = res.targetSegVa;
    } else {
        HCCL_INFO("[RemoteUbRmaBuffer] key is 0, do not need to import memory");
        memHandle = 0;
    }
    HCCL_INFO("Construct RemoteUbRmaBuffer:%s", Describe().c_str());
}

string RemoteUbRmaBuffer::Describe() const
{
    return StringFormat("RemoteUbRmaBuffer[rdmaHandle=%p, addr=0x%llx, size=0x%llx, memHandle=%p segVa=%llu, notifyId=%u]",
                        rdmaHandle, addr, size, memHandle, segVa, notifyId);
}

string RemoteUbRmaBufferBase::Describe() const
{
    return StringFormat("RemoteUbRmaBufferBase[addr=0x%llx, size=0x%llx, tokenId=%u, tokenValue=%u, segVa=%llu, notifyId=%u]",
                        addr, size, tokenId, tokenValue, segVa, notifyId);
}

RemoteUbAggregatedRmaBuffer::RemoteUbAggregatedRmaBuffer(const std::vector<RdmaHandle> &handles)
{
    if (handles.empty()) {
        THROW<NullPtrException>("RemoteUbAggregatedRmaBuffer's handles is empty");
    }

    for (const auto &handle : handles) {
        if (handle == nullptr) {
            THROW<NullPtrException>("RemoteUbAggregatedRmaBuffer's rdmaHandle is NULL");
        }

        PortAggregationContext ctx;
        ctx.rdmaHandle = handle;
        portCtxs_.push_back(ctx);
    }

    HCCL_INFO("[RemoteUbAggregatedRmaBuffer::%s] end, handleCount[%zu]", __func__, handles.size());
}

RemoteUbAggregatedRmaBuffer::RemoteUbAggregatedRmaBuffer(const std::vector<RdmaHandle> &handles, const Serializable &rmtDto)
{
    if (handles.empty()) {
        THROW<NullPtrException>("RemoteUbAggregatedRmaBuffer's handles is empty");
    }

    const auto &dto = dynamic_cast<const ExchangeAggregatedUbBufferDto &>(rmtDto);
    addr = dto.addr;
    size = dto.size;
    memType = dto.memType;
    memInfo = dto.memTag;

    if (dto.portDtos.size() != handles.size()) {
        THROW<InvalidParamsException>("RemoteUbAggregatedRmaBuffer: handles size[%zu] != portDtos size[%zu]",
                                      handles.size(), dto.portDtos.size());
    }

    for (size_t i = 0; i < handles.size(); ++i) {
        const auto &handle = handles[i];
        if (handle == nullptr) {
            THROW<NullPtrException>("RemoteUbAggregatedRmaBuffer's rdmaHandle is NULL");
        }

        auto &portDto = dto.portDtos[i];
        PortAggregationContext ctx;
        ctx.rdmaHandle = handle;

        if (portDto.keySize != 0) {
            u8 keyBuf[HRT_UB_MEM_KEY_MAX_LEN] = {0};
            memcpy_s(keyBuf, HRT_UB_MEM_KEY_MAX_LEN, portDto.key, HRT_UB_MEM_KEY_MAX_LEN);
            auto res = HrtRaUbRemoteMemImport(handle, keyBuf, portDto.keySize, portDto.tokenValue);
            ctx.memHandle = res.handle;
            ctx.segVa = res.targetSegVa;
        } else {
            HCCL_INFO("[RemoteUbAggregatedRmaBuffer] port[%zu] key is 0, do not need to import memory", i);
            ctx.memHandle = 0;
            ctx.segVa = 0;
        }

        portCtxs_.push_back(ctx);

        HCCL_INFO("[RemoteUbAggregatedRmaBuffer::%s] import handle[%p], memHandle[%p], keySize[%u], tokenValue[%u]",
                  __func__, handle, ctx.memHandle, portDto.keySize, portDto.tokenValue);
    }

    HCCL_INFO("Construct RemoteUbAggregatedRmaBuffer:%s", Describe().c_str());
}

RemoteUbAggregatedRmaBuffer::~RemoteUbAggregatedRmaBuffer()
{
    for (size_t i = 0; i < portCtxs_.size(); ++i) {
        const auto &ctx = portCtxs_[i];
        if (ctx.rdmaHandle != nullptr && ctx.memHandle != 0) {
            HCCL_INFO("[RemoteUbAggregatedRmaBuffer::%s] port[%zu] rdmaHandle[%p], memHandle[%p]",
                      __func__, i, ctx.rdmaHandle, ctx.memHandle);
            DECTOR_TRY_CATCH("RemoteUbAggregatedRmaBuffer", HrtRaUbRemoteMemUnimport(ctx.rdmaHandle, ctx.memHandle));
        }
    }
}

string RemoteUbAggregatedRmaBuffer::Describe() const
{
    return StringFormat("RemoteUbAggregatedRmaBuffer[handleCount=%zu, addr=0x%llx, size=0x%llx]",
                        portCtxs_.size(), addr, size);
}
u64 RemoteUbAggregatedRmaBuffer::GetMemHandleByPortIdx(uint8_t idx)
{
    if (idx >= portCtxs_.size()) {
        HCCL_ERROR("[RemoteUbAggregatedRmaBuffer::%s] invalid port idx[%u], total ports[%zu]",
                   __func__, idx, portCtxs_.size());
        return 0;
    }
    return portCtxs_[idx].memHandle;
}

std::vector<u64> RemoteUbAggregatedRmaBuffer::GetAllTargetSeg() const
{
    std::vector<u64> allTargetSeg;
    allTargetSeg.reserve(portCtxs_.size());
    for (const auto &ctx : portCtxs_) {
        allTargetSeg.push_back(ctx.segVa);
    }
    return allTargetSeg;
}

} // namespace Hccl
