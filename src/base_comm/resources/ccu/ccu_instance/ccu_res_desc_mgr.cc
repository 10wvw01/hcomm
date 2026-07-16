/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "ccu_res_desc_mgr.h"
#include <mutex>

#include "ccu_dev_mgr_imp.h"
#include "ccu_log.h"
#include "exception_handler.h"
#include "../ccu_device/ccu_res_batch_allocator.h"

namespace hcomm {

CcuResult CcuResDescMgr::Create(uint32_t dieId, HcommCcuResDescHandle &handle)
{
    std::unique_lock<std::shared_timed_mutex> lock(descMapMutex_);

    std::unique_ptr<CcuResDesc> desc{nullptr};
    EXCEPTION_CATCH(
        desc = std::make_unique<CcuResDesc>(),
        return CcuResult::CCU_E_PTR);

    desc->dieId = dieId;
    nextHandle_ += 1;
    descMap_.emplace(nextHandle_, std::move(desc));
    handle = nextHandle_;
    return CcuResult::CCU_SUCCESS;
}

const CcuResDesc *CcuResDescMgr::Get(HcommCcuResDescHandle handle) const
{
    std::shared_lock<std::shared_timed_mutex> lock(descMapMutex_);
    auto it = descMap_.find(handle);
    if (it == descMap_.end()) {
        HCCL_ERROR("[CcuResDescMgr][%s] handle[%llx] is not existed.", __func__, handle);
        return nullptr;
    }

    return it->second.get();
}

CcuResult CcuResDescMgr::Destroy(HcommCcuResDescHandle handle)
{
    std::unique_lock<std::shared_timed_mutex> lock(descMapMutex_);
    auto it = descMap_.find(handle);
    if (it == descMap_.end()) {
        HCCL_ERROR("[CcuResDescMgr][%s] handle[%llx] is not existed.", __func__, handle);
        return CcuResult::CCU_E_NOT_FOUND;
    }

    descMap_.erase(it);
    return CcuResult::CCU_SUCCESS;
}

CcuResult CcuResDescMgr::SetResNum(HcommCcuResDescHandle handle, Hccl::ResType resType, uint32_t resNum)
{
    std::unique_lock<std::shared_timed_mutex> lock(descMapMutex_);
    auto it = descMap_.find(handle);
    if (it == descMap_.end()) {
        HCCL_ERROR("[CcuResDescMgr][%s] handle[%llx] is not existed.", __func__, handle);
        return CcuResult::CCU_E_NOT_FOUND;
    }

    return it->second->SetResNum(resType, resNum);
}

CcuResult CcuResDescMgr::QueryResNum(HcommCcuResDescHandle handle, Hccl::ResType resType, uint32_t &resNum) const
{
    std::shared_lock<std::shared_timed_mutex> lock(descMapMutex_);
    auto it = descMap_.find(handle);
    if (it == descMap_.end()) {
        HCCL_ERROR("[CcuResDescMgr][%s] handle[%llx] is not existed.", __func__, handle);
        return CcuResult::CCU_E_NOT_FOUND;
    }

    return it->second->QueryResNum(resType, resNum);
}

CcuResult CcuResDescMgr::QueryDieId(HcommCcuResDescHandle handle, uint32_t &dieId) const
{
    std::shared_lock<std::shared_timed_mutex> lock(descMapMutex_);
    auto it = descMap_.find(handle);
    if (it == descMap_.end()) {
        HCCL_ERROR("[CcuResDescMgr][%s] handle[%llx] is not existed.", __func__, handle);
        return CcuResult::CCU_E_NOT_FOUND;
    }

    dieId = it->second->dieId;
    return CcuResult::CCU_SUCCESS;
}

CcuResult CcuResDescMgr::QueryRemainRes(HcommCcuResDescHandle handle,
    CcuResBatchAllocator &allocator) const
{
    std::shared_lock<std::shared_timed_mutex> lock(descMapMutex_);
    auto it = descMap_.find(handle);
    if (it == descMap_.end()) {
        HCCL_ERROR("[CcuResDescMgr][%s] handle[%llx] is not existed.", __func__, handle);
        return CcuResult::CCU_E_NOT_FOUND;
    }

    // shared_lock 保证 desc 在调用期间不会被 Destroy 释放
    uint8_t dieId = static_cast<uint8_t>(it->second->dieId);
    return allocator.QueryRemainRes(dieId, *it->second);
}

CcuResult CcuResDescMgr::Deinit()
{
    std::unique_lock<std::shared_timed_mutex> lock(descMapMutex_);
    descMap_.clear();
    nextHandle_ = 0;
    return CcuResult::CCU_SUCCESS;
}

} // namespace hcomm
