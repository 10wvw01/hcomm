/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
 * Description: ccu device wqe basic block manager define file
 * Create: 2025-02-08
 */

#ifndef CCU_WQEBB_MGR_V1_H
#define CCU_WQEBB_MGR_V1_H

#include <memory>
#include "ccu_wqebb_mgr.h"

namespace hcomm {

class CcuWqeBBMgrV1 : public CcuWqeBBMgr {
public:
    CcuWqeBBMgrV1(const int32_t devLogicId, const uint8_t dieId) : CcuWqeBBMgr(devLogicId, dieId) {}
    CcuWqeBBMgrV1() = default;
    ~CcuWqeBBMgrV1() override = default;

    HcclResult Init() override;
    HcclResult Alloc(const WqeBBReq& wqeBBReq, ResInfo &wqeBBInfo) override;
    HcclResult Release(const ResInfo &wqeBBInfo) override;

private:
    std::unique_ptr<CcuResIdAllocator> idAllocator{nullptr};
};

}; // namespace hcomm

#endif