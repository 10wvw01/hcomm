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

static_assert(CCU_RES_TYPE_COUNT == static_cast<size_t>(Hccl::ResType::__COUNT__),
    "CCU_RES_TYPE_COUNT must match Hccl::ResType::__COUNT__");

CcuResult CcuResDesc::SetResNum(Hccl::ResType resType, uint32_t num)
{
    if (!IsValidResType(resType)) {
        return CcuResult::CCU_E_PARA;
    }

    resNum[ResTypeIndex(resType)] = num;
    return CcuResult::CCU_SUCCESS;
}

CcuResult CcuResDesc::QueryResNum(Hccl::ResType resType, uint32_t &num) const
{
    if (!IsValidResType(resType)) {
        return CcuResult::CCU_E_PARA;
    }

    num = resNum[ResTypeIndex(resType)];
    return CcuResult::CCU_SUCCESS;
}

bool CcuResDesc::IsValidResType(Hccl::ResType resType)
{
    return resType < Hccl::ResType::__COUNT__;
}

size_t CcuResDesc::ResTypeIndex(Hccl::ResType resType)
{
    return static_cast<size_t>(static_cast<Hccl::ResType::Value>(resType));
}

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

CcuResult CcuResDescMgr::Deinit()
{
    std::unique_lock<std::shared_timed_mutex> lock(descMapMutex_);
    descMap_.clear();
    nextHandle_ = 0;
    return CcuResult::CCU_SUCCESS;
}

} // namespace hcomm
