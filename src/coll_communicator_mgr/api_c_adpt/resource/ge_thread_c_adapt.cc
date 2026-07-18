/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <string>
#include "hccl/hccl_res.h"
#include "hccl_comm_pub.h"
#include "hccl_independent_common.h"
#include "comm_engine_utils.h"
#include "log.h"

#ifdef __cplusplus
extern "C" {
#endif

HcclResult HcclThreadResGetInfo(HcclComm comm, ThreadHandle thread, ThreadResType resType, uint32_t infoLen, void **info)
{
    CHK_PTR_NULL(comm);
    CHK_PTR_NULL(info);
    hccl::hcclComm *hcclComm = static_cast<hccl::hcclComm *>(comm);
    std::string commId = hcclComm->GetIdentifier();
    HCCL_INFO("Entry-[%s]:comm[%s], thread[0x%llx], resType[%d], infoLen[%u], info[%p]",
             __func__, commId.c_str(), thread, static_cast<int32_t>(resType), infoLen, info);
    HcclResult ret = HCCL_SUCCESS;
    if (hcclComm->IsCommunicatorV2()) {
        hccl::CollComm* collComm = hcclComm->GetCollComm();
        CHK_PTR_NULL(collComm);
        hccl::CommEngineResMgr* engineResMgr = collComm->GetCommEngineResMgr();
        CHK_PTR_NULL(engineResMgr);
        ret = engineResMgr->HcclThreadResGetInfo(thread, resType, infoLen, info);
    } else {
        DevType devType;
        CHK_RET(hrtGetDeviceType(devType));
        if (devType != DevType::DEV_TYPE_910B) {
            HCCL_ERROR("[%s] communicatorType is not supported.", __func__);
        }
        return HCCL_E_NOT_SUPPORT;
    }
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[%s] thread resource get info failed. thread[0x%llx], resType[%d], infoLen[%u], info[%p]",
         __func__, thread, static_cast<int32_t>(resType), infoLen, info), ret);
    HCCL_INFO("[%s]:comm[%s] get thread resource success. ", __func__, commId.c_str());
    return HCCL_SUCCESS;
}

#ifdef __cplusplus
}
#endif
