/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hccp_peer_manager.h"
#include "orion_adapter_rts.h"
#include "orion_adapter_hccp.h"

namespace Hccl {

HccpPeerManager &HccpPeerManager::GetInstance()
{
    static HccpPeerManager hccpPeerManager;
    return hccpPeerManager;
}

void HccpPeerManager::Init(s32 userDevId)
{
    std::lock_guard<std::mutex> lock(managerMutex_);

    if (instances_.count(userDevId) != 0) {
        instances_[userDevId].Ref();
        HCCL_INFO("[HccpPeerManager::%s] userDevId[%d] ra has initialized, ref[%d].",
                   __func__, userDevId, instances_[userDevId].Count());
        return;
    }
    HRaInitConfig cfg;
    cfg.phyId = HrtGetDevicePhyIdByIndex(userDevId);
    cfg.mode  = HrtNetworkMode::PEER;
    HrtRaInit(cfg);

    instances_[userDevId].Ref();
    HCCL_INFO("[HccpPeerManager::%s] userDevId[%d] ra init success.", __func__, userDevId);
}

void HccpPeerManager::DeInit(s32 userDevId)
{
    std::lock_guard<std::mutex> lock(managerMutex_);

    if (isDestroy) {
        HCCL_WARNING("[HccpPeerManager::%s] HccpPeerManager has been detroy", __func__);
        return;
    }

    // 校验是否存在
    if (instances_.count(userDevId) == 0) {
        HCCL_WARNING("[HccpPeerManager::%s] userDevId[%d] not ra init", __func__, userDevId);
        return;
    }

    // 引用计数-1
    instances_[userDevId].Unref();
    u32 count = instances_[userDevId].Count();
    HCCL_INFO("[HccpPeerManager::%s] userDevId[%d] release one, ref[%u].", __func__, userDevId, count);

    // 若引用计数为0, 则释放资源
    if (count == 0){
        HRaInitConfig cfg;
        cfg.phyId = HrtGetDevicePhyIdByIndex(userDevId);
        cfg.mode  = HrtNetworkMode::PEER;
        HrtRaDeInit(cfg);
        instances_.erase(userDevId);
        HCCL_INFO("[HccpPeerManager::%s] userDevId [%d] ra deinit success.", __func__, userDevId);
    }
}

void HccpPeerManager::DeInitAll()
{
    std::lock_guard<std::mutex> lock(managerMutex_);
    isDestroy = true;

    for (auto const &instance : instances_) {
        u32 count = instance.second.Count();
        CHK_PRT_CONT(count != 0, HCCL_WARNING("[HccpPeerManager::%s] release is not as expected, "
                        "userDevId[%d] ref[%u]", __func__, instance.first, count));
        HRaInitConfig cfg;
        cfg.phyId = HrtGetDevicePhyIdByIndex(instance.first);
        cfg.mode  = HrtNetworkMode::PEER;
        HrtRaDeInit(cfg);
        HCCL_INFO("[HccpPeerManager::%s] userDevId [%d] ra deinit success.", __func__, instance.first);
    }

    instances_.clear();
}

HccpPeerManager::~HccpPeerManager()
{
    DECTOR_TRY_CATCH("HccpPeerManager", DeInitAll());
}
} // namespace Hccl
