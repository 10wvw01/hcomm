/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_RANK_GRAPH_BUILDER_BRIDGE_H
#define HCOMM_RANK_GRAPH_BUILDER_BRIDGE_H

#include <memory>
#include <string>

#include "hccl/hccl_types.h"
#include "rank_gph.h"
#include "rank_table_info.h"
#include "topo_info.h"

namespace Hccl {

// 跨 SO 返回的一次完整构建结果，调用方应将三项数据作为同一份拓扑快照使用。
struct RankGraphBuildResult {
    std::shared_ptr<RankGraph> rankGraph;
    RankTableInfo rankTableInfo;
    TopoInfo topoInfo;
};

// hccl_v2 与 hcomm 之间的函数指针表，本结构只描述调用签名，不包含 RankGraphBuilder 实现。
// 注册链：hcomm 加载 provider -> provider 构造 RANK_GRAPH_BUILDER_BRIDGE -> RegisterRankGraphBuilderBridge
//         将四个 provider 函数地址保存到 hccl_v2 的槽位。
// 调用链：legacy 获取槽位 -> 调用 bridge->buildFrom* / recoverBuild -> 通过函数指针进入 hcomm provider。
struct RankGraphBuilderBridge {
    // 从序列化 rank table 构建拓扑，对应 provider 的 BuildFromStringImpl。
    using BuildFromStringFunc = HcclResult (*)(const std::string &rankTable, const std::string &topoPath,
        RankId myRank, RankGraphBuildResult &result);
    // 从 RootInfoDetect 已解析的 RankTableInfo 构建拓扑，对应 provider 的 BuildFromRankTableImpl。
    using BuildFromRankTableFunc = HcclResult (*)(const RankTableInfo &rankTable, const std::string &topoPath,
        RankId myRank, RankGraphBuildResult &result);
    // 从故障恢复快照重建拓扑，对应 provider 的 RecoverBuildImpl。
    using RecoverBuildFunc = HcclResult (*)(const RankTableInfo &rankTable, const TopoInfo &topoInfo, RankId myRank,
        RankGraphBuildResult &result);
    // 回到创建 RankGraph 的 hcomm 中执行析构，对应 provider 的 DestroyRankGraphImpl。
    using DestroyRankGraphFunc = void (*)(RankGraph *rankGraph);

    BuildFromStringFunc buildFromString{nullptr};
    BuildFromRankTableFunc buildFromRankTable{nullptr};
    RecoverBuildFunc recoverBuild{nullptr};
    DestroyRankGraphFunc destroyRankGraph{nullptr};
};

// provider 的静态 registrar 在 hcomm 装载阶段调用 Register；legacy 在运行阶段通过 Get 取得已注册的函数表。
HcclResult RegisterRankGraphBuilderBridge(const RankGraphBuilderBridge &bridge);
const RankGraphBuilderBridge *GetRankGraphBuilderBridge();

} // namespace Hccl

#endif // HCOMM_RANK_GRAPH_BUILDER_BRIDGE_H
