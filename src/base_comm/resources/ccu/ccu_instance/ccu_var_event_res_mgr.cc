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

CcuResult CcuVarEventResMgr::AllocPhyRes(CcuVarEventType type, uint8_t dieId, uint32_t num,
    std::vector<ResInfo> &resInfos) const
{
    ResType resType = ResType::XN;
    switch (type) {
        case CcuVarEventType::VARIABLE:
            resType = ResType::XN;
            break;
        case CcuVarEventType::EVENT:
            resType = ResType::CKE;
            break;
        default:
            HCCL_ERROR("[CcuVarEventResMgr][%s] failed, unsupported type[%d].",
                __func__, static_cast<int32_t>(type));
            return CCU_E_PARA;
    }

    CCU_CHK_RET(CcuDevMgrImp::AllocRes(devLogicId_, dieId, resType, num, true, resInfos));
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::ReleasePhyRes(const CcuVarEventRes &res) const
{
    switch (res.type) {
        case CcuVarEventType::VARIABLE:
            CCU_CHK_RET(CcuDevMgrImp::ReleaseXn(res.devLogicId, res.dieId, res.resInfos));
            break;
        case CcuVarEventType::EVENT:
            CCU_CHK_RET(CcuDevMgrImp::ReleaseCke(res.devLogicId, res.dieId, res.resInfos));
            break;
        default:
            HCCL_ERROR("[CcuVarEventResMgr][%s] failed, unsupported type[%d].",
                __func__, static_cast<int32_t>(res.type));
            return CCU_E_PARA;
    }
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::Acquire(CcuInsHandle insHandle, CcuVarEventType type, uint8_t dieId,
    uint32_t num, uint64_t &handle)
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

    std::vector<ResInfo> resInfos{};
    CCU_CHK_RET(AllocPhyRes(type, dieId, num, resInfos));

    CcuVarEventRes res{};
    res.insHandle  = insHandle;
    res.devLogicId = devLogicId_;
    res.dieId      = dieId;
    res.type       = type;
    res.resInfos   = std::move(resInfos);

    std::unique_lock<std::shared_timed_mutex> lock(mapMutex_);
    handleSeed_ += 1;
    handle = handleSeed_;
    resMap_.emplace(handle, std::move(res));

    HCCL_RUN_INFO("[CcuVarEventResMgr][%s] success, devLogicId[%d] insHandle[0x%llx] dieId[%u] "
        "type[%d] num[%u] handle[0x%llx].", __func__, devLogicId_, insHandle, dieId,
        static_cast<int32_t>(type), num, handle);
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::ComputeVariableAddr(const CcuVarEventRes &res, uint64_t &va) const
{
    if (res.resInfos.size() != 1) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, variable resource is fragmented into %zu blocks, "
            "cannot be represented by a single VA.", __func__, res.resInfos.size());
        return CCU_E_NOT_SUPPORT;
    }

    const ResInfo &info = res.resInfos[0];
    uint64_t xnBaseAddr = 0;
    CCU_CHK_RET(CcuDevMgrImp::GetXnBaseAddr(static_cast<uint32_t>(res.devLogicId), res.dieId, xnBaseAddr));

    va = xnBaseAddr + static_cast<uint64_t>(CCU_RESOURCE_XN_PER_SIZE) * info.startId;
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::ComputeEventAddr(const CcuVarEventRes &res, uint64_t &va)
{
    if (res.resInfos.size() != 1) {
        HCCL_ERROR("[CcuVarEventResMgr][%s] failed, event resource is fragmented into %zu blocks.",
            __func__, res.resInfos.size());
        return CCU_E_NOT_SUPPORT;
    }

    const ResInfo &info = res.resInfos[0];
    uint64_t ckeBaseAddr = 0;
    CCU_CHK_RET(CcuDevMgrImp::GetCkeBaseAddr(static_cast<uint32_t>(res.devLogicId), res.dieId, ckeBaseAddr));

    va = ckeBaseAddr + static_cast<uint64_t>(CCU_RESOURCE_CKE_PER_SIZE) * info.startId;
    return CCU_SUCCESS;
}

CcuResult CcuVarEventResMgr::GetAddr(CcuVarEventType type, uint64_t handle, uint64_t &va) const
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
            return ComputeVariableAddr(res, va);
        case CcuVarEventType::EVENT:
            return ComputeEventAddr(res, va);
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

    CcuResult finalRet = CCU_SUCCESS;
    for (const auto &res : toRelease) {
        auto ret = ReleasePhyRes(res);
        if (ret != CCU_SUCCESS) {
            HCCL_ERROR("[CcuVarEventResMgr][%s] failed to release, insHandle[0x%llx] type[%d].",
                __func__, insHandle, static_cast<int32_t>(res.type));
            finalRet = ret;
        }
    }
    return finalRet;
}

} // namespace hcomm
