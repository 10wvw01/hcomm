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

#include <exception>

#include "hccl_exception.h"
#include "log.h"
#include "rank_graph_builder.h"

namespace Hccl {
namespace {

void DestroyRankGraphImpl(RankGraph *rankGraph)
{
    delete rankGraph;
}

std::shared_ptr<RankGraph> MakeSharedRankGraph(std::unique_ptr<RankGraph> rankGraph)
{
    RankGraph *rawRankGraph = rankGraph.release();
    try {
        return std::shared_ptr<RankGraph>(rawRankGraph, DestroyRankGraphImpl);
    } catch (...) {
        DestroyRankGraphImpl(rawRankGraph);
        throw;
    }
}

HcclResult FillBuildResult(RankGraphBuilder &rankGraphBuilder, std::unique_ptr<RankGraph> rankGraph,
    RankGraphBuildResult &result)
{
    std::unique_ptr<RankTableInfo> rankTableInfo = rankGraphBuilder.GetRankTableInfo();
    std::shared_ptr<TopoInfo> topoInfo = rankGraphBuilder.GetTopoInfo();
    if (rankGraph == nullptr || rankTableInfo == nullptr || topoInfo == nullptr) {
        HCCL_ERROR("[%s] rank graph build result is invalid.", __func__);
        return HCCL_E_INTERNAL;
    }

    result.rankGraph = MakeSharedRankGraph(std::move(rankGraph));
    result.rankTableInfo = *rankTableInfo;
    result.topoInfo = *topoInfo;
    return HCCL_SUCCESS;
}

HcclResult BuildFromStringImpl(const std::string &rankTable, const std::string &topoPath, RankId myRank,
    RankGraphBuildResult &result)
{
    try {
        RankGraphBuilder rankGraphBuilder;
        return FillBuildResult(rankGraphBuilder, rankGraphBuilder.Build(rankTable, topoPath, myRank), result);
    } catch (HcclException &e) {
        HCCL_ERROR("[%s] failed: %s", __func__, e.what());
        return e.GetErrorCode();
    } catch (std::exception &e) {
        HCCL_ERROR("[%s] failed: %s", __func__, e.what());
        return HCCL_E_INTERNAL;
    } catch (...) {
        HCCL_ERROR("[%s] failed: unknown exception", __func__);
        return HCCL_E_INTERNAL;
    }
}

HcclResult BuildFromRankTableImpl(const RankTableInfo &rankTable, const std::string &topoPath, RankId myRank,
    RankGraphBuildResult &result)
{
    try {
        RankGraphBuilder rankGraphBuilder;
        return FillBuildResult(rankGraphBuilder, rankGraphBuilder.Build(rankTable, topoPath, myRank), result);
    } catch (HcclException &e) {
        HCCL_ERROR("[%s] failed: %s", __func__, e.what());
        return e.GetErrorCode();
    } catch (std::exception &e) {
        HCCL_ERROR("[%s] failed: %s", __func__, e.what());
        return HCCL_E_INTERNAL;
    } catch (...) {
        HCCL_ERROR("[%s] failed: unknown exception", __func__);
        return HCCL_E_INTERNAL;
    }
}

HcclResult RecoverBuildImpl(const RankTableInfo &rankTable, const TopoInfo &topoInfo, RankId myRank,
    RankGraphBuildResult &result)
{
    try {
        RankGraphBuilder rankGraphBuilder;
        return FillBuildResult(rankGraphBuilder, rankGraphBuilder.RecoverBuild(rankTable, topoInfo, myRank), result);
    } catch (HcclException &e) {
        HCCL_ERROR("[%s] failed: %s", __func__, e.what());
        return e.GetErrorCode();
    } catch (std::exception &e) {
        HCCL_ERROR("[%s] failed: %s", __func__, e.what());
        return HCCL_E_INTERNAL;
    } catch (...) {
        HCCL_ERROR("[%s] failed: unknown exception", __func__);
        return HCCL_E_INTERNAL;
    }
}

const RankGraphBuilderBridge RANK_GRAPH_BUILDER_BRIDGE = {
    BuildFromStringImpl,
    BuildFromRankTableImpl,
    RecoverBuildImpl,
    DestroyRankGraphImpl,
};

struct RankGraphBuilderBridgeRegistrar {
    RankGraphBuilderBridgeRegistrar()
    {
        (void)RegisterRankGraphBuilderBridge(RANK_GRAPH_BUILDER_BRIDGE);
    }
};

RankGraphBuilderBridgeRegistrar g_rankGraphBuilderBridgeRegistrar;

} // namespace
} // namespace Hccl
