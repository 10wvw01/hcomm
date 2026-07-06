/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_ROOT_INFO_DETECT_BRIDGE_H
#define HCOMM_ROOT_INFO_DETECT_BRIDGE_H

#include <memory>

#include "hccl/hccl_types.h"
#include "rank_table_info.h"
#include "root_handle_v2.h"

namespace Hccl {

struct RootInfoDetectBridge {
    using DetectContext = std::shared_ptr<void>;
    using GetRootInfoFunc = HcclResult (*)(HcclRootInfo *rootInfo);
    using DetectRankTableFunc = HcclResult (*)(u32 nRanks, u32 rank, const HcclRootHandleV2 &rootHandle,
        RankTableInfo &rankTable, DetectContext &detectContext);

    GetRootInfoFunc getRootInfo{nullptr};
    DetectRankTableFunc detectRankTable{nullptr};
};

HcclResult RegisterRootInfoDetectBridge(const RootInfoDetectBridge &bridge);
const RootInfoDetectBridge *GetRootInfoDetectBridge();

} // namespace Hccl

#endif // HCOMM_ROOT_INFO_DETECT_BRIDGE_H
