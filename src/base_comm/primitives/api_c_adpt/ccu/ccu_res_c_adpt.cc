/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "ccu_launch.h"
#include "ccu_res.h"

#include <vector>

#include "ccu_device_res.h"

#include "ccu_log.h"
#include "ccu_types.h"
#include "ccu_res_defs.h"
#include "ccu_kernel_func.h"
#include "ccu_device_pub.h"

#include "hcom_common.h"
#include "exception_handler.h"

#include "ccu_kernel_mgr.h"
#include "ccu_instance_mgr.h"
#include "ccu_res_desc_mgr.h"
#include "../../resources/ccu/ccu_device/ccu_res_batch_allocator.h"
#include "ccu_res_type_converter.h"

#include "thread.h"
#include "rt_external.h"

#include "env_config/env_config.h" // 暂时引用orion的环境变量处理模块

#include "ccu_device_pub.h"

#include "hcomm_adapter_rts.h"

CcuResult HcommCcuInsResDescCreate(uint32_t dieId, HcommCcuResDescHandle *handle)
{
    if (dieId >= hcomm::CCU_MAX_IODIE_NUM) {
        HCCL_ERROR("[%s] dieId[%u] is invalid, dieId should in [0, %u).", __func__, dieId, hcomm::CCU_MAX_IODIE_NUM);
        return CCU_E_PARA;
    }

    CCU_CHK_PTR_NULL(handle);

    const uint32_t devLogicId = HcclGetThreadDeviceId();
    CcuResult ret = hcomm::CcuInstanceMgr::GetInstance(devLogicId).GetResDescMgr().Create(dieId, *handle);
    return ret;
}

CcuResult HcommCcuInsResDescDestroy(HcommCcuResDescHandle handle)
{
    const uint32_t devLogicId = HcclGetThreadDeviceId();
    CcuResult ret = hcomm::CcuInstanceMgr::GetInstance(devLogicId).GetResDescMgr().Destroy(handle);
    return ret;
}

CcuResult HcommCcuInsResDescSetNum(HcommCcuResDescHandle handle, HcommCcuResType resType, uint32_t resNum)
{
    Hccl::ResType ccuResType;
    CCU_CHK_RET(hcomm::ConvertHcommCcuResTypeToHcclResType(resType, ccuResType));

    const uint32_t devLogicId = HcclGetThreadDeviceId();
    CcuResult ret = hcomm::CcuInstanceMgr::GetInstance(devLogicId).GetResDescMgr().SetResNum(handle, ccuResType, resNum);
    return ret;
}

CcuResult HcommCcuInsResDescQueryNum(HcommCcuResDescHandle handle, HcommCcuResType resType, uint32_t *num)
{
    CCU_CHK_PTR_NULL(num);
    Hccl::ResType ccuResType;
    CCU_CHK_RET(hcomm::ConvertHcommCcuResTypeToHcclResType(resType, ccuResType));

    const uint32_t devLogicId = HcclGetThreadDeviceId();
    CcuResult ret = hcomm::CcuInstanceMgr::GetInstance(devLogicId).GetResDescMgr().QueryResNum(handle, ccuResType, *num);
    return ret;
}

CcuResult HcommCcuInsResDescQueryDieId(HcommCcuResDescHandle handle, uint32_t *dieId)
{
    CCU_CHK_PTR_NULL(dieId);
    const uint32_t devLogicId = HcclGetThreadDeviceId();
    CcuResult ret = hcomm::CcuInstanceMgr::GetInstance(devLogicId).GetResDescMgr().QueryDieId(handle, *dieId);
    return ret;
}

CcuResult HcommCcuQueryRemainResDesc(HcommCcuResDescHandle handle)
{
    const uint32_t devLogicId = HcclGetThreadDeviceId();

    // [1] die 合法性前置校验
    uint32_t dieId = 0;
    CCU_CHK_RET(HcommCcuInsResDescQueryDieId(handle, &dieId));
    if (dieId >= hcomm::CCU_MAX_IODIE_NUM) {
        return CCU_E_PARA;
    }
    bool enableFlag = false;
    CCU_CHK_RET(hcomm::CcuGetDieEnableInfo(devLogicId, static_cast<uint8_t>(dieId), enableFlag));
    if (!enableFlag) {
        HCCL_ERROR("[%s] failed, dieId[%u] is not enabled.", __func__, dieId);
        return CCU_E_UNAVAIL;
    }

    // [2] 委托 CcuResDescMgr 在锁内查询剩余资源，防止 Get→Destroy 的 use-after-free
    auto &resDescMgr = hcomm::CcuInstanceMgr::GetInstance(devLogicId).GetResDescMgr();
    auto &allocator = hcomm::CcuResBatchAllocator::GetInstance(devLogicId);
    CCU_CHK_RET(resDescMgr.QueryRemainRes(handle, allocator));

    HCCL_INFO("[%s] success, handle[0x%llx] dieId[%u]", __func__, handle, dieId);
    return CCU_SUCCESS;
}

static CcuResult ConvertCcuResReqToResDesc(hcomm::CcuResDescMgr &resDescMgr,
    HcommCcuResDescHandle resDesc, const hcomm::CcuResReq &resReq, uint32_t instrCount, uint32_t selectedDie)
{
    CCU_CHK_RET(resDescMgr.SetResNum(resDesc, Hccl::ResType::LOOP,
        resReq.loopEngineReq[selectedDie] + resReq.blockLoopEngineReq[selectedDie]));
    CCU_CHK_RET(resDescMgr.SetResNum(resDesc, Hccl::ResType::MS,
        resReq.msReq[selectedDie] + resReq.blockMsReq[selectedDie]));
    CCU_CHK_RET(resDescMgr.SetResNum(resDesc, Hccl::ResType::XN,
        resReq.xnReq[selectedDie] + resReq.continuousXnReq[selectedDie]));
    CCU_CHK_RET(resDescMgr.SetResNum(resDesc, Hccl::ResType::GSA, resReq.gsaReq[selectedDie]));
    CCU_CHK_RET(resDescMgr.SetResNum(resDesc, Hccl::ResType::CKE,
        resReq.ckeReq[selectedDie] + resReq.blockCkeReq[selectedDie]));
    CCU_CHK_RET(resDescMgr.SetResNum(resDesc, Hccl::ResType::MISSION, resReq.missionReq.req[selectedDie]));
    CCU_CHK_RET(resDescMgr.SetResNum(resDesc, Hccl::ResType::INS, instrCount));
    return CcuResult::CCU_SUCCESS;
}

CcuResult HcommCcuKernelQueryResReq(const void *kernelFunc, const void **kernelArgs,
    uint32_t argNum, HcommCcuResDescHandle resDesc)
{
    CCU_CHK_PTR_NULL(kernelFunc);
    if (resDesc == 0 || argNum > 1) {
        HCCL_ERROR("[%s] failed, resDesc[0x%llx], argNum[%u].", __func__, resDesc, argNum);
        return CcuResult::CCU_E_PARA;
    }
    if (argNum == 1) {
        CCU_CHK_PTR_NULL(kernelArgs);
        CCU_CHK_PTR_NULL(kernelArgs[0]);
    }

    const uint32_t devLogicId = HcclGetThreadDeviceId();
    auto &resDescMgr = hcomm::CcuInstanceMgr::GetInstance(devLogicId).GetResDescMgr();
    uint32_t descriptorDieId = hcomm::CCU_MAX_IODIE_NUM;
    CCU_CHK_RET(resDescMgr.QueryDieId(resDesc, descriptorDieId));
    if (descriptorDieId >= hcomm::CCU_MAX_IODIE_NUM) {
        HCCL_ERROR("[%s] failed, descriptor dieId[%u] is invalid.", __func__, descriptorDieId);
        return CcuResult::CCU_E_PARA;
    }

    CCU_EXCEPTION_HANDLE_BEGIN
    hcomm::CcuResReq resReq{};
    uint32_t instrCount = 0;
    uint32_t selectedDie = hcomm::CCU_MAX_IODIE_NUM;
    auto &kernelMgr = hcomm::CcuKernelMgr::GetInstance(devLogicId);
    CCU_CHK_RET(kernelMgr.GetKernelResourceRequest(
        kernelFunc, kernelArgs, argNum, resReq, instrCount, selectedDie));
    if (selectedDie != descriptorDieId) {
        HCCL_ERROR("[%s] failed, selected die[%u] differs from descriptor die[%u].",
            __func__, selectedDie, descriptorDieId);
        return CcuResult::CCU_E_PARA;
    }
    CCU_CHK_RET(ConvertCcuResReqToResDesc(
        resDescMgr, resDesc, resReq, instrCount, selectedDie));
    CCU_EXCEPTION_HANDLE_END

    return CcuResult::CCU_SUCCESS;
}
