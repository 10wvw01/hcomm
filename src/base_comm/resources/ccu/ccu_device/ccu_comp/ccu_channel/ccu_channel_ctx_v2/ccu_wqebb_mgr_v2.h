
/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
 * Description: ccu device wqe basic block manager define file
 * Create: 2026-02-28
 */

#ifndef CCU_WQEBB_MGR_V2_H
#define CCU_WQEBB_MGR_V2_H

#include <memory>
#include <vector>

#include "ccu_wqebb_mgr.h"

namespace hcomm {

class CcuWqeBBMgrV2 : public CcuWqeBBMgr {
public:
    CcuWqeBBMgrV2(const int32_t devLogicId, const uint8_t dieId) : CcuWqeBBMgr(devLogicId, dieId) {}
    CcuWqeBBMgrV2() = default;
    ~CcuWqeBBMgrV2() override = default;

    HcclResult Init() override;
    HcclResult Alloc(const WqeBBReq& wqeBBReq, ResInfo &wqeBBInfo) override;
    HcclResult Release(const ResInfo &wqeBBInfo) override;

private:
    std::vector<bool> allocatedWqeBBBlocks; // 记录当前所有jetty的分配状态
};

}; // namespace hcomm

#endif  //CCU_WQEBB_MGR_V2_H