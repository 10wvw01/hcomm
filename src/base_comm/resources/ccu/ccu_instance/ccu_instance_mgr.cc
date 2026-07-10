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
#include "exception_handler.h"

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

CcuResult CcuInstanceMgr::Create(
    CcuInstanceType insType, CcuInsHandle &insHandle)
{
    std::unique_lock<std::shared_timed_mutex> lock(insMapMutex_);

    std::unique_ptr<CcuInstance> instance{nullptr};
    EXCEPTION_CATCH(
        instance = std::make_unique<CcuInstance>(insType),
        return CcuResult::CCU_E_PTR);

    CCU_CHK_RET(instance->Init());

    instanceId_ += 1;
    insMap_.emplace(instanceId_, std::move(instance));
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

    // 已被通信域绑定的实例由通信域管理生命周期，用户不能主动销毁
    if (it->second->GetBindRef() > 0) {
        HCCL_ERROR("[CcuInstanceMgr][%s] handle[%llx] is bound by communicator, cannot be destroyed.",
            __func__, insHandle);
        return CcuResult::CCU_E_PARA;
    }

    insMap_.erase(it);
    return CcuResult::CCU_SUCCESS;
}

CcuResult CcuInstanceMgr::IncBindRef(CcuInsHandle insHandle)
{
    std::unique_lock<std::shared_timed_mutex> lock(insMapMutex_);
    auto it = insMap_.find(insHandle);
    if (it == insMap_.end()) {
        HCCL_ERROR("[CcuInstanceMgr][%s] handle[%llx] is not existed.",
            __func__, insHandle);
        return CcuResult::CCU_E_NOT_FOUND;
    }

    it->second->IncBindRef();
    return CcuResult::CCU_SUCCESS;
}

CcuResult CcuInstanceMgr::ReleaseBinding(CcuInsHandle insHandle)
{
    std::unique_lock<std::shared_timed_mutex> lock(insMapMutex_);
    auto it = insMap_.find(insHandle);
    if (it == insMap_.end()) {
        HCCL_ERROR("[CcuInstanceMgr][%s] handle[%llx] is not existed.",
            __func__, insHandle);
        return CcuResult::CCU_E_NOT_FOUND;
    }

    // 最后一个绑定该实例的通信域退出时才真正销毁实例
    if (it->second->DecBindRef() == 0) {
        insMap_.erase(it);
    }
    return CcuResult::CCU_SUCCESS;
}

CcuResult CcuInstanceMgr::CreateByResDescs(
    const CcuResDesc *descs[], uint32_t descNum, CcuInsHandle &insHandle)
{
    std::unique_lock<std::shared_timed_mutex> lock(insMapMutex_);

    std::unique_ptr<CcuInstance> instance{nullptr};
    EXCEPTION_CATCH(
        instance = std::make_unique<CcuInstance>(CcuInstanceType::CCU_DEFAULT),
        return CcuResult::CCU_E_PTR);

    CCU_CHK_RET(instance->InitByResDescs(descs, descNum));

    instanceId_ += 1;
    insMap_.emplace(instanceId_, std::move(instance));
    insHandle = instanceId_;
    return CcuResult::CCU_SUCCESS;
}

CcuResult CcuInstanceMgr::CreateByDieIds(
    const uint32_t dieIds[], uint32_t dieNum, CcuInsHandle &insHandle)
{
    std::unique_lock<std::shared_timed_mutex> lock(insMapMutex_);

    std::unique_ptr<CcuInstance> instance{nullptr};
    EXCEPTION_CATCH(
        instance = std::make_unique<CcuInstance>(CcuInstanceType::CCU_DEFAULT),
        return CcuResult::CCU_E_PTR);

    CCU_CHK_RET(instance->InitByDieIds(dieIds, dieNum));

    instanceId_ += 1;
    insMap_.emplace(instanceId_, std::move(instance));
    insHandle = instanceId_;
    return CcuResult::CCU_SUCCESS;
}

CcuResDescMgr &CcuInstanceMgr::GetResDescMgr()
{
    return resDescMgr_;
}

} // namespace hcomm
