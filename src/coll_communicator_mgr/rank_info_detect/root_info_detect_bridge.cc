/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "root_info_detect_bridge.h"

#include "log.h"

namespace Hccl {
namespace {
RootInfoDetectBridge &BridgeSlot()
{
    static RootInfoDetectBridge bridge{};
    return bridge;
}
} // namespace

HcclResult RegisterRootInfoDetectBridge(const RootInfoDetectBridge &bridge)
{
    if (bridge.getRootInfo == nullptr || bridge.detectRankTable == nullptr) {
        return HCCL_E_PTR;
    }
    auto &registeredBridge = BridgeSlot();
    if (registeredBridge.getRootInfo != nullptr || registeredBridge.detectRankTable != nullptr) {
        HCCL_ERROR("[%s] RootInfoDetect bridge has already been registered.", __func__);
        return HCCL_E_INTERNAL;
    }
    registeredBridge = bridge;
    return HCCL_SUCCESS;
}

const RootInfoDetectBridge *GetRootInfoDetectBridge()
{
    const auto &bridge = BridgeSlot();
    if (bridge.getRootInfo == nullptr || bridge.detectRankTable == nullptr) {
        return nullptr;
    }
    HCCL_INFO("[%s] RootInfoDetect bridge lookup success.", __func__);
    return &bridge;
}
} // namespace Hccl
