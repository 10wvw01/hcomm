/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "ccu_wqebb_mgr_v1.h"

#include <vector>

#include "ccu_res_specs.h"

namespace hcomm {

constexpr uint32_t UINT32_BITS = 32;

HcclResult CcuWqeBBMgrV1::Init()
{
    uint32_t wqeBBNum = 0; // 获取失败或为0场景，分配将按资源不足操作
    (void)CcuResSpecifications::GetInstance(devLogicId_).GetWqeBBNum(dieId_, wqeBBNum);
    idAllocator = std::make_unique<CcuResIdAllocator>(wqeBBNum);
    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuWqeBBMgrV1::Alloc(const WqeBBReq& wqeBBReq, ResInfo &wqeBBInfo)
{
    uint32_t wqeBBReqSize = GetWqeBBReqSizeBySqSize(wqeBBReq.sqSize);
    std::vector<ResInfo> resInfo;
    auto ret = idAllocator->Alloc(wqeBBReqSize, true, resInfo); // wqebb资源要求连续
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_WARNING("[CcuWqeBBMgrV1][%s] failed, sqSize[%u], wqeBBSize[%u]",
            __func__, ret, wqeBBReq.sqSize, wqeBBReqSize);
        return ret;
    }

    wqeBBInfo = resInfo[0]; // 分配连续资源包含1个元素
    return ret;
}

HcclResult CcuWqeBBMgrV1::Release(const ResInfo &wqeBBInfo)
{
    auto ret = idAllocator->Release(wqeBBInfo.startId, wqeBBInfo.num);
    CHK_PRT_RET(ret != HcclResult::HCCL_SUCCESS,
        HCCL_ERROR("[CcuWqeBBMgrV1][%s] failed, wqe basic block resource info[%s]",
            __func__, wqeBBInfo.Describe().c_str()),
        ret);

    return HcclResult::HCCL_SUCCESS;
}
}; // namespace hcomm