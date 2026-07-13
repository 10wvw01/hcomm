/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "rank_graph_builder_bridge.h"

#include "log.h"

namespace Hccl {
namespace {
RankGraphBuilderBridge &BridgeSlot()
{
    static RankGraphBuilderBridge bridge{};
    return bridge;
}
} // namespace

HcclResult RegisterRankGraphBuilderBridge(const RankGraphBuilderBridge &bridge)
{
    if (bridge.buildFromString == nullptr || bridge.buildFromRankTable == nullptr || bridge.recoverBuild == nullptr ||
        bridge.destroyRankGraph == nullptr) {
        return HCCL_E_PTR;
    }
    auto &registeredBridge = BridgeSlot();
    if (registeredBridge.buildFromString != nullptr || registeredBridge.buildFromRankTable != nullptr ||
        registeredBridge.recoverBuild != nullptr || registeredBridge.destroyRankGraph != nullptr) {
        HCCL_ERROR("[%s] RankGraphBuilder bridge has already been registered.", __func__);
        return HCCL_E_INTERNAL;
    }
    registeredBridge = bridge;
    return HCCL_SUCCESS;
}

const RankGraphBuilderBridge *GetRankGraphBuilderBridge()
{
    const auto &bridge = BridgeSlot();
    if (bridge.buildFromString == nullptr || bridge.buildFromRankTable == nullptr || bridge.recoverBuild == nullptr ||
        bridge.destroyRankGraph == nullptr) {
        return nullptr;
    }
    return &bridge;
}
} // namespace Hccl
