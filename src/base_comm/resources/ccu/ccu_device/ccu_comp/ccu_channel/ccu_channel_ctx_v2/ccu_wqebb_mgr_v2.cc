/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
 * Description: ccu device wqe basic block manager
 * Create: 2025-02-20
 */

#include "ccu_wqebb_mgr_v2.h"

#include "ccu_res_specs.h"

namespace hcomm {

HcclResult CcuWqeBBMgrV2::Init()
{
    uint32_t wqeBBNum = 0; // 获取失败或为0场景，分配将按资源不足操作
    uint32_t jettyNum = 0;
    uint32_t blockNum = 0;
    (void)CcuResSpecifications::GetInstance(devLogicId_).GetWqeBBNum(dieId_, wqeBBNum);
    (void)CcuResSpecifications::GetInstance(devLogicId_).GetJettyNum(dieId_, jettyNum);
    if( jettyNum == 0){
        HCCL_WARNING("[CcuWqeBBMgrV2][%s] failed, jettyNum is [%u].", __func__, jettyNum);
        return HcclResult::HCCL_E_UNAVAIL;
    } else {
        blockNum = wqeBBNum / jettyNum; 
    }
    allocatedWqeBBBlocks.resize(blockNum, false);
    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuWqeBBMgrV2::Alloc(const WqeBBReq& wqeBBReq, ResInfo &wqeBBInfo)
{
    wqeBBInfo.startId = wqeBBReq.jettyCtxStartId * CCU_V2_FIXED_SQ_SIZE;
    wqeBBInfo.num = CCU_V2_FIXED_SQ_SIZE;
    // 检查是否可用，防止重新分配
    if (wqeBBReq.jettyCtxStartId > allocatedWqeBBBlocks.size()) { 
        HCCL_ERROR("[CcuWqeBBMgrV2][%s] failed, jetty ctx start id[%u] is not expected, "
            "more than specNum[%zu].", __func__, wqeBBReq.jettyCtxStartId,  allocatedWqeBBBlocks.size());
        return HcclResult::HCCL_E_INTERNAL;
    }

    if (allocatedWqeBBBlocks[wqeBBReq.jettyCtxStartId]) {
        HCCL_ERROR("[CcuWqeBBMgrV2][%s] failed, the jetty ctx id[%d] has been allocated.",
            __func__, wqeBBReq.jettyCtxStartId);
        return HcclResult::HCCL_E_INTERNAL;
    }

    if (!allocatedWqeBBBlocks[wqeBBReq.jettyCtxStartId]) {
        allocatedWqeBBBlocks[wqeBBReq.jettyCtxStartId] = true;
    }

    HCCL_INFO("CcuWqeBBMgrV2::[%s] jettyCtxStartId[%u], wqeBBInfo.startId[%d], wqeBBInfo.num[%u]",
        __func__, wqeBBReq.jettyCtxStartId, wqeBBInfo.startId, wqeBBInfo.num);
    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuWqeBBMgrV2::Release(const ResInfo &wqeBBInfo)
{
    auto startId = wqeBBInfo.startId / CCU_V2_FIXED_SQ_SIZE;
    if (startId > allocatedWqeBBBlocks.size()) {
        HCCL_ERROR("[CcuWqeBBMgrV2][%s] failed, jetty ctx start id[%u] is not expected, "
            "more than specNum[%zu] .",  __func__, startId,  allocatedWqeBBBlocks.size());
        return HcclResult::HCCL_E_INTERNAL;
    }
    if (allocatedWqeBBBlocks[startId]) {
        allocatedWqeBBBlocks[startId] = false;
    }
    return HcclResult::HCCL_SUCCESS;
}

}; // namespace hcomm