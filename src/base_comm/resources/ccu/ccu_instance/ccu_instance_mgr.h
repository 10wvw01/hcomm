/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_CCU_INSTANCE_MGR_H
#define HCOMM_CCU_INSTANCE_MGR_H

#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>

#include "ccu_types.h"
#include "ccu_instance.h"

namespace hcomm {

class CcuResDescMgr {
public:
    CcuResult Create(uint32_t dieId, CcuResDescHandle &handle);
    const CcuResDesc *Get(CcuResDescHandle handle) const;
    CcuResult Destroy(CcuResDescHandle handle);
    CcuResult SetResNum(CcuResDescHandle handle, Hccl::ResType resType, uint32_t resNum);
    CcuResult QueryResNum(CcuResDescHandle handle, Hccl::ResType resType, uint32_t &resNum) const;
    CcuResult Deinit();

private:
    mutable std::shared_timed_mutex descMapMutex_;
    CcuResDescHandle nextHandle_{0};
    std::unordered_map<CcuResDescHandle, std::unique_ptr<CcuResDesc>> descMap_{};
};

class CcuInstanceMgr {
public:
    static CcuInstanceMgr &GetInstance(const int32_t deviceLogicId);

    CcuResult Init();
    CcuResult Deinit();

    CcuResult Create(CcuInstanceType insType, CcuInsHandle &insHandle);
    CcuInstance *Get(CcuInsHandle insHandle) const;
    CcuResult Destroy(CcuInsHandle insHandle);
    CcuResDescMgr &GetResDescMgr();

private:
    explicit CcuInstanceMgr() = default;
    ~CcuInstanceMgr();

    CcuInstanceMgr(const CcuInstanceMgr &that) = delete;
    CcuInstanceMgr &operator=(const CcuInstanceMgr &that) = delete;

private:
    bool initializedFlag_{false};
    int32_t devLogicId_{-1};
    CcuInsHandle instanceId_{0};
    mutable std::shared_timed_mutex insMapMutex_;
    std::unordered_map<CcuInsHandle, std::unique_ptr<CcuInstance>> insMap_{};
    CcuResDescMgr resDescMgr_;
};
}; // namespace hcomm

#endif // HCOMM_CCU_INSTANCE_MGR_H
