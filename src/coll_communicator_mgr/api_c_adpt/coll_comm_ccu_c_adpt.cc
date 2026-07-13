/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hccl_ccu_res.h"

#include "hccl_comm_pub.h"

#include "env_config.h"
#include "exception_handler.h"
#include "ccu_instance_mgr.h"

namespace {

HcclResult ConvertCcuResultToHcclResult(CcuResult ret)
{
    switch (ret) {
        case CcuResult::CCU_SUCCESS:
            return HcclResult::HCCL_SUCCESS;
        case CcuResult::CCU_E_NOT_FOUND:
            return HcclResult::HCCL_E_NOT_FOUND;
        case CcuResult::CCU_E_INTERNAL:
        default:
            return HcclResult::HCCL_E_INTERNAL;
    }
}

} // namespace

/**
 * @note 职责：集合通信的通信域CCU管理的C接口的C到C++适配
 */
HcclResult HcclCommQueryCcuIns(HcclComm comm,
    CcuInsHandle *insHandles, uint32_t *insNum)
{
    EXCEPTION_HANDLE_BEGIN

    HcclUs startut = TIME_NOW();

    CHK_PTR_NULL(comm);
    auto *hcclComm = static_cast<hccl::hcclComm *>(comm);
    const auto &commId = hcclComm->GetIdentifier();
    HCCL_INFO("[%s] CommId[%s] query ccu instance.", __func__, commId.c_str());

    CHK_PTR_NULL(insHandles);
    CHK_PTR_NULL(insNum);

    // CCU不支持A5之前代际
    if (!hcclComm->IsCommunicatorV2()) {
        HCCL_WARNING("[%s] is not supported.", __func__);
        return HcclResult::HCCL_E_NOT_SUPPORT;
    }

    auto *collComm = hcclComm->GetCollComm();
    CHK_PTR_NULL(collComm);
    auto *myRank = collComm->GetMyRank();
    CHK_PTR_NULL(myRank);

    // 非CCU通信域允许查询，不认为是错误
    auto ccuInsHandle = myRank->GetCcuInstance();
    if (ccuInsHandle == 0) {
        auto opExpansionMode = myRank->GetOpExpansionMode();
        HCCL_WARNING("[%s] failed to get ccu instance, commId[%s] op expansion mode[%d].",
            __func__, commId.c_str(), opExpansionMode);
        return HcclResult::HCCL_E_UNAVAIL;
    }

    insHandles[0] = ccuInsHandle;
    *insNum = 1;
    HCCL_INFO("[%s] success, take time [%lld]us.",
        __func__, DURATION_US(TIME_NOW() - startut));
    
    EXCEPTION_HANDLE_END
    return HcclResult::HCCL_SUCCESS;
}

HcclResult HcclCommAssignCcuIns(HcclComm comm, CcuInsHandle insHandle)
{
    EXCEPTION_HANDLE_BEGIN

    HcclUs startut = TIME_NOW();

    CHK_PTR_NULL(comm);
    auto *hcclComm = static_cast<hccl::hcclComm *>(comm);
    const auto &commId = hcclComm->GetIdentifier();
    HCCL_INFO("[%s] CommId[%s] assign ccu instance[%llu].", __func__, commId.c_str(), insHandle);

    if (insHandle == 0) {
        HCCL_ERROR("[%s] failed, commId[%s] insHandle[%llu] is invalid.",
            __func__, commId.c_str(), insHandle);
        return HcclResult::HCCL_E_PARA;
    }

    if (!hcclComm->IsCommunicatorV2()) {
        HCCL_WARNING("[%s] is not supported.", __func__);
        return HcclResult::HCCL_E_NOT_SUPPORT;
    }

    auto *collComm = hcclComm->GetCollComm();
    CHK_PTR_NULL(collComm);
    auto *myRank = collComm->GetMyRank();
    CHK_PTR_NULL(myRank);

    auto oldInsHandle = myRank->GetCcuInstance();
    if (oldInsHandle != 0) {
        HCCL_ERROR("[%s] failed, commId[%s] already has ccu instance[%llu], "
            "new instance[%llu] will not be retained or assigned.",
            __func__, commId.c_str(), oldInsHandle, insHandle);
        return HcclResult::HCCL_E_PARA;
    }

    const auto devLogicId = collComm->GetDeviceLogicId();
    if (devLogicId < 0) {
        HCCL_ERROR("[%s] failed, commId[%s] device logic id[%d] is invalid.",
            __func__, commId.c_str(), devLogicId);
        return HcclResult::HCCL_E_INTERNAL;
    }

    const auto ccuRet = hcomm::CcuInstanceMgr::GetInstance(devLogicId).Retain(insHandle);
    if (ccuRet != CcuResult::CCU_SUCCESS) {
        HCCL_ERROR("[%s] failed to retain ccu instance[%llu], commId[%s] device logic id[%d], ret[%d].",
            __func__, insHandle, commId.c_str(), devLogicId, ccuRet);
        return ConvertCcuResultToHcclResult(ccuRet);
    }

    myRank->SetCcuInstance(insHandle);
    HCCL_INFO("[%s] success, commId[%s] ccu instance[%llu], take time [%lld]us.",
        __func__, commId.c_str(), insHandle, DURATION_US(TIME_NOW() - startut));

    EXCEPTION_HANDLE_END
    return HcclResult::HCCL_SUCCESS;
}
