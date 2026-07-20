/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include <hccl/hccl_comm.h>
#include <mockcpp/mokc.h>
#include <mockcpp/mockcpp.hpp>
#include <iostream>
#include <unistd.h>

#define private public
#define protected public

#include "base_config.h"
#include "ccu_component.h"
#include "ccu_context_mgr_imp.h"
#include "ccu_res_batch_allocator.h"
#include "communicator_impl.h"
#include "detour_service.h"
#include "env_config.h"
#include "json_parser.h"
#include "phy_topo.h"
#include "phy_topo_builder.h"
#include "rank_gph.h"
#include "rank_graph_builder.h"
#include "rank_table.h"
#include "ranktable_builder.h"
#include "sal.h"

#undef private
#undef protected

using namespace Hccl;

namespace {
RankTableInfo ParseRankTable4p()
{
    RankTableInfo rankTable;
    JsonParser rankTableParser;
    rankTableParser.ParseString(RankTable_4p, rankTable);
    return rankTable;
}

void SelectNetLayers(RankTableInfo &rankTable, const std::set<u32> &selectedLayers)
{
    for (auto &rankInfo : rankTable.ranks) {
        auto &levelInfos = rankInfo.rankLevelInfos;
        levelInfos.erase(std::remove_if(levelInfos.begin(), levelInfos.end(),
            [&selectedLayers](const RankLevelInfo &levelInfo) {
                return selectedLayers.count(levelInfo.netLayer) == 0;
            }), levelInfos.end());
    }
}

void MoveTopoDescToLayer(RankTableInfo &rankTable, u32 netLayer)
{
    for (auto &rankInfo : rankTable.ranks) {
        RankLevelInfo topoDescLevel = rankInfo.rankLevelInfos.front();
        topoDescLevel.netLayer = netLayer;
        rankInfo.rankLevelInfos = {topoDescLevel};
    }
}
} // namespace

class RankGraphBuilderTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        GenTopoFile();
        std::cout << "RankGraphBuilderTest SetUP" << std::endl;
    }

    static void TearDownTestCase()
    {
        DelTopoFile();
        std::cout << "RankGraphBuilderTest TearDown" << std::endl;
    }

    virtual void SetUp()
    {
        std::cout << "A Test case in RankGraphBuilderTest SetUP" << std::endl;
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        std::cout << "A Test case in RankGraphBuilderTest TearDown" << std::endl;
    }
};

TEST_F(RankGraphBuilderTest, Ut_Build_When_Normal_Expect_Success)
{
    PhyTopo::GetInstance()->Clear();
    RankGraphBuilder rankGraphBuilder;
    std::unique_ptr<RankGraph> rankGraph = rankGraphBuilder.Build(RankTable2p, "topo.json", 0);
    EXPECT_NE(nullptr, rankGraph);
    auto path1 = rankGraph->GetPaths(0, 0, 1);
    EXPECT_NE(1, path1.size());
    auto path2 = rankGraph->GetPaths(0, 1, 0);
    EXPECT_NE(1, path2.size());
}

TEST_F(RankGraphBuilderTest, Ut_BuildRankGraph_When_Normal_Expect_Success)
{
    // when
    MOCKER_CPP(&RankGraphBuilder::BuildFromRankTable).stubs().will(ignoreReturnValue());
    MOCKER_CPP(&RankGraph::InitInnerRanks).stubs().will(ignoreReturnValue());
    MOCKER_CPP(&RankGraphBuilder::BuildPeer2PeerLinks).stubs().will(ignoreReturnValue());
    MOCKER_CPP(&DetourService::InsertDetourLinks).stubs().with(mockcpp::any()).will(ignoreReturnValue());
    MOCKER_CPP(&RankGraphBuilder::UpdateTopoInstForMyRankOnly).stubs().with(mockcpp::any()).will(ignoreReturnValue());
    MOCKER_CPP(&RankGraphBuilder::SetEndpointDesc).stubs();
    // then
    RankGraphBuilder rankGraphBuilder;
    Hccl::RankTableInfo tmpRankTable;
    tmpRankTable.rankCount = 3;
    rankGraphBuilder.rankTable_ = make_unique<Hccl::RankTableInfo>(tmpRankTable);
    rankGraphBuilder.myRank_ = 0;
    EXPECT_NO_THROW(rankGraphBuilder.BuildRankGraph());
}

TEST_F(RankGraphBuilderTest, Ut_Build_When_1pRankTable_Expect_Success)
{
    PhyTopo::GetInstance()->Clear();
    RankGraphBuilder rankGraphBuilder;
    std::string topoPath{HCOMM_CODE_ROOT_DIR "/test/legacy/ut/framework/topo/new_topo_builder/rank_graph_builder/1ptopo.json"};
    std::unique_ptr<RankGraph> rankGraph = rankGraphBuilder.Build(RankTable1p, topoPath, 0);
    EXPECT_NE(nullptr, rankGraph);
    auto path1 = rankGraph->GetPaths(0, 0, 1);
    EXPECT_EQ(0, path1.size());
    auto path2 = rankGraph->GetPaths(0, 1, 0);
    EXPECT_EQ(0, path2.size());
    vector<u32> subRankIds = {0};
    auto subRankGraph = rankGraph->CreateSubRankGraph(subRankIds);
    EXPECT_EQ(1, subRankGraph->GetInnerRankSize());
}

TEST_F(RankGraphBuilderTest, Ut_Build_When_OnePTopoFileWithoutEdge_Expect_Success)
{
    PhyTopo::GetInstance()->Clear();
    RankGraphBuilder rankGraphBuilder;
    std::string topoPath{HCOMM_CODE_ROOT_DIR "/test/legacy/ut/framework/topo/new_topo_builder/rank_graph_builder/1ptopo_without_edge.json"};
    std::unique_ptr<RankGraph> rankGraph = rankGraphBuilder.Build(RankTable1p, topoPath, 0);
    EXPECT_NE(nullptr, rankGraph);
    auto rankSize = rankGraph->GetRankSize();
    EXPECT_EQ(rankSize, 1);
    auto peer = rankGraph->GetPeer(rankGraph->GetMyRank());
    ASSERT_NE(peer, nullptr);
    EXPECT_EQ(peer->GetLocalId(), 0);
}

TEST_F(RankGraphBuilderTest, Ut_BuildFromRankTable_When_ValidRankTable_Expect_Success)
{
    // 校验BuildFromRankTable的Add(RankId, Peer)
    // when
    MOCKER_CPP(&PhyTopoBuilder::Build).stubs().with(mockcpp::any()).will(ignoreReturnValue());
    MOCKER_CPP(&RankGraph::InitInnerRanks).stubs().will(ignoreReturnValue());
    MOCKER_CPP(&DetourService::InsertDetourLinks).stubs().with(mockcpp::any()).will(ignoreReturnValue());
    MOCKER_CPP(&RankGraphBuilder::BuildPeer2PeerLinks).stubs().will(ignoreReturnValue());
    MOCKER_CPP(&RankGraphBuilder::AddFabricInfo).stubs().will(ignoreReturnValue());
    // then
    RankGraphBuilder rankGraphBuilder;
    std::unique_ptr<RankGraph> rankGraph;
    EXPECT_NO_THROW(rankGraph = rankGraphBuilder.Build(RankTable3p, "topo.json", 0));
    EXPECT_NE(rankGraph, nullptr);
}

TEST_F(RankGraphBuilderTest, ut_Build_When_4pRankTable_Expect_Success)
{
    PhyTopo::GetInstance()->Clear();
    RankGraphBuilder rankGraphBuilder;
    std::unique_ptr<RankGraph> rankGraph = rankGraphBuilder.Build(RankTable_4p, "topo.json", 0);
    EXPECT_NE(nullptr, rankGraph);
    std::vector<std::string> netIds = {"az0-rack0", "az0", "all"};
    for (s32 rankId = 0; rankId < 4; rankId++) {
        for (u32 netLayer = 0; netLayer < 3; netLayer++) {
            const NetInstance *fabGroup = rankGraph->GetNetInstanceByRankId(netLayer, rankId);
            EXPECT_EQ(netIds[netLayer], fabGroup->GetNetInstId());

            EXPECT_EQ(true, fabGroup->HasNode(NetInstance::Peer(rankId, 0, 0, 0).GetLocalId()));
            if (netLayer == 0) {
                EXPECT_EQ(NetType::TOPO_FILE_DESC, fabGroup->GetNetType());
            } else if (netLayer == 1) {
                EXPECT_EQ(NetType::CLOS, fabGroup->GetNetType());
            } else if (netLayer == 2) {
                EXPECT_EQ(NetType::CLOS, fabGroup->GetNetType());
            }
        }
    }

    std::vector<NetInstance::Path> pathsLayer0 = rankGraph->GetPaths(0, 0, 1);
    EXPECT_EQ(1, pathsLayer0.size());
    // GetPaths检查边0 - 1的level1的边 peer0->net0、net0->peer1、peer0->net1、net1->peer1
    std::vector<NetInstance::Path> pathsLayer1 = rankGraph->GetPaths(1, 0, 1);
    std::vector<std::string> ips1 = {"IpAddress[AF=v4, addr=192.168.101.1]", "IpAddress[AF=v4, addr=124.112.1.1]"};
    std::vector<std::string> ips2 = {"IpAddress[AF=v4, addr=192.168.101.11]", "IpAddress[AF=v4, addr=124.112.1.4]"};
    EXPECT_EQ(1, pathsLayer1.size());
    EXPECT_EQ(2, pathsLayer1[0].links.size());

    EXPECT_EQ(2, pathsLayer1[0].links[0].GetHop());
    EXPECT_EQ(LinkType::PEER2NET, pathsLayer1[0].links[0].GetType());
    EXPECT_EQ(std::set<Hccl::LinkProtocol>{LinkProtocol::UB_CTP}, pathsLayer1[0].links[0].GetLinkProtocols());
    EXPECT_EQ(0, pathsLayer1[0].links[0].GetSourceNode()->GetNodeId());
    EXPECT_EQ(4294967296, pathsLayer1[0].links[0].GetTargetNode()->GetNodeId());
    EXPECT_EQ(htonl(0xC0A86501), pathsLayer1[0].links[0].GetSourceIface()->GetAddr().GetBinaryAddress().addr.s_addr);

    EXPECT_EQ(2, pathsLayer1[0].links[1].GetHop());
    EXPECT_EQ(LinkType::PEER2NET, pathsLayer1[0].links[1].GetType());
    EXPECT_EQ(std::set<Hccl::LinkProtocol>{LinkProtocol::UB_CTP}, pathsLayer1[0].links[0].GetLinkProtocols());
    EXPECT_EQ(4294967296, pathsLayer1[0].links[1].GetSourceNode()->GetNodeId());
    EXPECT_EQ(1, pathsLayer1[0].links[1].GetTargetNode()->GetNodeId());
    EXPECT_EQ(htonl(0xC0A8650B), pathsLayer1[0].links[1].GetTargetIface()->GetAddr().GetBinaryAddress().addr.s_addr);

    std::vector<NetInstance::Path> pathsLayer2 = rankGraph->GetPaths(2, 2, 3);
    EXPECT_EQ(1, pathsLayer2.size());
    EXPECT_EQ(2, pathsLayer2[0].links.size());
}

TEST_F(RankGraphBuilderTest, Ut_Build_When_NoLayer0_Expect_Success)
{
    RankTableInfo rankTable;
    JsonParser rankTableParser;
    rankTableParser.ParseString(RankTable_4p, rankTable);
    for (auto &rankInfo : rankTable.ranks) {
        ASSERT_FALSE(rankInfo.rankLevelInfos.empty());
        ASSERT_EQ(0, rankInfo.rankLevelInfos.front().netLayer);
        rankInfo.rankLevelInfos.erase(rankInfo.rankLevelInfos.begin());
    }

    PhyTopo::GetInstance()->Clear();
    RankGraphBuilder rankGraphBuilder;
    std::unique_ptr<RankGraph> rankGraph = rankGraphBuilder.Build(rankTable, "topo.json", 0);

    ASSERT_NE(nullptr, rankGraph);
    EXPECT_EQ(0, rankGraph->GetInnerRankSize());
    const RankGraph *constRankGraph = rankGraph.get();
    EXPECT_EQ(nullptr, constRankGraph->GetNetInstanceByRankId(0, 0));
    EXPECT_NE(nullptr, constRankGraph->GetNetInstanceByRankId(1, 0));

    std::vector<NetInstance::Path> paths = rankGraph->GetPaths(1, 0, 1);
    ASSERT_EQ(1, paths.size());
    EXPECT_EQ(2, paths[0].links.size());
    std::vector<NetInstance::Path> layer2Paths = rankGraph->GetPaths(2, 0, 1);
    ASSERT_EQ(1, layer2Paths.size());
    EXPECT_EQ(2, layer2Paths[0].links.size());

    std::vector<u32> subRankIds = {0, 1};
    std::unique_ptr<RankGraph> subRankGraph;
    EXPECT_NO_THROW(subRankGraph = rankGraph->CreateSubRankGraph(subRankIds));
    ASSERT_NE(nullptr, subRankGraph);
    EXPECT_EQ(0, subRankGraph->GetInnerRankSize());

    CommunicatorImpl comm;
    comm.rankSize = rankGraph->GetRankSize();
    comm.myRank = 0;
    comm.rankGraph = std::move(rankGraph);
    EXPECT_NO_THROW(comm.CheckRankGraph());
    std::string identifier = "ut_rank_graph_without_layer0";
    EXPECT_EQ(HCCL_SUCCESS, comm.SaveTopoDesc(identifier));
    EXPECT_TRUE(comm.GetNeighboorRanks().empty());
    EXPECT_FALSE(comm.GetFullMeshLinks().empty());
    EXPECT_EQ(1, subRankGraph->GetPaths(1, 0, 1).size());
    EXPECT_EQ(1, subRankGraph->GetPaths(2, 0, 1).size());
}

TEST_F(RankGraphBuilderTest, Ut_Build_When_SelectedLayerCombinations_Expect_Success)
{
    // Covers every non-empty result for layers 0-2, including direct and not(...) expressions.
    const std::vector<std::pair<std::string, std::set<u32>>> configCases = {
        {"0", {0}}, {"1", {1}}, {"2", {2}}, {"0,1", {0, 1}}, {"not(1)", {0, 2}},
        {"not(0)", {1, 2}}, {"0,1,2", {0, 1, 2}}
    };

    for (const auto &configCase : configCases) {
        const std::string &expression = configCase.first;
        const std::set<u32> &selectedLayers = configCase.second;
        u32 layerMask = 0;
        for (u32 netLayer : selectedLayers) {
            layerMask |= (1U << netLayer);
        }
        SCOPED_TRACE(testing::Message() << "selected layer mask: " << layerMask);

        RankTableInfo rankTable = ParseRankTable4p();
        NetLayerSelection selection =
            ResolveNetLayerSelection(expression, "not(2)", GetRankTableNetLayers(rankTable));
        EXPECT_EQ(NetLayerConfigSource::COMM_CONFIG, selection.source);
        EXPECT_EQ(selectedLayers, selection.layers);
        PhyTopo::GetInstance()->Clear();
        RankGraphBuilder rankGraphBuilder;
        std::unique_ptr<RankGraph> rankGraph =
            rankGraphBuilder.Build(rankTable, "topo.json", 0, selection.layers);

        ASSERT_NE(nullptr, rankGraph);
        EXPECT_EQ(selectedLayers, rankGraph->GetLevels(0));
        EXPECT_EQ(selectedLayers.count(0) == 0 ? 0 : 4, rankGraph->GetInnerRankSize());
        const RankGraph *constRankGraph = rankGraph.get();
        for (u32 netLayer = 0; netLayer < 3; netLayer++) {
            const NetInstance *netInstance = constRankGraph->GetNetInstanceByRankId(netLayer, 0);
            if (selectedLayers.count(netLayer) == 0) {
                EXPECT_EQ(nullptr, netInstance);
                continue;
            }
            ASSERT_NE(nullptr, netInstance);
            std::vector<NetInstance::Path> paths = rankGraph->GetPaths(netLayer, 0, 1);
            ASSERT_EQ(1, paths.size());
            ASSERT_EQ(netLayer == 0 ? 1 : 2, paths[0].links.size());
            EXPECT_EQ(netLayer == 0 ? LinkType::PEER2PEER : LinkType::PEER2NET,
                      paths[0].links[0].GetType());
        }
    }
}


TEST_F(RankGraphBuilderTest, Ut_NetLayerConfig_When_Valid_Expect_NormalizedSelectionAndPriority)
{
    const std::set<u32> availableLayers = {0, 1, 2};

    NetLayerConfig direct = ParseNetLayerConfig(" 0, 1,1 ");
    EXPECT_EQ(NetLayerConfigMode::INCLUDE, direct.mode);
    EXPECT_EQ((std::set<u32>{0, 1}), direct.layers);

    NetLayerSelection commSelection = ResolveNetLayerSelection(" 2 ", "not(2)", availableLayers);
    EXPECT_EQ(NetLayerConfigSource::COMM_CONFIG, commSelection.source);
    EXPECT_EQ("2", commSelection.expression);
    EXPECT_EQ((std::set<u32>{2}), commSelection.layers);

    NetLayerSelection prioritySelection = ResolveNetLayerSelection("2", "not()", availableLayers);
    EXPECT_EQ(NetLayerConfigSource::COMM_CONFIG, prioritySelection.source);
    EXPECT_EQ((std::set<u32>{2}), prioritySelection.layers);

    NetLayerSelection envSelection = ResolveNetLayerSelection("   ", " not(0,0) ", availableLayers);
    EXPECT_EQ(NetLayerConfigSource::ENV, envSelection.source);
    EXPECT_EQ("not(0)", envSelection.expression);
    EXPECT_EQ((std::set<u32>{1, 2}), envSelection.layers);

    NetLayerSelection multiExcludeSelection = ResolveNetLayerSelection("", "not(0,1)", availableLayers);
    EXPECT_EQ(NetLayerConfigSource::ENV, multiExcludeSelection.source);
    EXPECT_EQ((std::set<u32>{2}), multiExcludeSelection.layers);

    NetLayerSelection defaultSelection = ResolveNetLayerSelection("", "EmptyString", availableLayers);
    EXPECT_EQ(NetLayerConfigSource::UNCONFIGURED, defaultSelection.source);
    EXPECT_TRUE(defaultSelection.expression.empty());
    EXPECT_EQ(availableLayers, defaultSelection.layers);

    const std::set<u32> allLayers = {0, 1, 2, 3, 4, 5, 6, 7};
    for (u32 layer = 0; layer < MAX_NET_LAYER; ++layer) {
        SCOPED_TRACE(testing::Message() << "layer: " << layer);
        EXPECT_EQ((std::set<u32>{layer}),
            ResolveNetLayerSelection(std::to_string(layer), "", allLayers).layers);
        std::set<u32> excludedLayers = allLayers;
        excludedLayers.erase(layer);
        EXPECT_EQ(excludedLayers,
            ResolveNetLayerSelection("not(" + std::to_string(layer) + ")", "", allLayers).layers);
    }
}

TEST_F(RankGraphBuilderTest, Ut_NetLayerConfig_When_Invalid_Expect_InvalidParamsException)
{
    const std::vector<std::string> invalidSyntax = {
        "8", "0,", ",0", "0,,1", "not()", "not(0),1", "0,not(1)", "not(not(0))",
        "not(0)not(1)", "-1", "01", "all", "EmptyString", "not(8)"
    };
    for (const std::string &expression : invalidSyntax) {
        SCOPED_TRACE(expression);
        EXPECT_THROW(ParseNetLayerConfig(expression), InvalidParamsException);
    }

    const std::set<u32> availableLayers = {0, 1, 2};
    for (const std::string &expression : {"3", "not(3)", "not(0,1,2)"}) {
        SCOPED_TRACE(expression);
        EXPECT_THROW(ResolveNetLayerSelection(expression, "", availableLayers), InvalidParamsException);
    }
    EXPECT_THROW(ResolveNetLayerSelection("", "", {}), InvalidParamsException);
}

TEST_F(RankGraphBuilderTest, Ut_GetRankTableNetLayers_When_RanksHaveDifferentLayers_Expect_Union)
{
    RankTableInfo rankTable = ParseRankTable4p();
    auto &rankOneLevels = rankTable.ranks[1].rankLevelInfos;
    rankOneLevels.erase(std::remove_if(rankOneLevels.begin(), rankOneLevels.end(), [](const RankLevelInfo &levelInfo) {
        return levelInfo.netLayer == 2;
    }), rankOneLevels.end());

    EXPECT_EQ((std::set<u32>{0, 1, 2}), GetRankTableNetLayers(rankTable));
}
TEST_F(RankGraphBuilderTest, Ut_HcclCommConfigNetLayer_When_V10AndV11_Expect_SafeTailRead)
{
    EXPECT_EQ(11U, HCCL_COMM_CONFIG_VERSION);
    EXPECT_LT(HCCL_COMM_CONFIG_USE_NET_LAYER, HCCL_COMM_CONFIG_RETRY);

    HcclCommConfig config{};
    HcclCommConfigInit(&config);
    EXPECT_TRUE(GetHcclCommConfigNetLayer(config).empty());
    SetHcclCommConfigNetLayer(config, "not(0)");
    EXPECT_EQ("not(0)", GetHcclCommConfigNetLayer(config));
    HcclCommConfig normalized = NormalizeHcclCommConfig(&config);
    EXPECT_EQ("not(0)", GetHcclCommConfigNetLayer(normalized));

    struct ConfigHeader {
        size_t size;
        uint32_t magicWord;
        uint32_t version;
        uint64_t reserved;
    };
    HcclCommConfig v10Config = config;
    ConfigHeader v10Header{};
    std::memcpy(&v10Header, v10Config.reserved, sizeof(v10Header));
    v10Header.size = offsetof(HcclCommConfig, hccl_use_net_layer);
    v10Header.version = 10;
    std::memcpy(v10Config.reserved, &v10Header, sizeof(v10Header));
    EXPECT_TRUE(GetHcclCommConfigNetLayer(v10Config).empty());
    HcclCommConfig normalizedV10 = NormalizeHcclCommConfig(&v10Config);
    EXPECT_TRUE(GetHcclCommConfigNetLayer(normalizedV10).empty());

    HcclCommConfig unterminated{};
    HcclCommConfigInit(&unterminated);
    std::memset(unterminated.hccl_use_net_layer, '1', sizeof(unterminated.hccl_use_net_layer));
    EXPECT_THROW(GetHcclCommConfigNetLayer(unterminated), InvalidParamsException);
}

TEST_F(RankGraphBuilderTest, Ut_SubRankGraph_When_ParentHasNoLayer0_Expect_InheritShrinkAndRejectOutOfRange)
{
    RankTableInfo rankTable = ParseRankTable4p();
    PhyTopo::GetInstance()->Clear();
    RankGraphBuilder rankGraphBuilder;
    std::unique_ptr<RankGraph> rankGraph = rankGraphBuilder.Build(rankTable, "topo.json", 0, {1, 2});
    ASSERT_NE(nullptr, rankGraph);

    const std::vector<u32> subRanks = {0, 1};
    const std::set<u32> supportedLayers = rankGraph->GetSupportedNetLayers(subRanks);
    EXPECT_EQ((std::set<u32>{1, 2}), supportedLayers);

    NetLayerSelection childSelection = ResolveNetLayerSelection("not(1)", "", supportedLayers);
    EXPECT_EQ((std::set<u32>{2}), childSelection.layers);
    std::unique_ptr<RankGraph> childGraph = rankGraph->CreateSubRankGraph(subRanks, childSelection.layers);
    ASSERT_NE(nullptr, childGraph);
    EXPECT_EQ((std::set<u32>{2}), childGraph->GetLevels(0));
    EXPECT_EQ(0, childGraph->GetInnerRankSize());

    EXPECT_THROW(ResolveNetLayerSelection("0", "", supportedLayers), InvalidParamsException);
    EXPECT_THROW(ResolveNetLayerSelection("not(1,2)", "", supportedLayers), InvalidParamsException);
    EXPECT_THROW(rankGraph->CreateSubRankGraph(subRanks, {}), InvalidParamsException);
}
TEST_F(RankGraphBuilderTest, Ut_SubRankGraph_When_RankMissesLayer_Expect_InheritCompleteLayersOnly)
{
    RankTableInfo rankTable = ParseRankTable4p();
    auto &rankOneLevels = rankTable.ranks[1].rankLevelInfos;
    rankOneLevels.erase(std::remove_if(rankOneLevels.begin(), rankOneLevels.end(), [](const RankLevelInfo &levelInfo) {
        return levelInfo.netLayer == 2;
    }), rankOneLevels.end());

    PhyTopo::GetInstance()->Clear();
    RankGraphBuilder rankGraphBuilder;
    std::unique_ptr<RankGraph> rankGraph = rankGraphBuilder.Build(rankTable, "topo.json", 0, {1, 2});
    ASSERT_NE(nullptr, rankGraph);

    const std::vector<u32> subRanks = {0, 1};
    EXPECT_EQ((std::set<u32>{1}), rankGraph->GetSupportedNetLayers(subRanks));
    std::unique_ptr<RankGraph> childGraph = rankGraph->CreateSubRankGraph(subRanks);
    ASSERT_NE(nullptr, childGraph);
    EXPECT_EQ((std::set<u32>{1}), childGraph->GetLevels(0));
    EXPECT_THROW(ResolveNetLayerSelection("2", "", rankGraph->GetSupportedNetLayers(subRanks)),
        InvalidParamsException);
}
TEST_F(RankGraphBuilderTest, Ut_Build_When_TopoDescIsOnLayer1To7_Expect_Peer2PeerLinks)
{
    for (u32 netLayer = 1; netLayer < MAX_NET_LAYER; netLayer++) {
        SCOPED_TRACE(testing::Message() << "topo desc layer: " << netLayer);
        RankTableInfo rankTable = ParseRankTable4p();
        MoveTopoDescToLayer(rankTable, netLayer);

        PhyTopo::GetInstance()->Clear();
        RankGraphBuilder rankGraphBuilder;
        std::unique_ptr<RankGraph> rankGraph = rankGraphBuilder.Build(rankTable, "topo.json", 0);

        ASSERT_NE(nullptr, rankGraph);
        EXPECT_EQ(0, rankGraph->GetInnerRankSize());
        EXPECT_EQ(std::set<u32>{netLayer}, rankGraph->GetLevels(0));
        const RankGraph *constRankGraph = rankGraph.get();
        EXPECT_EQ(nullptr, constRankGraph->GetNetInstanceByRankId(0, 0));
        const NetInstance *netInstance = constRankGraph->GetNetInstanceByRankId(netLayer, 0);
        ASSERT_NE(nullptr, netInstance);
        EXPECT_EQ(NetType::TOPO_FILE_DESC, netInstance->GetNetType());

        std::vector<NetInstance::Path> paths = rankGraph->GetPaths(netLayer, 0, 1);
        ASSERT_EQ(1, paths.size());
        ASSERT_EQ(1, paths[0].links.size());
        EXPECT_EQ(LinkType::PEER2PEER, paths[0].links[0].GetType());

        std::unique_ptr<RankGraph> subRankGraph = rankGraph->CreateSubRankGraph({0, 1});
        ASSERT_NE(nullptr, subRankGraph);
        EXPECT_EQ(std::set<u32>{netLayer}, subRankGraph->GetLevels(0));
        EXPECT_EQ(1, subRankGraph->GetPaths(netLayer, 0, 1).size());
    }
}

TEST_F(RankGraphBuilderTest, Ut_Build_When_RankListIsShuffled_Expect_UseRankIdAddress)
{
    RankTableInfo orderedRankTable = ParseRankTable4p();
    for (auto &rankInfo : orderedRankTable.ranks) {
        RankLevelInfo topoDescLevel = rankInfo.rankLevelInfos.front();
        topoDescLevel.netLayer = 1;
        RankLevelInfo closLevel = rankInfo.rankLevelInfos.back();
        rankInfo.rankLevelInfos = {topoDescLevel, closLevel};
    }
    PhyTopo::GetInstance()->Clear();
    RankGraphBuilder orderedBuilder;
    std::unique_ptr<RankGraph> orderedGraph = orderedBuilder.Build(orderedRankTable, "topo.json", 0);
    ASSERT_NE(nullptr, orderedGraph);
    std::vector<NetInstance::Path> orderedPaths = orderedGraph->GetPaths(1, 0, 1);
    ASSERT_EQ(1, orderedPaths.size());
    ASSERT_EQ(1, orderedPaths[0].links.size());
    ASSERT_NE(nullptr, orderedPaths[0].links[0].GetSourceIface());
    ASSERT_NE(nullptr, orderedPaths[0].links[0].GetTargetIface());
    const std::string expectedSourceAddr = orderedPaths[0].links[0].GetSourceIface()->GetAddr().Describe();
    const std::string expectedTargetAddr = orderedPaths[0].links[0].GetTargetIface()->GetAddr().Describe();
    std::vector<NetInstance::Path> orderedClosPaths = orderedGraph->GetPaths(2, 0, 1);
    ASSERT_EQ(1, orderedClosPaths.size());
    ASSERT_EQ(2, orderedClosPaths[0].links.size());
    ASSERT_NE(nullptr, orderedClosPaths[0].links.front().GetSourceIface());
    ASSERT_NE(nullptr, orderedClosPaths[0].links.back().GetTargetIface());
    const std::string expectedClosSourceAddr =
        orderedClosPaths[0].links.front().GetSourceIface()->GetAddr().Describe();
    const std::string expectedClosTargetAddr =
        orderedClosPaths[0].links.back().GetTargetIface()->GetAddr().Describe();

    RankTableInfo shuffledRankTable = orderedRankTable;
    std::reverse(shuffledRankTable.ranks.begin(), shuffledRankTable.ranks.end());
    PhyTopo::GetInstance()->Clear();
    RankGraphBuilder shuffledBuilder;
    std::unique_ptr<RankGraph> shuffledGraph = shuffledBuilder.Build(shuffledRankTable, "topo.json", 0);

    ASSERT_NE(nullptr, shuffledGraph);
    std::vector<NetInstance::Path> shuffledPaths = shuffledGraph->GetPaths(1, 0, 1);
    ASSERT_EQ(1, shuffledPaths.size());
    ASSERT_EQ(1, shuffledPaths[0].links.size());
    ASSERT_NE(nullptr, shuffledPaths[0].links[0].GetSourceIface());
    ASSERT_NE(nullptr, shuffledPaths[0].links[0].GetTargetIface());
    EXPECT_EQ(expectedSourceAddr, shuffledPaths[0].links[0].GetSourceIface()->GetAddr().Describe());
    EXPECT_EQ(expectedTargetAddr, shuffledPaths[0].links[0].GetTargetIface()->GetAddr().Describe());
    std::vector<NetInstance::Path> shuffledClosPaths = shuffledGraph->GetPaths(2, 0, 1);
    ASSERT_EQ(1, shuffledClosPaths.size());
    ASSERT_EQ(2, shuffledClosPaths[0].links.size());
    ASSERT_NE(nullptr, shuffledClosPaths[0].links.front().GetSourceIface());
    ASSERT_NE(nullptr, shuffledClosPaths[0].links.back().GetTargetIface());
    EXPECT_EQ(expectedClosSourceAddr,
              shuffledClosPaths[0].links.front().GetSourceIface()->GetAddr().Describe());
    EXPECT_EQ(expectedClosTargetAddr,
              shuffledClosPaths[0].links.back().GetTargetIface()->GetAddr().Describe());
}

TEST_F(RankGraphBuilderTest, Ut_Build_When_NoLayerIsSelected_Expect_InvalidParamsException)
{
    RankTableInfo rankTable = ParseRankTable4p();
    SelectNetLayers(rankTable, {});
    PhyTopo::GetInstance()->Clear();
    RankGraphBuilder rankGraphBuilder;
    EXPECT_THROW(rankGraphBuilder.Build(rankTable, "topo.json", 0), InvalidParamsException);
}

TEST_F(RankGraphBuilderTest, Init_error)
{
    CommunicatorImpl comm;
    comm.initFlag = true;
    CommParams commParams;
    std::unique_ptr<RankGraph> virtualTopo = std::make_unique<RankGraph>(0);
    HcclCommConfig subConfig;
    DevId inputDevLogicId = 0;
    auto ret = comm.Init(commParams, virtualTopo, subConfig, inputDevLogicId);
    EXPECT_EQ(HCCL_E_INTERNAL, ret);
}

TEST_F(RankGraphBuilderTest, CreateSubFabGroups_error)
{
    CommunicatorImpl comm;
    comm.initFlag = false;
    CommParams params;
    CommunicatorImpl subCommImpl;
    std::vector<u32> rankIds = {0, 1};
    auto ret = comm.CreateSubComm(params, rankIds, &subCommImpl);
    EXPECT_EQ(HCCL_E_INTERNAL, ret);
}

TEST_F(RankGraphBuilderTest, CreateSubFabGroups_error_1)
{
    CommunicatorImpl comm;
    comm.initFlag = false;
    CommParams params;
    CommunicatorImpl subCommImpl;
    HcclCommConfig subConfig;
    std::vector<u32> rankIds = {0, 1};
    auto ret = comm.CreateSubComm(params, rankIds, &subCommImpl, subConfig);
    EXPECT_EQ(HCCL_E_INTERNAL, ret);
}

TEST_F(RankGraphBuilderTest, Ut_RankGraphBuilderRecoverBuild_When_Invalid_Expect_InvalidParamsException)
{
    RankTableInfo rankTableInfo;
    TopoInfo topoInfo;
    RankGraphBuilder rankGraphBuilder;
    EXPECT_THROW(rankGraphBuilder.RecoverBuild(rankTableInfo, topoInfo, 0), InvalidParamsException);
}

TEST_F(RankGraphBuilderTest, Ut_RankGraphBuilderBuild_When_Empty_Expect_InvalidParamsException)
{
    PhyTopo::GetInstance()->initFlag = false;
    std::string rankTable;
    RankGraphBuilder rankGraphBuilder;
    std::string topoPath;
    EXPECT_THROW(rankGraphBuilder.Build(rankTable, topoPath, 0), InvalidParamsException);
    PhyTopo::GetInstance()->initFlag = true;
}
