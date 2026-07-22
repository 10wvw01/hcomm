/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "ccu_instance_mgr.h"

#include "ccu_log.h"
#include "hccl_common.h"

namespace hcomm {

CcuInstanceMgr::~CcuInstanceMgr()
{
    if (!initializedFlag_) {
        return;
    }

    (void)Deinit();
}

CcuInstanceMgr &CcuInstanceMgr::GetInstance(const int32_t deviceLogicId)
{
    static CcuInstanceMgr instanceMgrs[MAX_MODULE_DEVICE_NUM + 1];

    int32_t devLogicId = deviceLogicId;
    if (devLogicId < 0 || static_cast<uint32_t>(devLogicId) >= MAX_MODULE_DEVICE_NUM) {
        HCCL_WARNING("[CcuInstanceMgr][%s] use the backup device, devLogicId[%d] should be "
            "less than %u.", __func__, devLogicId, MAX_MODULE_DEVICE_NUM);
        devLogicId = MAX_MODULE_DEVICE_NUM; // 使用备份设备
    }

    instanceMgrs[devLogicId].devLogicId_ = devLogicId;
    return instanceMgrs[devLogicId];
}

CcuResult CcuInstanceMgr::Init()
{
    std::unique_lock<std::shared_timed_mutex> lock(insMapMutex_);
    if (initializedFlag_) {
        return CcuResult::CCU_SUCCESS;
    }

    initializedFlag_ = true;
    insMap_.clear();
    return CcuResult::CCU_SUCCESS;
}

CcuResult CcuInstanceMgr::Deinit()
{
    std::unique_lock<std::shared_timed_mutex> lock(insMapMutex_);
    insMap_.clear();
    (void)resDescMgr_.Deinit();
    initializedFlag_ = false;
    return CcuResult::CCU_SUCCESS;
}

CcuResult CcuInstanceMgr::CreateByInsType(const CcuInstanceType insType, CcuInsHandle &insHandle)
{
    std::unique_lock<std::shared_timed_mutex> lock(insMapMutex_);

    std::unique_ptr<CcuInstance> instance{nullptr};
    EXCEPTION_CATCH(
        instance = std::make_unique<CcuInstance>(),
        return CcuResult::CCU_E_INTERNAL);

    CCU_CHK_RET(instance->InitByInsType(insType));

    instanceId_ += 1;
    EXCEPTION_CATCH(
        insMap_.emplace(instanceId_, std::move(instance)),
        return CcuResult::CCU_E_INTERNAL);
    insHandle = instanceId_;
    return CcuResult::CCU_SUCCESS;
}

CcuInstance *CcuInstanceMgr::Get(CcuInsHandle insHandle) const
{
    std::shared_lock<std::shared_timed_mutex> lock(insMapMutex_);
    auto it = insMap_.find(insHandle);
    if (it == insMap_.end()) {
        HCCL_ERROR("[CcuInstanceMgr][%s] handle[%llx] is not existed.",
            __func__, insHandle);
        return nullptr;
    }

    return it->second.get();
}

CcuResult CcuInstanceMgr::Destroy(CcuInsHandle insHandle)
{
    std::unique_lock<std::shared_timed_mutex> lock(insMapMutex_);
    auto it = insMap_.find(insHandle);
    if (it == insMap_.end()) {
        HCCL_ERROR("[CcuInstanceMgr][%s] handle[%llx] is not existed.",
            __func__, insHandle);
        return CcuResult::CCU_E_NOT_FOUND;
    }

    insMap_.erase(it);
    return CcuResult::CCU_SUCCESS;
}

CcuResult CcuInstanceMgr::CreateByResDescs(
    const CcuResDesc *descs[], uint32_t descNum, CcuInsHandle &insHandle)
{
    std::unique_lock<std::shared_timed_mutex> lock(insMapMutex_);

    std::unique_ptr<CcuInstance> instance{nullptr};
    EXCEPTION_CATCH(
        instance = std::make_unique<CcuInstance>(),
        return CcuResult::CCU_E_INTERNAL);

    CCU_CHK_RET(instance->InitByResDescs(descs, descNum));

    instanceId_ += 1;
    EXCEPTION_CATCH(
        insMap_.emplace(instanceId_, std::move(instance)),
        return CcuResult::CCU_E_INTERNAL);
    insHandle = instanceId_;
    return CcuResult::CCU_SUCCESS;
}

CcuResult CcuInstanceMgr::CreateByAllRes(CcuInsHandle &insHandle)
{
    std::unique_lock<std::shared_timed_mutex> lock(insMapMutex_);

    std::unique_ptr<CcuInstance> instance{nullptr};
    EXCEPTION_CATCH(
        instance = std::make_unique<CcuInstance>(),
        return CcuResult::CCU_E_INTERNAL);

    CCU_CHK_RET(instance->InitByAllRes());

    instanceId_ += 1;
    EXCEPTION_CATCH(
        insMap_.emplace(instanceId_, std::move(instance)),
        return CcuResult::CCU_E_INTERNAL);
    insHandle = instanceId_;
    return CcuResult::CCU_SUCCESS;
}

// 累加某 die 上某资源 vector 中各 ResInfo::num，得到该 die 该资源的占用数量
static uint32_t SumResNum(const std::vector<ResInfo> &resInfos, std::string resName)
{
    uint32_t total = 0;
    for (const auto &info : resInfos) {
        HCCL_INFO("[CcuInstanceMgr][QueryInsResDesc] resType[%s], resInfo[%s].",
            resName.c_str(), info.Describe().c_str());
        total += info.num;
    }
    return total;
}

CcuResult CcuInstanceMgr::QueryInsResDesc(CcuInsHandle &ccuInsHandle, uint8_t dieId, HcommCcuResDescHandle &resDesc)
{
    std::shared_lock<std::shared_timed_mutex> lock(insMapMutex_);

    auto it = insMap_.find(ccuInsHandle);
    if (it == insMap_.end()) {
        HCCL_ERROR("[CcuInstanceMgr][%s] handle[%llx] is not existed.",
            __func__, ccuInsHandle);
        return CcuResult::CCU_E_NOT_FOUND;
    }

    auto *resPack = it->second->GetResPack();
    CCU_CHK_PTR_NULL(resPack);
    const auto &resRepo = resPack->GetCcuResRepo();

    // 把每项对应写入 resDesc（用 ResType 作为 SetResNum 的索引）
    CCU_CHK_RET(resDescMgr_.SetResNum(resDesc, ResType::LOOP,
        SumResNum(resRepo.blockLoopEngine[dieId], "blockLoopEngine") + SumResNum(resRepo.loopEngine[dieId], "loopEngine")));
    CCU_CHK_RET(resDescMgr_.SetResNum(resDesc, ResType::MS,
        SumResNum(resRepo.blockMs[dieId], "blockMs") + SumResNum(resRepo.ms[dieId], "ms")));
    CCU_CHK_RET(resDescMgr_.SetResNum(resDesc, ResType::CKE,
        SumResNum(resRepo.blockCke[dieId], "blockCke") + SumResNum(resRepo.cke[dieId], "cke")));
    CCU_CHK_RET(resDescMgr_.SetResNum(resDesc, ResType::XN,
        SumResNum(resRepo.continuousXn[dieId], "continuousXn") + SumResNum(resRepo.xn[dieId], "xn")));
    CCU_CHK_RET(resDescMgr_.SetResNum(resDesc, ResType::GSA, SumResNum(resRepo.gsa[dieId], "gsa")));
    CCU_CHK_RET(resDescMgr_.SetResNum(resDesc, ResType::MISSION, SumResNum(resRepo.mission.mission[dieId], "missionId")));
    // INS 当前无对应占用资源项，写 0
    CCU_CHK_RET(resDescMgr_.SetResNum(resDesc, ResType::INS, 0));

    return CcuResult::CCU_SUCCESS;
}

CcuResDescMgr &CcuInstanceMgr::GetResDescMgr()
{
    return resDescMgr_;
}

} // namespace hcomm
