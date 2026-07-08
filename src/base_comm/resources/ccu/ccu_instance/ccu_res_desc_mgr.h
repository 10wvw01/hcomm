/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_CCU_RES_DESC_MGR_H
#define HCOMM_CCU_RES_DESC_MGR_H

#include <array>
#include <cstddef>
#include <memory>
#include <shared_mutex>
#include <unordered_map>

#include "ccu_res_defs.h"
#include "ccu_device_res.h"

namespace Hccl {
class ResType;
}

constexpr size_t CCU_RES_TYPE_COUNT = 7;

struct CcuResDesc {
    uint32_t dieId{};
    // TODO: Remove insType after CcuResDesc switches fully to resource-count descriptors.
    CcuInstanceType insType{CcuInstanceType::CCU_UNUSED};
    std::array<uint32_t, CCU_RES_TYPE_COUNT> resNum{};

    CcuResult SetResNum(Hccl::ResType resType, uint32_t num);
    CcuResult QueryResNum(Hccl::ResType resType, uint32_t &num) const;

private:
    static bool IsValidResType(Hccl::ResType resType);
    static size_t ResTypeIndex(Hccl::ResType resType);
};

namespace hcomm {

class CcuResDescMgr {
public:
    CcuResult Create(uint32_t dieId, HcommCcuResDescHandle &handle);
    const CcuResDesc *Get(HcommCcuResDescHandle handle) const;
    CcuResult Destroy(HcommCcuResDescHandle handle);
    CcuResult SetResNum(HcommCcuResDescHandle handle, Hccl::ResType resType, uint32_t resNum);
    CcuResult QueryResNum(HcommCcuResDescHandle handle, Hccl::ResType resType, uint32_t &resNum) const;
    CcuResult Deinit();

private:
    mutable std::shared_timed_mutex descMapMutex_;
    HcommCcuResDescHandle nextHandle_{0};
    std::unordered_map<HcommCcuResDescHandle, std::unique_ptr<CcuResDesc>> descMap_{};
};

} // namespace hcomm

#endif // HCOMM_CCU_RES_DESC_MGR_H
