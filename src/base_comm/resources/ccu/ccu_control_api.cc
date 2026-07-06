/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "ccu_device_res.h"
#include "ccu_res.h"

#include "adapter_rts_common.h"
#include "ccu_assist_v1.h"
#include "ccu_instance_mgr.h"
#include "ccu_log.h"
#include "hcom_common.h"
#include "hcomm_adapter_rts.h"

CcuResult HcommCcuInsCreate(const void *resDesc, uint32_t descNum, CcuInsHandle *insHandle)
{
    CCU_CHK_PTR_NULL(resDesc);
    CCU_CHK_PTR_NULL(insHandle);
    if (descNum != 1) {
        HCCL_ERROR("[%s] failed, desc num[%u] is more than expected[1].",
            __func__, descNum);
        return CcuResult::CCU_E_PARA;
    }

    auto *resDescPtr = static_cast<const CcuResDesc *>(resDesc);
    if (resDescPtr->dieId != hcomm::CCU_MAX_IODIE_NUM) {
        HCCL_ERROR("[%s] failed, ccu instance cannot be created with die id now.", __func__);
        return CcuResult::CCU_E_PARA;
    }

    const uint32_t devLogicId = HcclGetThreadDeviceId();
    CCU_CHK_RET(hcomm::CcuInstanceMgr::GetInstance(devLogicId).Create(resDescPtr->insType, *insHandle));

    return CcuResult::CCU_SUCCESS;
}

CcuResult HcommCcuInsDestroy(CcuInsHandle insHandle, int32_t curDeviceLogicId)
{
    const int32_t threadDevId = HcclGetThreadDeviceId();
    HCCL_INFO("[%s] curDeviceLogicId[%d], threadDevId[%d]", __func__, curDeviceLogicId, threadDevId);

    bool isDiffDevId = false;
    if (curDeviceLogicId != threadDevId) {
        CCU_CHK_RET(hrtSetDevice(curDeviceLogicId));
        isDiffDevId = true;
    }

    CcuResult ret = hcomm::CcuInstanceMgr::GetInstance(curDeviceLogicId).Destroy(insHandle);
    if (ret != CCU_SUCCESS) {
        HCCL_ERROR("[%s] Destroy CcuInstance failed, ret[%d]", __func__, ret);
    }

    if (isDiffDevId) {
        CCU_CHK_RET(hrtSetDevice(threadDevId));
    }
    return ret;
}

CcuResult HcommCcuGetMemToken(uint64_t srcVa, uint64_t size, uint64_t *tokenInfo)
{
    CCU_CHK_PTR_NULL(tokenInfo);

    if (srcVa == 0 || size == 0) {
        HCCL_ERROR("[%s] failed, srcVa[%llx] size[%llu] should not be 0.",
            __func__, srcVa, size);
        return CcuResult::CCU_E_PARA;
    }

    hcomm::rtMemUbTokenInfo info{};
    info.va = srcVa;
    info.size = size;
    CCU_CHK_RET(hcomm::RtsUbDevQueryInfo(QUERY_PROCESS_TOKEN, info));
    *tokenInfo = hcomm::CcuRep::CcuCombineTokenInfo(info.tokenId, info.tokenValue, 1);

    return CcuResult::CCU_SUCCESS;
}
