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

// RankGraph 的实现和分配均位于 hcomm，跨 SO 持有时也必须回到 hcomm 执行析构。
void DestroyRankGraphImpl(RankGraph *rankGraph)
{
    delete rankGraph;
}

std::shared_ptr<RankGraph> MakeSharedRankGraph(std::unique_ptr<RankGraph> rankGraph)
{
    // 自定义 deleter 随 shared_ptr 控制块传递，使 hccl_v2 调用方无需直接 delete hcomm 创建的对象。
    RankGraph *rawRankGraph = rankGraph.release();
    try {
        return std::shared_ptr<RankGraph>(rawRankGraph, DestroyRankGraphImpl);
    } catch (...) {
        // shared_ptr 控制块分配失败时，unique_ptr 已释放所有权，需要显式回收原对象。
        DestroyRankGraphImpl(rawRankGraph);
        throw;
    }
}

HcclResult FillBuildResult(RankGraphBuilder &rankGraphBuilder, std::unique_ptr<RankGraph> rankGraph,
    RankGraphBuildResult &result)
{
    // 在栈上 builder 析构前转移完整结果，保证 RankGraph、RankTableInfo 与 TopoInfo 来自同一次构建。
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

// BuildRankGraph 是三个 provider 入口共享的构建骨架，BuildFunc 表示各入口不同的构建动作：
// 1. 在 hcomm 内创建临时 RankGraphBuilder，避免向 hccl_v2 暴露具体实现类；
// 2. 将 builder 交给调用方传入的 lambda，由 lambda 选择 Build 或 RecoverBuild 并绑定所需参数；
// 3. lambda 返回 RankGraph 后，从同一个 builder 中取出 RankTableInfo 和 TopoInfo，统一填充 result。
// 使用模板可以直接接收不同类型的 lambda，无需引入 std::function，也无需为每个入口重复生命周期和结果收集逻辑。
// 本层不处理异常，调用入口可根据自身错误处理约定选择直接调用，或再通过 RunBuild 转换为错误码。
// 普通构建调用链：BuildFrom*Impl -> BuildRankGraph -> lambda -> RankGraphBuilder::Build -> FillBuildResult。
template <typename BuildFunc>
HcclResult BuildRankGraph(BuildFunc &&buildFunc, RankGraphBuildResult &result)
{
    RankGraphBuilder rankGraphBuilder;
    return FillBuildResult(rankGraphBuilder, buildFunc(rankGraphBuilder), result);
}

// RunBuild 不执行额外的构建步骤，只为 BuildRankGraph 增加异常到 HcclResult 的适配：
// - 构建成功或 FillBuildResult 返回失败时，直接透传其 HcclResult；
// - HcclException 保留原始错误码，标准异常和未知异常统一转换为 HCCL_E_INTERNAL；
// - funcName 仅用于标识发生异常的 provider 入口，便于日志定位。
// 它沿用 BuildFunc 模板参数，因此可以包装任意构建 lambda；目前只有 RecoverBuildImpl 使用该包装。
// 恢复路径按错误码逐层返回；普通初始化入口则直接调用 BuildRankGraph，保留外层 Init 的异常处理流程。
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

// 三个窄入口分别承接字符串初始化、RootInfoDetect 结果初始化和故障恢复，
// 最终都复用 hcomm 中的同一套 RankGraphBuilder 实现。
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

// 将 bridge 的四个字段绑定到本文件中的 provider 实现；调用函数指针等价于调用对应的 Impl 函数。
const RankGraphBuilderBridge RANK_GRAPH_BUILDER_BRIDGE = {
    BuildFromStringImpl,
    BuildFromRankTableImpl,
    RecoverBuildImpl,
    DestroyRankGraphImpl,
};

// hcomm 装载时向 hccl_v2 发布窄回调接口，legacy 调用方无需链接 RankGraphBuilder 的具体实现。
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
