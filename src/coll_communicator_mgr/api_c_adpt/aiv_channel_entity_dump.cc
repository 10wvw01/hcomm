/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "aiv_channel_entity_dump.h"

#include <limits>
#include <new>
#include <vector>

#include "acl/acl_rt.h"
#include "config_log.h"
#include "hcomm_res_entity_defs.h"

namespace hccl {
namespace {

constexpr uint32_t MAX_ENTITY_ARRAY_NUM = 64U * 1024U;

template <typename T>
HcclResult CopyDeviceArray(const T *deviceAddr, uint32_t count, const char *name, uint32_t channelIndex,
    std::vector<T> &hostArray)
{
    hostArray.clear();
    if (count == 0) {
        return HCCL_SUCCESS;
    }
    CHK_PRT_RET(deviceAddr == nullptr,
        HCCL_ERROR("[AivChannelDump] channel[%u] %s device address is nullptr, count[%u]",
            channelIndex, name, count), HCCL_E_PTR);
    CHK_PRT_RET(count > MAX_ENTITY_ARRAY_NUM ||
        static_cast<size_t>(count) > std::numeric_limits<size_t>::max() / sizeof(T),
        HCCL_ERROR("[AivChannelDump] channel[%u] %s invalid count[%u], elementSize[%zu]",
            channelIndex, name, count, sizeof(T)), HCCL_E_PARA);

    try {
        hostArray.resize(count);
    } catch (const std::bad_alloc &) {
        HCCL_ERROR("[AivChannelDump] channel[%u] allocate %s host array failed, count[%u], elementSize[%zu]",
            channelIndex, name, count, sizeof(T));
        return HCCL_E_MEMORY;
    }
    const size_t size = static_cast<size_t>(count) * sizeof(T);
    aclError aclRet = aclrtMemcpy(hostArray.data(), size, deviceAddr, size, ACL_MEMCPY_DEVICE_TO_HOST);
    CHK_PRT_RET(aclRet != ACL_SUCCESS,
        HCCL_ERROR("[AivChannelDump] channel[%u] copy %s D2H failed, deviceAddr[%p], size[%zu], ret[%d]",
            channelIndex, name, static_cast<const void *>(deviceAddr), size, aclRet), HCCL_E_INTERNAL);
    return HCCL_SUCCESS;
}

HcclResult CopyQueueIndex(uint64_t deviceAddr, const char *name, uint32_t channelIndex, uint32_t queueIndex,
    uint64_t &value)
{
    value = 0;
    CHK_PRT_RET(deviceAddr == 0,
        HCCL_ERROR("[AivChannelDump] channel[%u] %s[%u] device address is zero",
            channelIndex, name, queueIndex), HCCL_E_PTR);
    const void *devicePtr = reinterpret_cast<const void *>(static_cast<uintptr_t>(deviceAddr));
    aclError aclRet = aclrtMemcpy(&value, sizeof(value), devicePtr, sizeof(value), ACL_MEMCPY_DEVICE_TO_HOST);
    CHK_PRT_RET(aclRet != ACL_SUCCESS,
        HCCL_ERROR("[AivChannelDump] channel[%u] copy %s[%u] D2H failed, deviceAddr[%p], ret[%d]",
            channelIndex, name, queueIndex, devicePtr, aclRet), HCCL_E_INTERNAL);
    return HCCL_SUCCESS;
}

void DumpNotify(const char *name, uint32_t channelIndex, uint32_t index, const RegedNotifyEntity &notify)
{
    if (notify.type == REGED_NOTIFY_IPC_RT) {
        HCCL_INFO("[AivChannelDump] channel[%u] %s[%u] type[IPC_RT] addr[0x%llx] size[%u] notifyId[%d]",
            channelIndex, name, index, static_cast<unsigned long long>(notify.notifyInfo.ipcRt.addr),
            notify.notifyInfo.ipcRt.size,
            notify.notifyInfo.ipcRt.notifyId);
    } else if (notify.type == REGED_NOTIFY_IPC_MEM) {
        HCCL_INFO("[AivChannelDump] channel[%u] %s[%u] type[IPC_MEM] addr[0x%llx] size[%u]",
            channelIndex, name, index, static_cast<unsigned long long>(notify.notifyInfo.ipcMem.addr),
            notify.notifyInfo.ipcMem.size);
    } else if (notify.type == REGED_NOTIFY_RMA_RT) {
        const auto &info = notify.notifyInfo.rmaRt;
        HCCL_INFO("[AivChannelDump] channel[%u] %s[%u] type[RMA_RT] addr[0x%llx] size[%u] "
            "notifyId[%d] protectionType[%d] key0[%u] key1[%u]",
            channelIndex, name, index, static_cast<unsigned long long>(info.addr), info.size, info.notifyId,
            info.protectionInfo.type,
            info.protectionInfo.memInfo.ub.tokenId, info.protectionInfo.memInfo.ub.tokenValue);
    } else if (notify.type == REGED_NOTIFY_RMA_MEM) {
        const auto &info = notify.notifyInfo.rmaMem;
        HCCL_INFO("[AivChannelDump] channel[%u] %s[%u] type[RMA_MEM] addr[0x%llx] size[%u] "
            "protectionType[%d] key0[%u] key1[%u]",
            channelIndex, name, index, static_cast<unsigned long long>(info.addr), info.size,
            info.protectionInfo.type,
            info.protectionInfo.memInfo.ub.tokenId, info.protectionInfo.memInfo.ub.tokenValue);
    } else {
        HCCL_INFO("[AivChannelDump] channel[%u] %s[%u] type[%d]",
            channelIndex, name, index, notify.type);
    }
}

void DumpBuffer(const char *name, uint32_t channelIndex, uint32_t index, const RegedBufferEntity &buffer)
{
    if (buffer.type == REGED_BUFFER_IPC) {
        HCCL_INFO("[AivChannelDump] channel[%u] %s[%u] type[IPC] addr[0x%llx] size[%llu]",
            channelIndex, name, index, static_cast<unsigned long long>(buffer.bufferInfo.ipc.addr),
            static_cast<unsigned long long>(buffer.bufferInfo.ipc.size));
    } else if (buffer.type == REGED_BUFFER_RMA) {
        const auto &info = buffer.bufferInfo.rma;
        HCCL_INFO("[AivChannelDump] channel[%u] %s[%u] type[RMA] addr[0x%llx] size[%llu] "
            "protectionType[%d] key0[%u] key1[%u]",
            channelIndex, name, index, static_cast<unsigned long long>(info.addr),
            static_cast<unsigned long long>(info.size), info.protectionInfo.type,
            info.protectionInfo.memInfo.ub.tokenId, info.protectionInfo.memInfo.ub.tokenValue);
    } else {
        HCCL_INFO("[AivChannelDump] channel[%u] %s[%u] type[%d]",
            channelIndex, name, index, buffer.type);
    }
}

HcclResult DumpSq(uint32_t channelIndex, uint32_t index, const SqContext &sq)
{
    if (sq.type == SQ_CONTEXT_TYPE_UB_JFS) {
        const auto &ub = sq.contextInfo.ubJfs;
        uint64_t pi = 0;
        uint64_t ci = 0;
        CHK_RET(CopyQueueIndex(ub.headAddr, "sqPi", channelIndex, index, pi));
        CHK_RET(CopyQueueIndex(ub.tailAddr, "sqCi", channelIndex, index, ci));
        HCCL_INFO("[AivChannelDump] channel[%u] sq[%u] type[UB_JFS] jfsId[%u] tpId[%u] "
            "sqVa[0x%llx] dbVa[0x%llx] wqeSize[%u] depth[%u] piAddr[0x%llx] pi[%llu] "
            "ciAddr[0x%llx] ci[%llu]",
            channelIndex, index, ub.jfsID, ub.tpID, static_cast<unsigned long long>(ub.sqVa),
            static_cast<unsigned long long>(ub.dbVa), ub.wqeSize, ub.sqDepth,
            static_cast<unsigned long long>(ub.headAddr), static_cast<unsigned long long>(pi),
            static_cast<unsigned long long>(ub.tailAddr), static_cast<unsigned long long>(ci));
    } else if (sq.type == SQ_CONTEXT_TYPE_ROCE) {
        const auto &roce = sq.contextInfo.roceSq;
        HCCL_INFO("[AivChannelDump] channel[%u] sq[%u] type[ROCE] qpn[%u] sqVa[0x%llx] "
            "headAddr[0x%llx] tailAddr[0x%llx] dbHwVa[0x%llx] dbSwVa[0x%llx] "
            "wqeSize[%u] depth[%u] sl[%u] mtuShift[%u]",
            channelIndex, index, roce.qpn, static_cast<unsigned long long>(roce.sqVa),
            static_cast<unsigned long long>(roce.headAddr), static_cast<unsigned long long>(roce.tailAddr),
            static_cast<unsigned long long>(roce.dbHwVa), static_cast<unsigned long long>(roce.dbSwVa),
            roce.wqeSize, roce.depth, roce.sl, roce.mtuShift);
    } else {
        HCCL_INFO("[AivChannelDump] channel[%u] sq[%u] type[%d]", channelIndex, index, sq.type);
    }
    return HCCL_SUCCESS;
}

HcclResult DumpCq(uint32_t channelIndex, uint32_t index, const CqContext &cq)
{
    if (cq.type == CQ_CONTEXT_TYPE_UB_JFC) {
        const auto &ub = cq.contextInfo.ubJfc;
        uint64_t pi = 0;
        uint64_t ci = 0;
        CHK_RET(CopyQueueIndex(ub.headAddr, "cqPi", channelIndex, index, pi));
        CHK_RET(CopyQueueIndex(ub.tailAddr, "cqCi", channelIndex, index, ci));
        HCCL_INFO("[AivChannelDump] channel[%u] cq[%u] type[UB_JFC] jfcId[%u] scqVa[0x%llx] "
            "dbVa[0x%llx] cqeSize[%u] depth[%u] piAddr[0x%llx] pi[%llu] "
            "ciAddr[0x%llx] ci[%llu]",
            channelIndex, index, ub.jfcID, static_cast<unsigned long long>(ub.scqVa),
            static_cast<unsigned long long>(ub.dbVa), ub.cqeSize, ub.cqDepth,
            static_cast<unsigned long long>(ub.headAddr), static_cast<unsigned long long>(pi),
            static_cast<unsigned long long>(ub.tailAddr), static_cast<unsigned long long>(ci));
    } else if (cq.type == CQ_CONTEXT_TYPE_ROCE) {
        const auto &roce = cq.contextInfo.roceCq;
        HCCL_INFO("[AivChannelDump] channel[%u] cq[%u] type[ROCE] cqn[%u] cqVa[0x%llx] "
            "headAddr[0x%llx] tailAddr[0x%llx] dbHwVa[0x%llx] dbSwVa[0x%llx] "
            "cqeSize[%u] depth[%u]",
            channelIndex, index, roce.cqn, static_cast<unsigned long long>(roce.cqVa),
            static_cast<unsigned long long>(roce.headAddr), static_cast<unsigned long long>(roce.tailAddr),
            static_cast<unsigned long long>(roce.dbHwVa), static_cast<unsigned long long>(roce.dbSwVa),
            roce.cqeSize, roce.cqDepth);
    } else {
        HCCL_INFO("[AivChannelDump] channel[%u] cq[%u] type[%d]", channelIndex, index, cq.type);
    }
    return HCCL_SUCCESS;
}

} // namespace

HcclResult DumpAivChannelEntityFromDevice(ChannelHandle channel, uint32_t channelIndex)
{
    CHK_PRT_RET(channel == 0,
        HCCL_ERROR("[AivChannelDump] channel[%u] device ChannelEntity is zero", channelIndex), HCCL_E_PTR);

    const void *deviceEntity = reinterpret_cast<const void *>(static_cast<uintptr_t>(channel));
    ChannelEntity entity{};
    aclError aclRet = aclrtMemcpy(&entity, sizeof(entity), deviceEntity, sizeof(entity), ACL_MEMCPY_DEVICE_TO_HOST);
    CHK_PRT_RET(aclRet != ACL_SUCCESS,
        HCCL_ERROR("[AivChannelDump] channel[%u] copy ChannelEntity D2H failed, deviceAddr[%p], "
            "size[%zu], ret[%d]", channelIndex, deviceEntity, sizeof(entity), aclRet), HCCL_E_INTERNAL);

    HCCL_INFO("[AivChannelDump] channel[%u] entityDevAddr[%p] abiVersion[%u] abiMagic[0x%x] "
        "abiSize[%u] engine[%d] protocol[%d] localNotifyNum[%u] remoteNotifyNum[%u] "
        "localBufferNum[%u] remoteBufferNum[%u] sqNum[%u] cqNum[%u]",
        channelIndex, deviceEntity, entity.abiHeader.version, entity.abiHeader.magicWord, entity.abiHeader.size,
        entity.engine, entity.protocol, entity.localNotifyNum, entity.remoteNotifyNum, entity.localBufferNum,
        entity.remoteBufferNum, entity.sqNum, entity.cqNum);
    HCCL_INFO("[AivChannelDump] channel[%u] localNotifyAddr[%p] remoteNotifyAddr[%p] "
        "localBufferAddr[%p] remoteBufferAddr[%p] sqContextAddr[%p] cqContextAddr[%p]",
        channelIndex, static_cast<void *>(entity.localNotifyAddr), static_cast<void *>(entity.remoteNotifyAddr),
        static_cast<void *>(entity.localBufferAddr), static_cast<void *>(entity.remoteBufferAddr),
        static_cast<void *>(entity.sqContextAddr), static_cast<void *>(entity.cqContextAddr));

    std::vector<RegedNotifyEntity> localNotifies;
    std::vector<RegedNotifyEntity> remoteNotifies;
    std::vector<RegedBufferEntity> localBuffers;
    std::vector<RegedBufferEntity> remoteBuffers;
    std::vector<SqContext> sqContexts;
    std::vector<CqContext> cqContexts;
    CHK_RET(CopyDeviceArray(entity.localNotifyAddr, entity.localNotifyNum, "localNotify",
        channelIndex, localNotifies));
    CHK_RET(CopyDeviceArray(entity.remoteNotifyAddr, entity.remoteNotifyNum, "remoteNotify",
        channelIndex, remoteNotifies));
    CHK_RET(CopyDeviceArray(entity.localBufferAddr, entity.localBufferNum, "localBuffer",
        channelIndex, localBuffers));
    CHK_RET(CopyDeviceArray(entity.remoteBufferAddr, entity.remoteBufferNum, "remoteBuffer",
        channelIndex, remoteBuffers));
    CHK_RET(CopyDeviceArray(entity.sqContextAddr, entity.sqNum, "sqContext", channelIndex, sqContexts));
    CHK_RET(CopyDeviceArray(entity.cqContextAddr, entity.cqNum, "cqContext", channelIndex, cqContexts));

    for (uint32_t i = 0; i < localNotifies.size(); ++i) {
        DumpNotify("localNotify", channelIndex, i, localNotifies[i]);
    }
    for (uint32_t i = 0; i < remoteNotifies.size(); ++i) {
        DumpNotify("remoteNotify", channelIndex, i, remoteNotifies[i]);
    }
    for (uint32_t i = 0; i < localBuffers.size(); ++i) {
        DumpBuffer("localBuffer", channelIndex, i, localBuffers[i]);
    }
    for (uint32_t i = 0; i < remoteBuffers.size(); ++i) {
        DumpBuffer("remoteBuffer", channelIndex, i, remoteBuffers[i]);
    }
    for (uint32_t i = 0; i < sqContexts.size(); ++i) {
        CHK_RET(DumpSq(channelIndex, i, sqContexts[i]));
    }
    for (uint32_t i = 0; i < cqContexts.size(); ++i) {
        CHK_RET(DumpCq(channelIndex, i, cqContexts[i]));
    }
    return HCCL_SUCCESS;
}

} // namespace hccl
