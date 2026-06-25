/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_CCU_VAR_EVENT_RES_MGR_H
#define HCOMM_CCU_VAR_EVENT_RES_MGR_H

#include <shared_mutex>
#include <vector>
#include <unordered_map>

#include "ccu_types.h"

#include "ccu_res_repo.h"

namespace hcomm {

enum class CcuVarEventType {
    VARIABLE = 0,
    EVENT    = 1,
};

struct CcuVarEventRes {
    CcuInsHandle insHandle{0};
    int32_t devLogicId{-1};
    uint8_t dieId{0};
    CcuVarEventType type{CcuVarEventType::VARIABLE};
    std::vector<ResInfo> resInfos{};
    CcuResRepository *resRepo{nullptr}; // 指向 insHandle 持有的资源池，释放时归还
};

class CcuVarEventResMgr {
public:
    static CcuVarEventResMgr &GetInstance(const int32_t deviceLogicId);

    CcuResult Acquire(CcuInsHandle insHandle, CcuResRepository &resRepo, CcuVarEventType type,
        uint8_t dieId, uint32_t num, uint64_t &handle);
    CcuResult GetAddr(CcuVarEventType type, uint64_t handle, uint32_t index, uint64_t &va) const;
    CcuResult GetVariableXnId(uint64_t handle, uint32_t index, uint8_t &dieId, uint32_t &xnId) const;
    CcuResult GetEventCkeId(uint64_t handle, uint32_t index, uint8_t &dieId, uint32_t &ckeId) const;
    CcuResult ReleaseByInstance(CcuInsHandle insHandle);

private:
    explicit CcuVarEventResMgr() = default;
    ~CcuVarEventResMgr() = default;

    CcuVarEventResMgr(const CcuVarEventResMgr &that) = delete;
    CcuVarEventResMgr &operator=(const CcuVarEventResMgr &that) = delete;

    static CcuResult AllocFromPool(std::vector<ResInfo> &pool, uint32_t num,
        std::vector<ResInfo> &out);
    static void ReturnToPool(std::vector<ResInfo> &pool, const std::vector<ResInfo> &res);
    CcuResult ComputeVariableAddr(const CcuVarEventRes &res, uint32_t index, uint64_t &va) const;
    static CcuResult ComputeEventAddr(const CcuVarEventRes &res, uint32_t index, uint64_t &va);

    int32_t devLogicId_{-1};
    uint64_t handleSeed_{0};
    mutable std::shared_timed_mutex mapMutex_;
    std::unordered_map<uint64_t, CcuVarEventRes> resMap_{};
};

} // namespace hcomm

#endif // HCOMM_CCU_VAR_EVENT_RES_MGR_H
