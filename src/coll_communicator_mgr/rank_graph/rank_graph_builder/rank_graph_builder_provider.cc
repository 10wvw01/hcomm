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

#include <cstdio>
#include <exception>
#include <sys/syscall.h>
#include <unistd.h>

#include "hccl_exception.h"
#include "log.h"
#include "rank_graph_builder.h"

namespace Hccl {
namespace {

void DestroyRankGraphImpl(RankGraph *rankGraph)
{
    std::printf("DestroyRankGraphImpl begin tid[%ld] rankGraph[%p]\n", static_cast<long>(syscall(SYS_gettid)),
        static_cast<void *>(rankGraph));
    std::fflush(stdout);
    delete rankGraph;
    std::printf("DestroyRankGraphImpl end tid[%ld] rankGraph[%p]\n", static_cast<long>(syscall(SYS_gettid)),
        static_cast<void *>(rankGraph));
    std::fflush(stdout);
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
    result.rankTableInfo = std::move(*rankTableInfo);
    result.topoInfo = *topoInfo;
    return HCCL_SUCCESS;
}

template <typename BuildFunc>
HcclResult BuildRankGraph(BuildFunc &&buildFunc, RankGraphBuildResult &result)
{
    RankGraphBuilder rankGraphBuilder;
    return FillBuildResult(rankGraphBuilder, buildFunc(rankGraphBuilder), result);
}

template <typename BuildFunc>
HcclResult RunBuild(const char *funcName, BuildFunc &&buildFunc, RankGraphBuildResult &result)
{
    try {
        return BuildRankGraph(buildFunc, result);
    } catch (HcclException &e) {
        HCCL_ERROR("[%s] failed: %s", funcName, e.what());
        return e.GetErrorCode();
    } catch (std::exception &e) {
        HCCL_ERROR("[%s] failed: %s", funcName, e.what());
        return HCCL_E_INTERNAL;
    } catch (...) {
        HCCL_ERROR("[%s] failed: unknown exception", funcName);
        return HCCL_E_INTERNAL;
    }
}

HcclResult BuildFromStringImpl(const std::string &rankTable, const std::string &topoPath, RankId myRank,
    RankGraphBuildResult &result)
{
    return BuildRankGraph(
        [&](RankGraphBuilder &rankGraphBuilder) { return rankGraphBuilder.Build(rankTable, topoPath, myRank); }, result);
}

HcclResult BuildFromRankTableImpl(const RankTableInfo &rankTable, const std::string &topoPath, RankId myRank,
    RankGraphBuildResult &result)
{
    return BuildRankGraph(
        [&](RankGraphBuilder &rankGraphBuilder) { return rankGraphBuilder.Build(rankTable, topoPath, myRank); }, result);
}

HcclResult RecoverBuildImpl(const RankTableInfo &rankTable, const TopoInfo &topoInfo, RankId myRank,
    RankGraphBuildResult &result)
{
    return RunBuild(__func__,
        [&](RankGraphBuilder &rankGraphBuilder) {
            return rankGraphBuilder.RecoverBuild(rankTable, topoInfo, myRank);
        },
        result);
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
        HcclResult ret = RegisterRankGraphBuilderBridge(RANK_GRAPH_BUILDER_BRIDGE);
        if (ret != HCCL_SUCCESS) {
            HCCL_ERROR("[%s] register RankGraphBuilder bridge failed, ret[%d].", __func__, static_cast<int>(ret));
        }
    }
};

RankGraphBuilderBridgeRegistrar g_rankGraphBuilderBridgeRegistrar;

} // namespace
} // namespace Hccl
