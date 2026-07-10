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

#include "ccu_instance.h"
#include "ccu_res_desc_mgr.h"

namespace hcomm {

class CcuInstanceMgr {
public:
    static CcuInstanceMgr &GetInstance(const int32_t deviceLogicId);

    CcuResult Init();
    CcuResult Deinit();

    CcuResult Create(CcuInstanceType insType, CcuInsHandle &insHandle);
    // 基于资源描述符数组创建实例（新接口路径）
    CcuResult CreateByResDescs(const CcuResDesc *descs[], uint32_t descNum, CcuInsHandle &insHandle);
    // 基于指定 ioDie 上的默认资源创建实例（用全部资源创建的路径）
    CcuResult CreateByDieIds(const uint32_t dieIds[], uint32_t dieNum, CcuInsHandle &insHandle);
    CcuInstance *Get(CcuInsHandle insHandle) const;
    CcuResult Destroy(CcuInsHandle insHandle);
    // 通信域绑定：原子完成存在性校验 + 绑定计数 +1，供 HcclCommAssignCcuIns 调用
    CcuResult IncBindRef(CcuInsHandle insHandle);
    // 通信域解绑：绑定计数 -1，归 0 则删除实例；供 myRank 析构调用
    CcuResult ReleaseBinding(CcuInsHandle insHandle);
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
