/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "ccu_var_event_res_mgr.h"

#include <mutex>

#include "ccu_log.h"
#include "hccl_common.h"
#include "ccu_common.h"

#include "ccu_dev_mgr_imp.h"
#include "../ccu_device/ccu_res_specs.h"

#include "rt_external.h"

namespace hcomm {

CcuVarEventResMgr &CcuVarEventResMgr::GetInstance(const int32_t deviceLogicId)
{
    static CcuVarEventResMgr resMgrs[MAX_MODULE_DEVICE_NUM + 1];

    int32_t devLogicId = deviceLogicId;
    if (devLogicId < 0 || static_cast<uint32_t>(devLogicId) >= MAX_MODULE_DEVICE_NUM) {
        HCCL_WARNING("[CcuVarEventResMgr][%s] use the backup device, devLogicId[%d] should be "
            "less than %u.", __func__, devLogicId, MAX_MODULE_DEVICE_NUM);
        devLogicId = MAX_MODULE_DEVICE_NUM;
    }

    resMgrs[devLogicId].devLogicId_ = devLogicId;
    return resMgrs[devLogicId];
}

CcuResult CcuVarEventResMgr::AllocFromPool(std::vector<ResInfo> &pool, uint32_t num,
    std::vector<ResInfo> &out)
{
    for (auto it = pool.begin(); it != pool.end(); ++it) {
        if (it->num < num) {
            continue;
        }

        out.clear();
        out.emplace_back(it->startId, num);

        if (it->num == num) {
            pool.erase(it);
        } else {
            it->startId += num;
            it->num     -= num;
        }
        return CCU_SUCCESS;
    }

    return CCU_E_UNAVAIL;
}

void CcuVarEventResMgr::ReturnToPool(std::vector<ResInfo> &pool, const std::vector<ResInfo> &res)
{
    for (const auto &info : res) {
        if (info.num == 0) {
            continue;
        }
        pool.emplace_back(info.startId, info.num);
    }
}

static std::vector<ResInfo> *SelectPool(CcuResRepository &resRepo, CcuVarEventType type, uint8_t dieId)
{
    switch (type) {
        case CcuVarEventType::VARIABLE:
            return &resRepo.continuousXn[dieId];
        case CcuVarEventType::EVENT:
            return &resRepo.cke[dieId];
        default:
            return nullptr;
    }
}

CcuResult CcuVarEventResMgr::Acquire(CcuInsHandle insHandle, CcuResRepository &resRepo,
    CcuVarEventType type, uint8_t dieId, uint32_t num, uint64_t &handle)
{
    if (dieId >= CCU_MAX_IODIE_NUM) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, dieId[%u] should be less than %u.",
            __func__, dieId, CCU_MAX_IODIE_NUM);
        return CCU_E_PARA;
    }
    if (num == 0) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, num should not be 0.", __func__);
        return CCU_E_PARA;
    }

    std::vector<ResInfo> *pool = SelectPool(resRepo, type, dieId);
    if (pool == nullptr) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, unsupported type[%d].",
            __func__, static_cast<int32_t>(type));
        return CCU_E_PARA;
    }

    std::vector<ResInfo> resInfos{};
    CcuResult ret = AllocFromPool(*pool, num, resInfos);
    if (ret != CCU_SUCCESS) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, no consecutive block of num[%u] in insHandle[0x%llx] "
            "resource pool, dieId[%u] type[%d].", __func__, num, insHandle, dieId,
            static_cast<int32_t>(type));
        return ret;
    }

    CcuVarEventRes res{};
    res.insHandle  = insHandle;
    res.devLogicId = devLogicId_;
    res.dieId      = dieId;
    res.type       = type;
    res.resInfos   = std::move(resInfos);
    res.resRepo    = &resRepo;

    std::unique_lock<std::shared_timed_mutex> lock(mapMutex_);
    handleSeed_ += 1;
    handle = handleSeed_;
    resMap_.emplace(handle, std::move(res));

    HCCL_RUN_INFO("[CcuVarEventResMgr][%s] success, devLogicId[%d] insHandle[0x%llx] dieId[%u] "
        "type[%d] num[%u] handle[0x%llx].", __func__, devLogicId_, insHandle, dieId,
        static_cast<int32_t>(type), num, handle);
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::ComputeVariableAddr(const CcuVarEventRes &res, uint32_t index,
    uint64_t &va) const
{
    if (res.resInfos.size() != 1) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, variable resource is fragmented into %zu blocks, "
            "cannot be represented by a single VA.", __func__, res.resInfos.size());
        return CCU_E_NOT_SUPPORT;
    }

    const ResInfo &info = res.resInfos[0];
    if (index >= info.num) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, index[%u] out of range, block num[%u].",
            __func__, index, info.num);
        return CCU_E_PARA;
    }

    uint64_t xnBaseAddr = 0;
    CCU_CHK_RET(CcuDevMgrImp::GetXnBaseAddr(static_cast<uint32_t>(res.devLogicId), res.dieId, xnBaseAddr));

    va = xnBaseAddr + static_cast<uint64_t>(CCU_RESOURCE_XN_PER_SIZE) * (info.startId + index);
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::ComputeEventAddr(const CcuVarEventRes &res, uint32_t index, uint64_t &va)
{
    if (res.resInfos.size() != 1) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, event resource is fragmented into %zu blocks.",
            __func__, res.resInfos.size());
        return CCU_E_NOT_SUPPORT;
    }

    const ResInfo &info = res.resInfos[0];
    if (index >= info.num) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, index[%u] out of range, block num[%u].",
            __func__, index, info.num);
        return CCU_E_PARA;
    }

    uint64_t ckeBaseAddr = 0;
    CCU_CHK_RET(CcuDevMgrImp::GetCkeBaseAddr(static_cast<uint32_t>(res.devLogicId), res.dieId, ckeBaseAddr));

    va = ckeBaseAddr + static_cast<uint64_t>(CCU_RESOURCE_CKE_PER_SIZE) * (info.startId + index);
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::GetAddr(CcuVarEventType type, uint64_t handle, uint32_t index,
    uint64_t &va) const
{
    std::shared_lock<std::shared_timed_mutex> lock(mapMutex_);
    auto it = resMap_.find(handle);
    if (it == resMap_.end()) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] handle[0x%llx] is not existed.", __func__, handle);
        return CCU_E_NOT_FOUND;
    }

    const auto &res = it->second;
    if (res.type != type) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, handle[0x%llx] type mismatch, expect[%d] "
            "actual[%d].", __func__, handle, static_cast<int32_t>(type),
            static_cast<int32_t>(res.type));
        return CCU_E_PARA;
    }

    switch (type) {
        case CcuVarEventType::VARIABLE:
            return ComputeVariableAddr(res, index, va);
        case CcuVarEventType::EVENT:
            return ComputeEventAddr(res, index, va);
        default:
            HCCL_ERROR("[CcuVarEventResMgr][%s] failed, unsupported type[%d].",
                __func__, static_cast<int32_t>(type));
            return CCU_E_PARA;
    }
}

CcuResult CcuVarEventResMgr::GetVariableXnId(uint64_t handle, uint32_t index, uint8_t &dieId,
    uint32_t &xnId) const
{
    std::shared_lock<std::shared_timed_mutex> lock(mapMutex_);
    auto it = resMap_.find(handle);
    if (it == resMap_.end()) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] handle[0x%llx] is not existed.", __func__, handle);
        return CCU_E_NOT_FOUND;
    }

    const auto &res = it->second;
    if (res.type != CcuVarEventType::VARIABLE) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, handle[0x%llx] is not a variable(xn) resource.",
            __func__, handle);
        return CCU_E_PARA;
    }
    if (res.resInfos.size() != 1) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, variable resource is fragmented into %zu blocks.",
            __func__, res.resInfos.size());
        return CCU_E_NOT_SUPPORT;
    }

    const ResInfo &info = res.resInfos[0];
    if (index >= info.num) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, index[%u] out of range, block num[%u].",
            __func__, index, info.num);
        return CCU_E_PARA;
    }

    dieId = res.dieId;
    xnId  = info.startId + index;
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::GetEventCkeId(uint64_t handle, uint32_t index, uint8_t &dieId,
    uint32_t &ckeId) const
{
    std::shared_lock<std::shared_timed_mutex> lock(mapMutex_);
    auto it = resMap_.find(handle);
    if (it == resMap_.end()) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] handle[0x%llx] is not existed.", __func__, handle);
        return CCU_E_NOT_FOUND;
    }

    const auto &res = it->second;
    if (res.type != CcuVarEventType::EVENT) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, handle[0x%llx] is not an event(cke) resource.",
            __func__, handle);
        return CCU_E_PARA;
    }
    if (res.resInfos.size() != 1) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, event resource is fragmented into %zu blocks.",
            __func__, res.resInfos.size());
        return CCU_E_NOT_SUPPORT;
    }

    const ResInfo &info = res.resInfos[0];
    if (index >= info.num) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, index[%u] out of range, block num[%u].",
            __func__, index, info.num);
        return CCU_E_PARA;
    }

    dieId = res.dieId;
    ckeId = info.startId + index;
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::SaveAddrs(CcuVarEventType type, uint64_t handle,
    const std::vector<uint64_t> &vaList)
{
    std::unique_lock<std::shared_timed_mutex> lock(mapMutex_);
    auto it = resMap_.find(handle);
    if (it == resMap_.end()) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] handle[0x%llx] is not existed.", __func__, handle);
        return CCU_E_NOT_FOUND;
    }

    auto &res = it->second;
    if (res.type != type) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, handle[0x%llx] type mismatch, expect[%d] "
            "actual[%d].", __func__, handle, static_cast<int32_t>(type),
            static_cast<int32_t>(res.type));
        return CCU_E_PARA;
    }
    if (res.resInfos.size() != 1) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, resource is fragmented into %zu blocks.",
            __func__, res.resInfos.size());
        return CCU_E_NOT_SUPPORT;
    }
    if (vaList.size() != res.resInfos[0].num) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, va count[%zu] mismatch resource num[%u].",
            __func__, vaList.size(), res.resInfos[0].num);
        return CCU_E_PARA;
    }

    res.vaList = vaList;
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::GetSavedAddr(CcuVarEventType type, uint64_t handle, uint32_t index,
    uint64_t &va) const
{
    std::shared_lock<std::shared_timed_mutex> lock(mapMutex_);
    auto it = resMap_.find(handle);
    if (it == resMap_.end()) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] handle[0x%llx] is not existed.", __func__, handle);
        return CCU_E_NOT_FOUND;
    }

    const auto &res = it->second;
    if (res.type != type) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, handle[0x%llx] type mismatch, expect[%d] "
            "actual[%d].", __func__, handle, static_cast<int32_t>(type),
            static_cast<int32_t>(res.type));
        return CCU_E_PARA;
    }
    if (index >= res.vaList.size()) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, index[%u] out of range, registered num[%zu].",
            __func__, index, res.vaList.size());
        return CCU_E_PARA;
    }

    va = res.vaList[index];
    return CCU_SUCCESS;
}

void CcuVarEventResMgr::UnmapSavedAddrs(const CcuVarEventRes &res)
{
    // 仅 unmap Alloc 阶段已成功映射并保存 VA 的资源；错误回滚路径中 vaList 为空，天然跳过
    if (res.vaList.empty() || res.resInfos.empty()) {
        return;
    }

    const rtDevResType_t resType = (res.type == CcuVarEventType::VARIABLE)
        ? RT_RES_TYPE_CCU_XN : RT_RES_TYPE_CCU_CKE;
    const uint32_t startId = res.resInfos[0].startId;
    for (uint32_t index = 0; index < res.vaList.size(); index++) {
        rtDevResInfo resInfo{};
        resInfo.dieId    = res.dieId;
        resInfo.procType = RT_PROCESS_CP1;
        resInfo.resType  = resType;
        resInfo.resId    = startId + index;
        resInfo.flag     = 0;

        rtError_t ret = rtReleaseDevResAddress(&resInfo);
        if (ret != RT_ERROR_NONE) {
            HCCL_ERROR("[CcuVarEventResMgr][%s] rtReleaseDevResAddress failed[%d], dieId[%u] "
                "resType[%d] resId[%u].", __func__, ret, res.dieId,
                static_cast<int32_t>(resType), startId + index);
        }
    }
}

CcuResult CcuVarEventResMgr::ReleaseByHandle(uint64_t handle)
{
    CcuVarEventRes res{};
    {
        std::unique_lock<std::shared_timed_mutex> lock(mapMutex_);
        auto it = resMap_.find(handle);
        if (it == resMap_.end()) {
            HCCL_ERROR("[CcuVarEventResMgr][%s] handle[0x%llx] is not existed.", __func__, handle);
            return CCU_E_NOT_FOUND;
        }
        res = std::move(it->second);
        resMap_.erase(it);
    }

    // 归还资源池前，先解除该 handle 已映射的进程可访问 VA
    UnmapSavedAddrs(res);

    if (res.resRepo == nullptr) {
        return CCU_SUCCESS;
    }
    std::vector<ResInfo> *pool = SelectPool(*res.resRepo, res.type, res.dieId);
    if (pool == nullptr) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed to return, handle[0x%llx] type[%d].",
            __func__, handle, static_cast<int32_t>(res.type));
        return CCU_E_INTERNAL;
    }
    ReturnToPool(*pool, res.resInfos);
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::ReleaseByInstance(CcuInsHandle insHandle)
{
    std::vector<CcuVarEventRes> toRelease{};
    {
        std::unique_lock<std::shared_timed_mutex> lock(mapMutex_);
        for (auto it = resMap_.begin(); it != resMap_.end();) {
            if (it->second.insHandle == insHandle) {
                toRelease.push_back(std::move(it->second));
                it = resMap_.erase(it);
            } else {
                ++it;
            }
        }
    }

    for (auto &res : toRelease) {
        // ccu_instance 析构释放资源前，先解除 Alloc 阶段映射的进程可访问 VA
        UnmapSavedAddrs(res);

        if (res.resRepo == nullptr) {
            continue;
        }
        std::vector<ResInfo> *pool = SelectPool(*res.resRepo, res.type, res.dieId);
        if (pool == nullptr) {
            HCCL_ERROR("[CcuVarEventResMgr][%s] failed to return, insHandle[0x%llx] type[%d].",
                __func__, insHandle, static_cast<int32_t>(res.type));
            continue;
        }
        ReturnToPool(*pool, res.resInfos);
    }
    return CCU_SUCCESS;
}

// 从空闲块列表 pool 中扣除区间 [start, start+num)必要时把命中的空闲块拆分成左右两段。
static void RemoveRangeFromPool(std::vector<ResInfo> &pool, uint32_t start, uint32_t num)
{
    if (num == 0) {
        return;
    }
    const uint32_t end = start + num;
    std::vector<ResInfo> result{};
    result.reserve(pool.size() + 1);
    for (const auto &block : pool) {
        const uint32_t blockStart = block.startId;
        const uint32_t blockEnd = block.startId + block.num;
        // 无交集，原样保留
        if (end <= blockStart || start >= blockEnd) {
            result.push_back(block);
            continue;
        }
        // 有交集，保留待扣除区间左右两侧剩余的空闲段
        if (blockStart < start) {
            result.emplace_back(blockStart, start - blockStart);
        }
        if (end < blockEnd) {
            result.emplace_back(end, blockEnd - end);
        }
    }
    pool.swap(result);
}

CcuResult CcuVarEventResMgr::ExcludeAllocatedFromRepo(CcuInsHandle insHandle) const
{
    std::shared_lock<std::shared_timed_mutex> lock(mapMutex_);
    for (const auto &kv : resMap_) {
        const CcuVarEventRes &res = kv.second;
        if (res.insHandle != insHandle || res.resRepo == nullptr) {
            continue;
        }
        std::vector<ResInfo> *pool = SelectPool(*res.resRepo, res.type, res.dieId);
        if (pool == nullptr) {
            HCCL_ERROR("[CcuVarEventResMgr][%s] failed, insHandle[0x%llx] type[%d].",
                __func__, insHandle, static_cast<int32_t>(res.type));
            continue;
        }
        for (const auto &info : res.resInfos) {
            RemoveRangeFromPool(*pool, info.startId, info.num);
            HCCL_INFO("[CcuVarEventResMgr][%s] exclude acquired res, insHandle[0x%llx] type[%d] "
                "dieId[%u] startId[%u] num[%u].", __func__, insHandle,
                static_cast<int32_t>(res.type), res.dieId, info.startId, info.num);
        }
    }
    return CCU_SUCCESS;
}

} // namespace hcomm
