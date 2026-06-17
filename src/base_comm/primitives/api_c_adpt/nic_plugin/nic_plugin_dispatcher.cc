/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "nic_plugin_dispatcher.h"

#include <chrono>
#include <vector>

#include "env_config/env_config.h"
#include "nic_plugin_manager.h"
#include "param_check_pub.h"

namespace hcomm {
namespace {
PluginEndpointCtx *GetPluginEndpointCtx(EndpointHandle handle, bool &handled)
{
    handled = IsPluginEndpoint(handle);
    return handled ? PLUGIN_EP_CTX(handle) : nullptr;
}

PluginChannelCtx *GetPluginChannelCtx(ChannelHandle handle, bool &handled)
{
    handled = IsPluginChannel(handle);
    return handled ? PLUGIN_CH_CTX(handle) : nullptr;
}

void DestroyCreatedPluginChannels(ChannelHandle *channels, uint32_t channelNum)
{
    if (channels == nullptr) {
        return;
    }
    for (uint32_t idx = 0; idx < channelNum; ++idx) {
        if (channels[idx] == 0) {
            continue;
        }
        bool handled = false;
        (void)PluginChannelDestroy(channels[idx], handled);
        channels[idx] = 0;
    }
}

HcommResult ConnectPluginChannels(ChannelHandle *channels, uint32_t channelNum)
{
    CHK_PTR_NULL(channels);
    CHK_PRT_RET((channelNum == 0), HCCL_ERROR("[%s]Invalid channelNum, channelNum[%u]",
        __func__, channelNum), HCCL_E_PARA);

    const auto timeout = std::chrono::seconds(Hccl::EnvConfig::GetInstance().GetSocketConfig().GetLinkTimeOut());
    const auto startTime = std::chrono::steady_clock::now();
    std::vector<int32_t> statusVec(channelNum, 1);

    while (true) {
        for (uint32_t idx = 0; idx < channelNum; ++idx) {
            bool handled = false;
            HcommResult ret = PluginChannelGetStatus(channels[idx], &statusVec[idx], handled);
            if (ret != HCCL_SUCCESS) {
                HCCL_ERROR("[%s] PluginChannelGetStatus failed, ret[%d].", __func__, ret);
                return ret;
            }
            CHK_PRT_RET(!handled, HCCL_ERROR("[%s] channel[%u] is not plugin channel.", __func__, idx),
                HCCL_E_PARA);
        }

        bool allReady = true;
        for (uint32_t idx = 0; idx < channelNum; ++idx) {
            if (statusVec[idx] != 0) {
                allReady = false;
                break;
            }
        }
        if (allReady) {
            HCCL_INFO("[%s] SUCCESS.", __func__);
            return HCCL_SUCCESS;
        }

        if ((std::chrono::steady_clock::now() - startTime) >= timeout) {
            HCCL_ERROR("[%s] plugin channel connect timeout.", __func__);
            return HCCL_E_TIMEOUT;
        }
    }
}

#define CHK_PLUGIN_ENDPOINT_OP(ctx, op) do { \
    CHK_PTR_NULL(ctx);                       \
    CHK_PTR_NULL((ctx)->ops);                \
    if ((ctx)->ops->op == nullptr) {         \
        return UnsupportedPluginOp(__func__);\
    }                                        \
} while (0)

#define CHK_PLUGIN_CHANNEL_OP(ctx, op) do {  \
    CHK_PTR_NULL(ctx);                       \
    CHK_PTR_NULL((ctx)->ops);                \
    if ((ctx)->ops->op == nullptr) {         \
        return UnsupportedPluginOp(__func__);\
    }                                        \
} while (0)
} // namespace

bool IsPluginEndpoint(EndpointHandle handle)
{
    return IS_PLUGIN_HANDLE(handle);
}

bool IsPluginChannel(ChannelHandle handle)
{
    return IS_PLUGIN_HANDLE(handle);
}

HcommResult PluginEndpointCreate(const EndpointDesc *endpoint, EndpointHandle *endpointHandle, bool &handled)
{
    handled = false;
    CHK_PTR_NULL(endpoint);
    CHK_PTR_NULL(endpointHandle);
    if (endpoint->loc.locType != ENDPOINT_LOC_TYPE_HOST || FindHostNicPlugin(endpoint->protocol) == nullptr) {
        return HCCL_SUCCESS;
    }
    handled = true;
    return CreatePluginEndpoint(endpoint, endpointHandle);
}

HcommResult PluginEndpointGet(EndpointHandle handle, void **endpoint, bool &handled)
{
    PluginEndpointCtx *ctx = GetPluginEndpointCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PTR_NULL(ctx);
    *endpoint = ctx->ctx;
    return HCCL_SUCCESS;
}

HcommResult PluginEndpointDestroy(EndpointHandle handle, bool &handled)
{
    handled = IsPluginEndpoint(handle);
    return handled ? DestroyPluginEndpoint(handle) : HCCL_SUCCESS;
}

HcommResult PluginEndpointStartListen(EndpointHandle handle, uint32_t port,
    HcommEndpointListenConfig *config, bool &handled)
{
    PluginEndpointCtx *ctx = GetPluginEndpointCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_ENDPOINT_OP(ctx, startListen);
    return ctx->ops->startListen(ctx->ctx, port, config);
}

HcommResult PluginEndpointStopListen(EndpointHandle handle, uint32_t port, bool &handled)
{
    PluginEndpointCtx *ctx = GetPluginEndpointCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_ENDPOINT_OP(ctx, stopListen);
    return ctx->ops->stopListen(ctx->ctx, port);
}

HcommResult PluginEndpointGetListenPort(EndpointHandle handle, uint32_t *port, bool &handled)
{
    PluginEndpointCtx *ctx = GetPluginEndpointCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_ENDPOINT_OP(ctx, getListenPort);
    return ctx->ops->getListenPort(ctx->ctx, port);
}

HcommResult PluginMemReg(EndpointHandle handle, const char *memTag,
    const CommMem *mem, HcommMemHandle *memHandle, bool &handled)
{
    PluginEndpointCtx *ctx = GetPluginEndpointCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_ENDPOINT_OP(ctx, registerMemory);
    return ctx->ops->registerMemory(ctx->ctx, mem, memTag, reinterpret_cast<void **>(memHandle));
}

HcommResult PluginMemUnreg(EndpointHandle handle, HcommMemHandle memHandle, bool &handled)
{
    PluginEndpointCtx *ctx = GetPluginEndpointCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_ENDPOINT_OP(ctx, unregisterMemory);
    return ctx->ops->unregisterMemory(ctx->ctx, memHandle);
}

HcommResult PluginMemExport(EndpointHandle handle, HcommMemHandle memHandle,
    void **memDesc, uint32_t *memDescLen, bool &handled)
{
    PluginEndpointCtx *ctx = GetPluginEndpointCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_ENDPOINT_OP(ctx, memoryExport);
    return ctx->ops->memoryExport(ctx->ctx, memHandle, memDesc, memDescLen);
}

HcommResult PluginMemImport(EndpointHandle handle, const void *memDesc, uint32_t descLen,
    CommMem *outMem, bool &handled)
{
    PluginEndpointCtx *ctx = GetPluginEndpointCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_ENDPOINT_OP(ctx, memoryImport);
    return ctx->ops->memoryImport(ctx->ctx, memDesc, descLen, outMem);
}

HcommResult PluginMemUnimport(EndpointHandle handle, const void *memDesc, uint32_t descLen, bool &handled)
{
    PluginEndpointCtx *ctx = GetPluginEndpointCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_ENDPOINT_OP(ctx, memoryUnimport);
    return ctx->ops->memoryUnimport(ctx->ctx, memDesc, descLen);
}

HcommResult PluginMemGrant(EndpointHandle handle, const HcommMemGrantInfo *remoteGrantInfo, bool &handled)
{
    PluginEndpointCtx *ctx = GetPluginEndpointCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_ENDPOINT_OP(ctx, grantMemory);
    return ctx->ops->grantMemory(ctx->ctx, remoteGrantInfo);
}

HcommResult PluginMemGetAllMemHandles(EndpointHandle handle, void **memHandles, uint32_t *memHandleNum,
    bool &handled)
{
    PluginEndpointCtx *ctx = GetPluginEndpointCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_ENDPOINT_OP(ctx, getAllMemoryHandles);
    return ctx->ops->getAllMemoryHandles(ctx->ctx, memHandles, memHandleNum);
}

HcommResult PluginChannelCreate(EndpointHandle endpointHandle, const HcommChannelDesc *channelDesc,
    ChannelHandle *channelHandle)
{
    return CreatePluginChannel(endpointHandle, channelDesc, channelHandle);
}

HcommResult PluginChannelCreate(EndpointHandle endpointHandle, CommEngine engine,
    const HcommChannelDesc *channelDescs, uint32_t channelNum, ChannelHandle *channels, bool &handled)
{
    handled = IsPluginEndpoint(endpointHandle);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PTR_NULL(channelDescs);
    CHK_PTR_NULL(channels);
    CHK_PRT_RET((channelNum == 0), HCCL_ERROR("[%s]Invalid channelNum, channelNum[%u]",
        __func__, channelNum), HCCL_E_PARA);
    CHK_PRT_RET(engine != COMM_ENGINE_CPU,
        HCCL_ERROR("[%s] nic plugin endpoint only supports COMM_ENGINE_CPU, engine[%d].", __func__, engine),
        HCCL_E_NOT_SUPPORT);

    for (uint32_t idx = 0; idx < channelNum; ++idx) {
        HcommResult ret = PluginChannelCreate(endpointHandle, &channelDescs[idx], &channels[idx]);
        if (ret != HCCL_SUCCESS) {
            DestroyCreatedPluginChannels(channels, idx);
            return ret;
        }
    }

    HcommResult ret = ConnectPluginChannels(channels, channelNum);
    if (ret != HCCL_SUCCESS) {
        DestroyCreatedPluginChannels(channels, channelNum);
        return ret;
    }
    return HCCL_SUCCESS;
}

HcommResult PluginChannelGet(ChannelHandle handle, void **channel, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PTR_NULL(ctx);
    *channel = ctx->ctx;
    return HCCL_SUCCESS;
}

HcommResult PluginChannelGetStatus(ChannelHandle handle, int32_t *status, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, getStatus);
    return ctx->ops->getStatus(ctx->ctx, status);
}

HcommResult PluginChannelGetNotifyNum(ChannelHandle handle, uint32_t *notifyNum, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, getNotifyNum);
    return ctx->ops->getNotifyNum(ctx->ctx, notifyNum);
}

HcommResult PluginChannelDestroy(ChannelHandle handle, bool &handled)
{
    handled = IsPluginChannel(handle);
    return handled ? DestroyPluginChannel(handle) : HCCL_SUCCESS;
}

HcommResult PluginChannelUpdateMemInfo(ChannelHandle handle, HcommMemHandle *memHandles, uint32_t memHandleNum,
    bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, updateMemInfo);
    return ctx->ops->updateMemInfo(ctx->ctx, memHandles, memHandleNum);
}

HcommResult PluginChannelGetRemoteMems(ChannelHandle handle, uint32_t *memNum, CommMem **remoteMem,
    char ***memInfos, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, getUserRemoteMem);
    return ctx->ops->getUserRemoteMem(ctx->ctx, remoteMem, memInfos, memNum);
}

HcommResult PluginChannelWrite(ChannelHandle handle, ThreadHandle thread, void *dst, const void *src, uint64_t len,
    bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, write);
    return ctx->ops->write(ctx->ctx, thread, dst, src, len);
}

HcommResult PluginChannelBatchTransfer(ChannelHandle handle, ThreadHandle thread,
    const HcommBatchTransferDesc *transferDescs, uint32_t transferDescNum, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, batchTransfer);
    return ctx->ops->batchTransfer(ctx->ctx, thread, transferDescs, transferDescNum);
}

HcommResult PluginChannelWriteReduce(ChannelHandle handle, ThreadHandle thread, void *dst, const void *src,
    uint64_t count, HcommDataType dataType, HcommReduceOp reduceOp, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, writeReduce);
    return ctx->ops->writeReduce(ctx->ctx, thread, dst, src, count, dataType, reduceOp);
}

HcommResult PluginChannelWriteWithNotify(ChannelHandle handle, ThreadHandle thread, void *dst, const void *src,
    uint64_t len, uint32_t remoteNotifyIdx, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, writeWithNotify);
    return ctx->ops->writeWithNotify(ctx->ctx, thread, dst, src, len, remoteNotifyIdx);
}

HcommResult PluginChannelWriteReduceWithNotify(ChannelHandle handle, ThreadHandle thread, void *dst, const void *src,
    uint64_t count, HcommDataType dataType, HcommReduceOp reduceOp, uint32_t remoteNotifyIdx, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, writeReduceWithNotify);
    return ctx->ops->writeReduceWithNotify(ctx->ctx, thread, dst, src, count, dataType, reduceOp, remoteNotifyIdx);
}

HcommResult PluginChannelRead(ChannelHandle handle, ThreadHandle thread, void *dst, const void *src, uint64_t len,
    bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, read);
    return ctx->ops->read(ctx->ctx, thread, dst, src, len);
}

HcommResult PluginChannelReadReduce(ChannelHandle handle, ThreadHandle thread, void *dst, const void *src,
    uint64_t count, HcommDataType dataType, HcommReduceOp reduceOp, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, readReduce);
    return ctx->ops->readReduce(ctx->ctx, thread, dst, src, count, dataType, reduceOp);
}

HcommResult PluginChannelWriteNbi(ChannelHandle handle, ThreadHandle thread, void *dst, const void *src, uint64_t len,
    bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, writeNbi);
    return ctx->ops->writeNbi(ctx->ctx, thread, dst, src, len);
}

HcommResult PluginChannelWriteNbiNt(ChannelHandle handle, void *dst, const void *src, uint64_t len, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, writeNbiNt);
    return ctx->ops->writeNbiNt(ctx->ctx, dst, src, len);
}

HcommResult PluginChannelWriteWithNotifyNbi(ChannelHandle handle, ThreadHandle thread, void *dst, const void *src,
    uint64_t len, uint32_t remoteNotifyIdx, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, writeWithNotifyNbi);
    return ctx->ops->writeWithNotifyNbi(ctx->ctx, thread, dst, src, len, remoteNotifyIdx);
}

HcommResult PluginChannelWriteWithNotifyNbiNt(ChannelHandle handle, void *dst, const void *src, uint64_t len,
    uint32_t remoteNotifyIdx, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, writeWithNotifyNbiNt);
    return ctx->ops->writeWithNotifyNbiNt(ctx->ctx, dst, src, len, remoteNotifyIdx);
}

HcommResult PluginChannelReadNbi(ChannelHandle handle, ThreadHandle thread, void *dst, const void *src, uint64_t len,
    bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, readNbi);
    return ctx->ops->readNbi(ctx->ctx, thread, dst, src, len);
}

HcommResult PluginChannelReadNbiNt(ChannelHandle handle, void *dst, const void *src, uint64_t len, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, readNbiNt);
    return ctx->ops->readNbiNt(ctx->ctx, dst, src, len);
}

HcommResult PluginChannelNotifyRecord(ChannelHandle handle, ThreadHandle thread, uint32_t remoteNotifyIdx,
    bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, notifyRecord);
    return ctx->ops->notifyRecord(ctx->ctx, thread, remoteNotifyIdx);
}

HcommResult PluginChannelNotifyRecordNt(ChannelHandle handle, uint32_t remoteNotifyIdx, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, notifyRecordNt);
    return ctx->ops->notifyRecordNt(ctx->ctx, remoteNotifyIdx);
}

HcommResult PluginChannelNotifyWait(ChannelHandle handle, ThreadHandle thread, uint32_t localNotifyIdx,
    uint32_t timeOut, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, notifyWait);
    return ctx->ops->notifyWait(ctx->ctx, thread, localNotifyIdx, timeOut);
}

HcommResult PluginChannelNotifyWaitNt(ChannelHandle handle, uint32_t localNotifyIdx, uint32_t timeOut,
    bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, notifyWaitNt);
    return ctx->ops->notifyWaitNt(ctx->ctx, localNotifyIdx, timeOut);
}

HcommResult PluginChannelFence(ChannelHandle handle, ThreadHandle thread, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, fence);
    return ctx->ops->fence(ctx->ctx, thread);
}

HcommResult PluginChannelFenceNt(ChannelHandle handle, bool &handled)
{
    PluginChannelCtx *ctx = GetPluginChannelCtx(handle, handled);
    if (!handled) {
        return HCCL_SUCCESS;
    }
    CHK_PLUGIN_CHANNEL_OP(ctx, fenceNt);
    return ctx->ops->fenceNt(ctx->ctx);
}

} // namespace hcomm
