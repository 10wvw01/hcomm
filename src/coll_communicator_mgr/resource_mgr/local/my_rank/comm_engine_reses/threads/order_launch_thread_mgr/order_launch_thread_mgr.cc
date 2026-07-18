/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "order_launch_thread_mgr.h"
#include "exception_util.h"
#include "acl/acl_rt.h"
#include "orion_adapter_rts.h"
#include "hccl_common_v2.h"
// #include "hcomm_res.h"

extern "C" HcommResult HcommThreadAllocWithStream(CommEngine engine, void *stream, uint32_t notifyNum, ThreadHandle *thread);

namespace Hccl {

constexpr u32 ORDER_THREAD_NOTIFY_NUM = 0;

/* ============================ OrderLaunchContextRes ============================ */

void OrderLaunchContextRes::DestroyResources()
{
    if (opbaseThread != 0) {
        HcommResult ret = HcommThreadFree(&opbaseThread, 1);
        if (ret != HCCL_SUCCESS) {
            HCCL_WARNING("[OrderLaunchContextRes] HcommThreadFree opbaseThread[0x%llx] failed, ret[%d]",
                opbaseThread, ret);
        }
        opbaseThread = 0;
    }
    if (aclgraphThread != 0) {
        HcommResult ret = HcommThreadFree(&aclgraphThread, 1);
        if (ret != HCCL_SUCCESS) {
            HCCL_WARNING("[OrderLaunchContextRes] HcommThreadFree aclgraphThread[0x%llx] failed, ret[%d]",
                aclgraphThread, ret);
        }
        aclgraphThread = 0;
    }
    resValid = false;
    HCCL_INFO("[OrderLaunchContextRes] resources destroyed, context[0x%llx]", context);
}

/* ============================ OrderLaunchThreadMgr ============================ */

OrderLaunchThreadMgr::OrderLaunchThreadMgr() : initialized_(true) {}

OrderLaunchThreadMgr::~OrderLaunchThreadMgr()
{
    std::unique_lock<std::mutex> lock(mutex_);
    initialized_ = false;
    Destroy();
}

void OrderLaunchThreadMgr::Destroy()
{
    for (auto &entry : contextResMap_) {
        entry.second.DestroyResources();
    }
    contextResMap_.clear();
    contextGroupsMap_.clear();
    groupCtxMap_.clear();

    for (auto &entry : hcomStreamMap_) {
        if (entry.second != 0) {
            HcommResult ret = HcommThreadFree(&entry.second, 1);
            if (ret != HCCL_SUCCESS) {
                HCCL_WARNING("[OrderLaunchThreadMgr] HcommThreadFree hcomThread[0x%llx] failed, ret[%d]",
                    entry.second, ret);
            }
            entry.second = 0;
        }
    }
    hcomStreamMap_.clear();
    groupGraphMap_.clear();

    for (auto &entry : deviceOrderThreadMap_) {
        if (entry.second != 0) {
            HcommResult ret = HcommThreadFree(&entry.second, 1);
            if (ret != HCCL_SUCCESS) {
                HCCL_WARNING("[OrderLaunchThreadMgr] HcommThreadFree deviceOrderThread[0x%llx] failed, ret[%d], idx[%u]",
                    entry.second, ret, entry.first);
            }
            entry.second = 0;
        }
    }
    deviceOrderThreadMap_.clear();
    nextDeviceOrderIdx_ = 0;
}

HcclResult OrderLaunchThreadMgr::RegisterOrderLaunch(const std::string &group, u32 blockNum)
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (groupCtxMap_.find(group) != groupCtxMap_.end()) {
        HCCL_WARNING("%s skip, group[%s] has already been registered", __func__, group.c_str());
        return HCCL_SUCCESS;
    }
    groupCtxMap_.insert({group, INVALID_U64});
    blockNum_ = blockNum;
    HCCL_INFO("%s success, group[%s], blockNum[%u]", __func__, group.c_str(), blockNum_);
    return HCCL_SUCCESS;
}

HcclResult OrderLaunchThreadMgr::UnRegisterOrderLaunch(const std::string &group)
{
    CHK_PRT_RET(!initialized_, HCCL_WARNING("OrderLaunchThreadMgr has been destroyed"), HCCL_SUCCESS);
    std::unique_lock<std::mutex> lock(mutex_);
    auto it = groupCtxMap_.find(group);
    if (it == groupCtxMap_.end()) {
        HCCL_WARNING("%s skip, group[%s] has not been registered", __func__, group.c_str());
        return HCCL_SUCCESS;
    }

    u64 context = it->second;
    HCCL_INFO("[OrderLaunchThreadMgr][%s] group[%s] context[0x%llx]", __func__, group.c_str(), context);

    auto ctxIt = contextGroupsMap_.find(context);
    if (ctxIt != contextGroupsMap_.end()) {
        ctxIt->second.erase(group);
        if (ctxIt->second.empty()) {
            contextGroupsMap_.erase(ctxIt);
            auto resIt = contextResMap_.find(context);
            if (resIt != contextResMap_.end()) {
                resIt->second.DestroyResources();
                contextResMap_.erase(resIt);
            }
            HCCL_INFO("%s contextGroupsMap_ erase context[0x%llx]", __func__, context);
        }
    }

    groupCtxMap_.erase(it);
    HCCL_INFO("%s success, group[%s]", __func__, group.c_str());
    return HCCL_SUCCESS;
}

HcclResult OrderLaunchThreadMgr::GetCurrentContext(u64 &currentContext)
{
    aclrtContext rtCtx = nullptr;
    aclError ret = aclrtGetCurrentContext(&rtCtx);
    CHK_PRT_RET(ret != ACL_SUCCESS,
        HCCL_ERROR("[%s]aclrtGetCurrentContext failed, ret[%d]", __func__, ret), HCCL_E_RUNTIME);
    currentContext = reinterpret_cast<u64>(rtCtx);
    CHK_PRT_RET(currentContext == INVALID_U64,
        HCCL_ERROR("[%s]GetCurrentContext failed, context is INVALID_U64", __func__), HCCL_E_RUNTIME);
    return HCCL_SUCCESS;
}

HcclResult OrderLaunchThreadMgr::EnsureContextRes(u64 context)
{
    if (contextResMap_.find(context) == contextResMap_.end()) {
        contextResMap_.emplace(context, OrderLaunchContextRes());
        HCCL_INFO("[OrderLaunchThreadMgr][%s] created new OrderLaunchContextRes for context[0x%llx]", __func__, context);
    }
    auto &ctxRes = contextResMap_[context];
    if (!ctxRes.contextInitialized) {
        ctxRes.MarkContextInitialized(context);
    }
    return HCCL_SUCCESS;
}

HcclResult OrderLaunchThreadMgr::SetAttachedStream(const std::string &group, u32 graphId, void *stream)
{
    CHK_PRT_RET(stream == nullptr,
        HCCL_ERROR("[%s] stream is nullptr, graphId[%u]", __func__, graphId), HCCL_E_PTR);

    std::unique_lock<std::mutex> lock(mutex_);

    auto streamIt = hcomStreamMap_.find(graphId);
    if (streamIt != hcomStreamMap_.end() && streamIt->second != 0) {
        HcommResult ret = HcommThreadFree(&streamIt->second, 1);
        if (ret != HCCL_SUCCESS) {
            HCCL_WARNING("[%s] HcommThreadFree old hcomThread[0x%llx] failed, ret[%d], graphId[%u]",
                __func__, streamIt->second, ret, graphId);
        }
        streamIt->second = 0;
    }

    ThreadHandle thread = 0;
    HcommResult ret = HcommThreadAllocWithStream(COMM_ENGINE_CPU_TS, stream, ORDER_THREAD_NOTIFY_NUM, &thread);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[%s] HcommThreadAllocWithStream failed, ret[%d], graphId[%u]", __func__, ret, graphId),
        static_cast<HcclResult>(ret));

    hcomStreamMap_[graphId] = thread;
    groupGraphMap_[group] = graphId;
    HCCL_INFO("%s success, group[%s], graphId[%u], stream[%p], thread[0x%llx]",
        __func__, group.c_str(), graphId, stream, thread);
    return HCCL_SUCCESS;
}

HcclResult OrderLaunchThreadMgr::EnsureOrderThread(OrderThreadMode mode, uint32_t notifyNumPerThread,
    ThreadHandle &thread)
{
    std::unique_lock<std::mutex> lock(mutex_);
    thread = 0;

    u64 currentContext = INVALID_U64;
    CHK_RET(GetCurrentContext(currentContext));
    CHK_RET(EnsureContextRes(currentContext));

    auto &ctxRes = contextResMap_[currentContext];

    if (blockNum_ > 0U) {
        auto ctxGroupsIt = contextGroupsMap_.find(currentContext);
        u32 groupCount = (ctxGroupsIt != contextGroupsMap_.end()) ? static_cast<u32>(ctxGroupsIt->second.size()) : 0U;
        if (groupCount <= blockNum_) {
            HCCL_INFO("[OrderLaunchThreadMgr][%s] order launch disabled, groupCount[%u] <= blockNum[%u], context[0x%llx]",
                __func__, groupCount, blockNum_, currentContext);
            thread = 0;
            return HCCL_SUCCESS;
        }
    }

    ThreadHandle &targetThread =
        (mode == OrderThreadMode::ACLGRAPH) ? ctxRes.aclgraphThread : ctxRes.opbaseThread;

    if (targetThread == 0) {
        HCCL_INFO("[OrderLaunchThreadMgr][%s] creating new order thread, context[0x%llx], mode[%u], notifyNumPerThread[%u]",
            __func__, currentContext, static_cast<u8>(mode), notifyNumPerThread);

        HcommResult ret = HcommThreadAlloc(COMM_ENGINE_CPU_TS, 1, &notifyNumPerThread, &targetThread);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s] HcommThreadAlloc failed, ret[%d], mode[%u]", __func__, ret, static_cast<u8>(mode)),
            static_cast<HcclResult>(ret));

        ctxRes.resValid = true;
        HCCL_INFO("[OrderLaunchThreadMgr] Created new order thread[0x%llx], context[0x%llx], mode[%u]",
            targetThread, currentContext, static_cast<u8>(mode));
    } else {
        HCCL_INFO("[OrderLaunchThreadMgr][%s] order thread already exists, context[0x%llx], thread[0x%llx]",
            __func__, currentContext, targetThread);
    }

    thread = targetThread;
    return HCCL_SUCCESS;
}

HcclResult OrderLaunchThreadMgr::EnsureDeviceOrderThread(uint32_t notifyNumPerThread, ThreadHandle &thread)
{
    std::unique_lock<std::mutex> lock(mutex_);
    thread = 0;

    u8 idx = nextDeviceOrderIdx_;
    ThreadHandle &targetThread = deviceOrderThreadMap_[idx];

    if (targetThread != 0) {
        thread = targetThread;
        HCCL_INFO("[OrderLaunchThreadMgr][%s] reuse device order thread[0x%llx], idx[%u]",
            __func__, thread, idx);
    } else {
        HCCL_INFO("[OrderLaunchThreadMgr][%s] creating new device order thread, idx[%u], notifyNumPerThread[%u]",
            __func__, idx, notifyNumPerThread);

        HcommResult ret = HcommThreadAlloc(COMM_ENGINE_CPU_TS, 1, &notifyNumPerThread, &targetThread);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s] HcommThreadAlloc failed, ret[%d], idx[%u]", __func__, ret, idx),
            static_cast<HcclResult>(ret));

        thread = targetThread;
        HCCL_INFO("[OrderLaunchThreadMgr] Created new device order thread[0x%llx], idx[%u]",
            targetThread, idx);
    }

    nextDeviceOrderIdx_ = (nextDeviceOrderIdx_ + 1) % MAX_DEVICE_ORDER_THREAD_NUM;
    return HCCL_SUCCESS;
}

ThreadHandle OrderLaunchThreadMgr::GetHcomThreadByGroup(const std::string &group)
{
    std::unique_lock<std::mutex> lock(mutex_);

    auto graphIt = groupGraphMap_.find(group);
    if (graphIt == groupGraphMap_.end()) {
        HCCL_ERROR("[%s] graphId not found for group[%s], please call HcomSetAttachedStream first",
            __func__, group.c_str());
        return 0;
    }
    u32 graphId = graphIt->second;

    auto streamIt = hcomStreamMap_.find(graphId);
    if (streamIt == hcomStreamMap_.end() || streamIt->second == 0) {
        HCCL_ERROR("[%s] hcomThread not found for group[%s], graphId[%u], please call HcomSetAttachedStream first",
            __func__, group.c_str(), graphId);
        return 0;
    }
    HCCL_INFO("[%s] success, group[%s], graphId[%u], thread[0x%llx]",
        __func__, group.c_str(), graphId, streamIt->second);
    return streamIt->second;
}

HcclResult OrderLaunchThreadMgr::OrderLaunchThreadAcquire(HcclDedicatedThreadType useType,
    const std::string &group, uint8_t notifyNumPerThread, ThreadHandle &thread)
{
    thread = 0;

    HCCL_INFO("[%s] begin, useType[%d], group[%s], notifyNumPerThread[%u]",
        __func__, static_cast<s32>(useType), group.c_str(), notifyNumPerThread);

    switch (useType) {
        case HCCL_DED_THREAD_TYPE_AICPU_ORDER_LAUNCH_OPBASE: {
            HcclResult ret = EnsureOrderThread(OrderThreadMode::OPBASE, notifyNumPerThread, thread);
            CHK_PRT_RET(ret != HCCL_SUCCESS,
                HCCL_ERROR("[%s] EnsureOrderThread OPBASE failed, ret[%d]", __func__, ret), ret);
            break;
        }
        case HCCL_DED_THREAD_TYPE_AICPU_ORDER_LAUNCH_ACLGRAPH: {
            HcclResult ret = EnsureOrderThread(OrderThreadMode::ACLGRAPH, notifyNumPerThread, thread);
            CHK_PRT_RET(ret != HCCL_SUCCESS,
                HCCL_ERROR("[%s] EnsureOrderThread ACLGRAPH failed, ret[%d]", __func__, ret), ret);
            break;
        }
        case HCCL_DED_THREAD_TYPE_AICPU_ORDER_LAUNCH_GE: {
            ThreadHandle th = GetHcomThreadByGroup(group);
            CHK_PRT_RET(th == 0,
                HCCL_ERROR("[%s] GetHcomThreadByGroup failed, group[%s], please call HcomSetAttachedStream first",
                    __func__, group.c_str()),
                HCCL_E_NOT_FOUND);
            thread = th;
            break;
        }
        case HCCL_DED_THREAD_TYPE_AICPU_ORDER_LAUNCH_DEVICE: {
            HcclResult ret = EnsureDeviceOrderThread(notifyNumPerThread, thread);
            CHK_PRT_RET(ret != HCCL_SUCCESS,
                HCCL_ERROR("[%s] EnsureDeviceOrderThread failed, ret[%d]", __func__, ret), ret);
            break;
        }
        default:
            HCCL_ERROR("[%s] invalid useType[%d] for order launch", __func__, static_cast<s32>(useType));
            return HCCL_E_PARA;
    }

    HCCL_INFO("[%s] success, useType[%d], thread[0x%llx]", __func__, static_cast<s32>(useType), thread);
    return HCCL_SUCCESS;
}

} // namespace Hccl
