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
    CcuResRepository *resRepo{nullptr};
    // 申请时对每个资源注册好的进程可访问 VA，下标与资源 index 一一对应
    std::vector<uint64_t> vaList{};
};

class CcuVarEventResMgr {
public:
    static CcuVarEventResMgr &GetInstance(const int32_t deviceLogicId);

    CcuResult Acquire(CcuInsHandle insHandle, CcuResRepository &resRepo, CcuVarEventType type,
        uint8_t dieId, uint32_t num, uint64_t &handle);
    CcuResult GetAddr(CcuVarEventType type, uint64_t handle, uint32_t index, uint64_t &va) const;
    CcuResult GetVariableXnId(uint64_t handle, uint32_t index, uint8_t &dieId, uint32_t &xnId) const;
    CcuResult GetEventCkeId(uint64_t handle, uint32_t index, uint8_t &dieId, uint32_t &ckeId) const;
    // 保存 Alloc 阶段为该 handle 注册好的全部资源 VA（下标与资源 index 一一对应）
    CcuResult SaveAddrs(CcuVarEventType type, uint64_t handle, const std::vector<uint64_t> &vaList);
    // 返回 Alloc 阶段已注册的第 index 个资源 VA
    CcuResult GetSavedAddr(CcuVarEventType type, uint64_t handle, uint32_t index, uint64_t &va) const;
    CcuResult ReleaseByHandle(uint64_t handle);
    CcuResult ReleaseByInstance(CcuInsHandle insHandle);
    CcuResult ExcludeAllocatedFromRepo(CcuInsHandle insHandle) const;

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
    // 释放资源前，将 Alloc 阶段映射的进程可访问 VA 逐个 unmap（仅处理已保存 VA 的资源）
    static void UnmapSavedAddrs(const CcuVarEventRes &res);

    int32_t devLogicId_{-1};
    uint64_t handleSeed_{0};
    mutable std::shared_timed_mutex mapMutex_;
    std::unordered_map<uint64_t, CcuVarEventRes> resMap_{};
};

} // namespace hcomm

#endif // HCOMM_CCU_VAR_EVENT_RES_MGR_H
