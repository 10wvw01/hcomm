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
#include <array>
#include <cstddef>

#include <hccl/hccl_comm.h>
#include "rank_graph_builder.h"
#include "detour_service.h"
#include "json_parser.h"
#include "phy_topo_builder.h"

namespace Hccl {

using namespace std;

namespace {
struct HcclCommConfigInfoHeader {
    size_t size;
    uint32_t magicWord;
    uint32_t version;
    uint64_t reserved;
};

bool GetCommConfigHeader(const HcclCommConfig &config, HcclCommConfigInfoHeader &header)
{
    static_assert(sizeof(HcclCommConfigInfoHeader) == HCCL_COMM_CONFIG_INFO_BYTES,
        "HcclCommConfig header size does not match reserved area");
    if (memcpy_s(&header, sizeof(header), config.reserved, sizeof(header)) != EOK) {
        THROW<InternalException>("[NetLayerConfig] failed to copy HcclCommConfig header.");
    }
    return header.magicWord == HCCL_COMM_CONFIG_MAGIC_WORD && header.size >= HCCL_COMM_CONFIG_INFO_BYTES;
}

size_t GetCommConfigReadableSize(const HcclCommConfig &config)
{
    HcclCommConfigInfoHeader header{};
    if (GetCommConfigHeader(config, header)) {
        return std::min(header.size, sizeof(HcclCommConfig));
    }
    return offsetof(HcclCommConfig, hccl_use_net_layer);
}

std::set<u32> ResolveParsedNetLayerConfig(const NetLayerConfig &config, const std::set<u32> &availableLayers)
{
    if (availableLayers.empty()) {
        THROW<InvalidParamsException>("[NetLayerConfig] available layer set is empty.");
    }
    if (config.mode == NetLayerConfigMode::UNCONFIGURED) {
        return availableLayers;
    }
    for (u32 layer : config.layers) {
        if (availableLayers.count(layer) == 0) {
            THROW<InvalidParamsException>(StringFormat(
                "[NetLayerConfig] requested layer[%u] is not available, available[%s].", layer,
                NetLayersToString(availableLayers).c_str()));
        }
    }

    std::set<u32> selectedLayers;
    if (config.mode == NetLayerConfigMode::INCLUDE) {
        selectedLayers = config.layers;
    } else {
        std::set_difference(availableLayers.begin(), availableLayers.end(), config.layers.begin(), config.layers.end(),
            std::inserter(selectedLayers, selectedLayers.begin()));
    }
    if (selectedLayers.empty()) {
        THROW<InvalidParamsException>(StringFormat(
            "[NetLayerConfig] expression[%s] produces an empty layer set.", NetLayerConfigToString(config).c_str()));
    }
    return selectedLayers;
}
} // namespace

std::string NetLayerConfigSourceToString(NetLayerConfigSource source)
{
    switch (source) {
        case NetLayerConfigSource::ENV:
            return "ENV";
        case NetLayerConfigSource::COMM_CONFIG:
            return "COMM_CONFIG";
        case NetLayerConfigSource::INHERITED:
            return "INHERITED";
        default:
            return "UNCONFIGURED";
    }
}

NetLayerSelection ResolveNetLayerSelection(const std::string &commConfigExpression,
    const std::string &envExpression, const std::set<u32> &availableLayers)
{
    const NetLayerConfig commConfig = ParseNetLayerConfig(commConfigExpression);
    if (commConfig.mode != NetLayerConfigMode::UNCONFIGURED) {
        return ResolveNetLayerSelection(commConfigExpression, NetLayerConfig{}, availableLayers);
    }

    const std::string normalizedEnvExpression = envExpression == "EmptyString" ? "" : envExpression;
    return ResolveNetLayerSelection(
        commConfigExpression, ParseNetLayerConfig(normalizedEnvExpression), availableLayers);
}

NetLayerSelection ResolveNetLayerSelection(const std::string &commConfigExpression,
    const NetLayerConfig &envConfig, const std::set<u32> &availableLayers)
{
    if (availableLayers.empty()) {
        THROW<InvalidParamsException>("[NetLayerConfig] no available layer can be selected.");
    }

    NetLayerConfig commConfig = ParseNetLayerConfig(commConfigExpression);
    if (commConfig.mode != NetLayerConfigMode::UNCONFIGURED) {
        return {NetLayerConfigSource::COMM_CONFIG, NetLayerConfigToString(commConfig),
            ResolveParsedNetLayerConfig(commConfig, availableLayers)};
    }

    if (envConfig.mode != NetLayerConfigMode::UNCONFIGURED) {
        return {NetLayerConfigSource::ENV, NetLayerConfigToString(envConfig),
            ResolveParsedNetLayerConfig(envConfig, availableLayers)};
    }
    return {NetLayerConfigSource::UNCONFIGURED, "", availableLayers};
}

std::set<u32> GetRankTableNetLayers(const RankTableInfo &rankTable)
{
    if (rankTable.ranks.empty()) {
        THROW<InvalidParamsException>("[NetLayerConfig] rankTable has no rank.");
    }

    std::set<u32> availableLayers;
    for (const NewRankInfo &rankInfo : rankTable.ranks) {
        std::set<u32> rankLayers;
        for (const RankLevelInfo &levelInfo : rankInfo.rankLevelInfos) {
            if (levelInfo.netLayer >= MAX_NET_LAYER || !rankLayers.insert(levelInfo.netLayer).second) {
                THROW<InvalidParamsException>(StringFormat(
                    "[NetLayerConfig] rank[%u] contains invalid or duplicated layer[%u].",
                    rankInfo.rankId, levelInfo.netLayer));
            }
            availableLayers.insert(levelInfo.netLayer);
        }
    }
    if (availableLayers.empty()) {
        THROW<InvalidParamsException>("[NetLayerConfig] rankTable has no available layer.");
    }
    return availableLayers;
}
RankTableInfo FilterRankTableByNetLayers(const RankTableInfo &rankTable, const std::set<u32> &selectedLayers)
{
    if (selectedLayers.empty()) {
        THROW<InvalidParamsException>("[NetLayerConfig] selected layer set is empty.");
    }
    std::set<u32> availableLayers = GetRankTableNetLayers(rankTable);
    for (u32 layer : selectedLayers) {
        if (availableLayers.count(layer) == 0) {
            THROW<InvalidParamsException>(StringFormat(
                "[NetLayerConfig] selected layer[%u] is not in rankTable layers[%s].", layer,
                NetLayersToString(availableLayers).c_str()));
        }
    }

    RankTableInfo filteredRankTable = rankTable;
    for (NewRankInfo &rankInfo : filteredRankTable.ranks) {
        auto &levelInfos = rankInfo.rankLevelInfos;
        levelInfos.erase(
            std::remove_if(levelInfos.begin(), levelInfos.end(), [&selectedLayers](const RankLevelInfo &info) {
                return selectedLayers.count(info.netLayer) == 0;
            }),
            levelInfos.end());
    }
    return filteredRankTable;
}

std::string GetHcclCommConfigNetLayer(const HcclCommConfig &config)
{
    HcclCommConfigInfoHeader header{};
    constexpr size_t fieldOffset = offsetof(HcclCommConfig, hccl_use_net_layer);
    constexpr size_t fieldEnd = fieldOffset + sizeof(config.hccl_use_net_layer);
    if (!GetCommConfigHeader(config, header) || header.version < 11 || header.size < fieldEnd) {
        return "";
    }

    const char *begin = reinterpret_cast<const char *>(&config) + fieldOffset;
    const char *end = std::find(begin, begin + sizeof(config.hccl_use_net_layer), '\0');
    if (end == begin + sizeof(config.hccl_use_net_layer)) {
        THROW<InvalidParamsException>("[NetLayerConfig] hccl_use_net_layer is not null-terminated.");
    }
    return std::string(begin, end);
}

void SetHcclCommConfigNetLayer(HcclCommConfig &config, const std::string &expression)
{
    if (expression.size() >= sizeof(config.hccl_use_net_layer)) {
        THROW<InvalidParamsException>(StringFormat(
            "[NetLayerConfig] expression length[%zu] exceeds hccl_use_net_layer capacity[%zu].", expression.size(),
            sizeof(config.hccl_use_net_layer) - 1));
    }
    if (memset_s(config.hccl_use_net_layer, sizeof(config.hccl_use_net_layer), 0,
        sizeof(config.hccl_use_net_layer)) != EOK ||
        memcpy_s(config.hccl_use_net_layer, sizeof(config.hccl_use_net_layer), expression.data(),
        expression.size()) != EOK) {
        THROW<InternalException>("[NetLayerConfig] failed to set hccl_use_net_layer.");
    }
}

HcclCommConfig NormalizeHcclCommConfig(const HcclCommConfig *config)
{
    HcclCommConfig normalized{};
    HcclCommConfigInit(&normalized);
    if (config == nullptr) {
        return normalized;
    }

    const std::string expression = GetHcclCommConfigNetLayer(*config);
    size_t readableSize = GetCommConfigReadableSize(*config);
    HcclCommConfig defaults = normalized;
    if (memcpy_s(&normalized, sizeof(normalized), config, readableSize) != EOK ||
        memcpy_s(normalized.reserved, sizeof(normalized.reserved), defaults.reserved,
        sizeof(defaults.reserved)) != EOK) {
        THROW<InternalException>("[NetLayerConfig] failed to normalize HcclCommConfig.");
    }
    SetHcclCommConfigNetLayer(normalized, expression);
    return normalized;
}
unique_ptr<RankGraph> RankGraphBuilder::Build(const string &ranktableM, const string &topoPath, RankId myRank)
{
    PhyTopoBuilder::GetInstance().Build(topoPath);
    topoInfo_ = PhyTopoBuilder::GetInstance().GetTopoInfo();

    JsonParser    rankTableParser;
    RankTableInfo rankTableInfo;
    rankTableParser.ParseString(ranktableM, rankTableInfo);
    rankTable_ = make_unique<RankTableInfo>(rankTableInfo);

    this->myRank_ = myRank;
    BuildRankGraph();

    HCCL_INFO("[RankGraphBuilder] Build VirtualTopo success!");
    rankGraph_->Dump();
    return std::move(rankGraph_);
}

unique_ptr<RankGraph> RankGraphBuilder::Build(const RankTableInfo &ranktable, const string &topoPath, RankId myRank)
{
    PhyTopoBuilder::GetInstance().Build(topoPath);
    topoInfo_  = PhyTopoBuilder::GetInstance().GetTopoInfo();
    rankTable_ = make_unique<RankTableInfo>(ranktable);

    myRank_ = myRank;
    BuildRankGraph();

    HCCL_INFO("[RankGraphBuilder] Build VirtualTopo success!");
    rankGraph_->Dump();
    return std::move(rankGraph_);
}

unique_ptr<RankGraph> RankGraphBuilder::Build(const string &ranktableM, const string &topoPath, RankId myRank,
                                              const set<u32> &selectedLayers)
{
    JsonParser rankTableParser;
    RankTableInfo rankTableInfo;
    rankTableParser.ParseString(ranktableM, rankTableInfo);
    return Build(rankTableInfo, topoPath, myRank, selectedLayers);
}

unique_ptr<RankGraph> RankGraphBuilder::Build(const RankTableInfo &ranktable, const string &topoPath, RankId myRank,
                                              const set<u32> &selectedLayers)
{
    RankTableInfo filteredRankTable = FilterRankTableByNetLayers(ranktable, selectedLayers);
    return Build(filteredRankTable, topoPath, myRank);
}
const RankLevelInfo &RankGraphBuilder::GetRankLevelInfoByNetLayer(const NewRankInfo &rankInfo, u32 netLayer) const
{
    auto it = std::find_if(rankInfo.rankLevelInfos.begin(), rankInfo.rankLevelInfos.end(),
        [netLayer](const RankLevelInfo &levelInfo) {
            return levelInfo.netLayer == netLayer;
        });
    if (it == rankInfo.rankLevelInfos.end()) {
        THROW<InvalidParamsException>(StringFormat(
            "[RankGraphBuilder][GetRankLevelInfoByNetLayer] rankId[%u] netLayer[%u] does not exist in ranktable.",
            rankInfo.rankId, netLayer));
    }
    return *it;
}

const NewRankInfo &RankGraphBuilder::GetRankInfo(RankId rankId) const
{
    auto it = rankInfos_.find(rankId);
    if (it == rankInfos_.end() || it->second == nullptr) {
        THROW<InvalidParamsException>(StringFormat(
            "[RankGraphBuilder][GetRankInfo] rankId[%u] does not exist in ranktable.", rankId));
    }
    return *(it->second);
}

std::vector<shared_ptr<PhyTopo::Link>> GetPeer2NetPhyLinks(LocalId localId)
{
    const shared_ptr<Graph<PhyTopo::Node, PhyTopo::Link>> phyGraph = PhyTopo::GetInstance()->GetTopoGraph();
    if (phyGraph == nullptr) {
        THROW<InvalidParamsException>(
            StringFormat("[RankGraphBuilder][GetPhyLink] physical topo graph is null for localId[%d].", localId));
    }
    std::vector<shared_ptr<PhyTopo::Link>> links;
    phyGraph->TraverseEdge(PhyTopo::Peer::GetId(localId), [&](shared_ptr<PhyTopo::Link> link) {
        if (link != nullptr && link->GetType() == LinkType::PEER2NET) {
            links.push_back(link);
        }
    });

    if (links.empty()) {
        THROW<InvalidParamsException>(
            StringFormat("[RankGraphBuilder][GetPhyLink] SourceNode localId[%d] edge does not exist.", localId));
    }
    return links;
}

void RankGraphBuilder::AddPeer2NetLink(const u32 netLayer,  const string &netInstId, RankId rankId, const AddressInfo &addrInfo,
                                      const shared_ptr<NetInstance::Fabric> &fabNode, const vector<shared_ptr<PhyTopo::Link>> &links)
{
    for (shared_ptr<PhyTopo::Link> link : links) {
        if (link->GetSourceIFace() == nullptr) {
            continue;
        }
        std::set<std::string> ports = link->GetSourceIFace()->GetPorts();
        std::set<std::string> rankGraphPorts;
        std::set_intersection(ports.begin(), ports.end(), addrInfo.ports.begin(), addrInfo.ports.end(), 
            std::inserter(rankGraphPorts, rankGraphPorts.begin()));
        
        if (rankGraphPorts.empty()) {
            // 该地址在topo里没有对应边
            continue;
        }
        // 获取topoInstId topoType
        u32 topoInstId = link->GetTopoInstId();
        auto  topoType = link->GetTopoType();

        // 构造 RankGraph 的 PeerIface
        shared_ptr<NetInstance::ConnInterface> peerIface = make_shared<NetInstance::ConnInterface>(
            addrInfo.addr, rankGraphPorts, link->GetSourceIFace()->GetPos(), LinkType::PEER2NET, link->GetLinkProtocols(), topoType, topoInstId);
        // 获取 rankId 对应 PeerNode
        shared_ptr<NetInstance::Peer> peerNode = peers_.at(rankId);
        peerNode->AddConnInterface(netLayer, peerIface);

        // 构造 peer2netLink 和 net2peerLink 两条link
        shared_ptr<NetInstance::Link> peer2netLink =
            make_shared<NetInstance::Link>(peerNode, fabNode, peerIface, nullptr, LinkType::PEER2NET,
                                           link->GetLinkProtocols(), LinkDirection::BOTH, 2);
        shared_ptr<NetInstance::Link> net2peerLink =
            make_shared<NetInstance::Link>(fabNode, peerNode, nullptr, peerIface, LinkType::PEER2NET,
                                           link->GetLinkProtocols(), LinkDirection::BOTH, 2);

        // 插入 link
        tempNetInsts_[netLayer][netInstId]->AddLink(peer2netLink);
        tempNetInsts_[netLayer][netInstId]->AddLink(net2peerLink);

        // 将rank插入到当前netInstance对应的topoInstance中
        tempNetInsts_[netLayer][netInstId]->UpdateTopoInst(topoInstId, topoType, rankId);

        // 只打印当前卡的rank_id和eid对应关系
        if (rankId == myRank_) {
            HCCL_RUN_INFO("[RankGraphBuilder][AddPeer2NetLink] Add Peer2NetLink Net2PeerLink success. level[%u] "
                       "netInstId[%s] rankId[%u] planeId[%s] AddrStr[%s],topoInstId[%u],topoType[%u]",
                netLayer,  netInstId.c_str(), rankId, fabNode->GetPlaneId().c_str(), addrInfo.addr.Describe().c_str(),
                topoInstId, topoType);
        }
    }
}

void RankGraphBuilder::AddFabricInfo(u32 netLayer)
{
    auto netInst = rankGraph_->GetNetInstanceByRankId(netLayer, myRank_);
    if (netInst == nullptr) {
        THROW<NullPtrException>(StringFormat("[RankGraphBuilder][AddFabricInfo] rankGraph->GetNetInstanceByRankId is nullptr"));
    } 

    if (netInst->GetNetType() != NetType::CLOS) {
        THROW<NotSupportException>(StringFormat("[RankGraphBuilder][AddFabricInfo] NetInstance is not CLOS, not support add fabric."));
    }
    set<RankId> inRanks = netInst->GetRankIds();
    string      netInstId = netInst->GetNetInstId();
    const auto &myLevelInfo = GetRankLevelInfoByNetLayer(GetRankInfo(myRank_), netLayer);
    // 根据planeId确认Fabric个数，每个fabricId对应一个planeId
    std::map<PlaneId, FabricId> planeId2Node = GetFabricsFromAddrInfo(myLevelInfo.rankAddrs);

    if (planeId2Node.size() == 0) {
        HCCL_WARNING("[RankGraphBuilder][AddFabricInfo] current rankId[%d] netLayer[%u] group no net plane", myRank_, netLayer);
        return;
    }
    vector<shared_ptr<NetInstance::Fabric>> fabNodes(planeId2Node.size(), nullptr);

    // 遍历每一个rankId，每个rankId都增加 peer2net 和 net2peer 两条链路
    for (RankId srcRankId : inRanks) {
        const auto &srcLevelInfo = GetRankLevelInfoByNetLayer(GetRankInfo(srcRankId), netLayer);
        const vector<AddressInfo> &addrs = srcLevelInfo.rankAddrs;
        // rankId对应的物理逻辑localId
        LocalId localId  = rankGraph_->GetLocalId(srcRankId);
        // 从物理拓扑图中找出 localId 的所有 peer2Net 边。
        std::vector<shared_ptr<PhyTopo::Link>> links = GetPeer2NetPhyLinks(localId);
        // 遍历ranktable中的addr，有几个addr就有几条peer2net的边
        for (AddressInfo addrInfo: addrs) {
            if (addrInfo.addr == IpAddress()) {
                continue;
            }

            if (planeId2Node.count(addrInfo.planeId) == 0) {
                continue;
            }
            FabricId fabId = planeId2Node[addrInfo.planeId];
            // 若 fabNodes[fabId] 不存在则创建 如果存在则获取fabNode
            shared_ptr<NetInstance::Fabric> fabNode;
            if (fabNodes[fabId] == nullptr) {
                fabNode = make_shared<NetInstance::Fabric>(fabId, addrInfo.planeId);
                tempNetInsts_[netLayer][netInstId]->AddNode(fabNode);
                fabNodes[fabId] = fabNode;
            } else {
                fabNode = fabNodes[fabId];
            }
            // 插入peer和fabric的peer2net和net2peer两条link
            AddPeer2NetLink(netLayer, netInstId, srcRankId, addrInfo, fabNode, links);
        }
    }

    HCCL_DEBUG("[RankGraphBuilder][AddFabricInfo] netLayer [%u] netInstId[%s] Add Fabric Info success!", netLayer,
               netInstId.c_str());
}

void RankGraphBuilder::AddTopoDescFabricLinks(u32 netLayer, const std::string &netInstId, RankId rankId,
    NetInstance *topoDescNetInstance, const std::shared_ptr<PhyTopo::Link> &link,
    std::map<u32, std::shared_ptr<NetInstance::Fabric>> &fabNodes, u32 localDeviceId)
{
    const u32 topoInstId = link->GetTopoInstId();
    const TopoType topoType = link->GetTopoType();
    auto fabricIter = fabNodes.find(topoInstId);
    if (fabricIter == fabNodes.end()) {
        auto fabric = std::make_shared<NetInstance::Fabric>(topoInstId);
        topoDescNetInstance->AddNode(fabric);
        fabricIter = fabNodes.emplace(topoInstId, fabric).first;
        HCCL_INFO("[RankGraphBuilder][AddTopoDescFabricInfo] Created new Fabric node for topoInstId: %u",
                  topoInstId);
    }

    auto peerNode = peers_.at(rankId);
    const auto &levelInfo = GetRankLevelInfoByNetLayer(GetRankInfo(rankId), netLayer);
    auto peerIfaces = ConstructConnIFromPhyTopoConnIAndPortMap(
        link->GetSourceIFace(), levelInfo.portAddrMap, topoType, topoInstId, localDeviceId);
    for (const auto &iface : peerIfaces) {
        peerNode->AddConnInterface(netLayer, iface);
    }

    for (const auto &iface : peerIfaces) {
        auto peer2netLink = std::make_shared<NetInstance::Link>(
            peerNode, fabricIter->second, iface, nullptr, LinkType::PEER2NET, link->GetLinkProtocols(),
            LinkDirection::BOTH, 2);
        auto net2peerLink = std::make_shared<NetInstance::Link>(
            fabricIter->second, peerNode, nullptr, iface, LinkType::PEER2NET, link->GetLinkProtocols(),
            LinkDirection::BOTH, 2);
        tempNetInsts_[netLayer][netInstId]->AddLink(peer2netLink);
        tempNetInsts_[netLayer][netInstId]->AddLink(net2peerLink);
        tempNetInsts_[netLayer][netInstId]->UpdateTopoInst(topoInstId, topoType, rankId);
        HCCL_RUN_INFO(
            "[RankGraphBuilder][AddTopoDescFabricInfo] netLayer[%u] rankId[%u] netInstId[%s] Add Fabric Info "
            "success!",
            netLayer, rankId, netInstId.c_str());
    }
}

void RankGraphBuilder::AddTopoDescFabricInfo(u32 netLayer)
{
    // 1. 获取物理拓扑图
    auto phyTopoGraph = PhyTopo::GetInstance()->GetTopoGraph();
    if (phyTopoGraph == nullptr) {
        THROW<NullPtrException>(StringFormat("[RankGraphBuilder][AddTopoDescFabricInfo] phyTopoGraph is nullptr"));
    }
    HCCL_INFO("[RankGraphBuilder][AddTopoDescFabricInfo] Successfully retrieved phyTopoGraph");

    // 2. 获取当前 NetInstance
    NetInstance *topoDescNetInstance = rankGraph_->GetNetInstanceByRankId(netLayer, myRank_);
    if (topoDescNetInstance == nullptr) {
        THROW<NullPtrException>(
            StringFormat("[RankGraphBuilder][AddTopoDescFabricInfo] rankGraph->GetNetInstanceByRankId is nullptr"));
    }
    std::string netInstId = topoDescNetInstance->GetNetInstId();
    std::set<RankId> rankIds = topoDescNetInstance->GetRankIds();

    // 存储所有fabric节点，key为topoInstId
    std::map<u32, std::shared_ptr<NetInstance::Fabric>> fabNodes;

    auto peer = rankGraph_->GetPeer(rankGraph_->GetMyRank());
    auto localDeviceId = peer->GetDeviceId();

    // 3. 遍历所有rank节点，根据topoInstId创建fabric节点
    for (RankId rankId : rankIds) {
        LocalId localId = rankGraph_->GetLocalId(rankId);
        auto peer2netEdges = phyTopoGraph->GetEdges(localId, PhyTopo::Fabric::GetId());

        HCCL_RUN_INFO(
            "[RankGraphBuilder][AddTopoDescFabricInfo] Processing rank %d (localId: %u), found %zu peer2net edges",
            rankId, localId, peer2netEdges.size());

        for (const auto& link : peer2netEdges) {
            AddTopoDescFabricLinks(
                netLayer, netInstId, rankId, topoDescNetInstance, link, fabNodes, localDeviceId);
        }
    }
    HCCL_INFO("[RankGraphBuilder][AddTopoDescFabricInfo] Successfully completed fabric link construction");
}

std::map<PlaneId, FabricId> GetFabricsFromAddrInfo(const std::vector<AddressInfo>& rankAddrs)
{
    std::map<PlaneId, FabricId> planeId2FabricId;
    for (const auto& addrInfo : rankAddrs) {
        if (planeId2FabricId.count(addrInfo.planeId) == 0) {
            FabricId fabId = planeId2FabricId.size();
            planeId2FabricId[addrInfo.planeId] = fabId;
        }
    }
    return planeId2FabricId;
}

void RankGraphBuilder::AddRankToGraph(const NewRankInfo &rankInfo, bool hasLayer0)
{
    if (hasLayer0) {
        updaterFor64Plus1_.SaveReplaceInfo(rankInfo);
    }
    const RankId rankId = rankInfo.rankId;
    if (!rankInfos_.emplace(rankId, &rankInfo).second) {
        THROW<InvalidParamsException>(StringFormat(
            "[RankGraphBuilder][BuildFromRankTable] duplicated rankId[%u] in ranktable.", rankId));
    }

    auto peer = make_shared<NetInstance::Peer>(
        rankId, rankInfo.localId, rankInfo.replacedLocalId, rankInfo.deviceId, rankInfo.devicePort, rankInfo.hostPort);
    rankGraph_->AddPeer(peer);
    peers_.emplace(rankId, peer);
    for (const auto &levelInfo : rankInfo.rankLevelInfos) {
        auto curNetInstance = GetOrCreateNetInstance(levelInfo.netLayer, levelInfo.netInstId, levelInfo.netType,
            tempNetInsts_, rankGraph_.get());
        if (curNetInstance == nullptr) {
            continue;
        }
        curNetInstance->AddRankId(rankId);
        curNetInstance->AddNode(peer);
        peer->AddNetInstance(curNetInstance);
        if (levelInfo.netLayer == 0) {
            peer->SetPortPortAddrMapLayer0(levelInfo.portAddrMap);
        }
        HCCL_DEBUG("[RankGraphBuilder][BuildFromRankTable] rankLevelInfo : rankId[%d] level[%u] "
                   "netInstId[%s] fabricType[%s].",
                   rankId, levelInfo.netLayer, levelInfo.netInstId.c_str(),
                   levelInfo.netType.Describe().c_str());
    }
}

void RankGraphBuilder::AddFabricsForMyRank(const std::set<u32> &myLevels)
{
    HCCL_DEBUG("myRank netType: level size %u", myLevels.size());
    for (u32 level : myLevels) {
        NetInstance *netInstance = rankGraph_->GetNetInstanceByRankId(level, myRank_);
        if (netInstance->GetNetType() == NetType::TOPO_FILE_DESC) {
            AddTopoDescFabricInfo(level);
        } else {
            AddFabricInfo(level);
        }
    }
}

// 根据ranktable构造添加peers和NetInstances, NetInstance添加nodes和links(peer2net)
// 1. 创建NetInstance ( 每个NetInstance 添加 Rank， Node， Link)；
// 2. RankGraph中添加NetInstance， Peer， Fabric，
void RankGraphBuilder::BuildFromRankTable()
{
    rankInfos_.clear();
    const std::set<u32> selectedLayers = GetRankTableNetLayers(*rankTable_);
    const bool hasLayer0 = selectedLayers.count(0) != 0;
    // 保存NetInstance指针以便后续执行Add操作
    tempNetInsts_.resize(MAX_NET_LAYER);   //为了方便修改RankGraph的NetInstance，共享指针。

    // 遍历rankTable每一个rank, virtualTopo添加Peers
    for (const auto &rankInfo : rankTable_->ranks) {
        AddRankToGraph(rankInfo, hasLayer0);
    }

    // 对 myrank 所在每个level的NetInstance 添加 Fabrics 和 links(peer2net)
    set<u32> myLevels = rankGraph_->GetLevels(myRank_);
    if (myLevels.empty()) {
        THROW<InvalidParamsException>(StringFormat(
            "[RankGraphBuilder][BuildFromRankTable] rankId[%u] has no selected net layer.", myRank_));
    }
    AddFabricsForMyRank(myLevels);

    // layer 0 表示 inner group；没有 layer 0 时不初始化 innerRanks。
    if (myLevels.count(0) != 0) {
        rankGraph_->InitInnerRanks();
    }

    HCCL_DEBUG("[RankGraphBuilder][BuildFromRankTable] Build VirtualTopo from RankTable success!");
}

void RankGraphBuilder::SetEndpointDesc()
{
    std::shared_ptr<NetInstance::Peer> peer = peers_[myRank_];
    CHK_PRT_THROW(peer == nullptr, HCCL_ERROR("[RankGraphBuilder::%s] fail", __func__), NullPtrException, "peer is null" );
    // 获取 peer 的 Iface
    std::set<u32> layers = peer->GetLevels();
    for (const auto& layer : layers) {
        auto ifacesVec = peer->GetIfacesByLayer(layer);
        for (const auto& iface : ifacesVec) {
            const auto& protocols = iface->GetLinkProtocols();
            for (const auto& protocol : protocols) {
                EndpointDesc desc{};

                HcclResult ret = GetCommAddr(desc.commAddr, iface->GetAddr());
                CHK_PRT_THROW(ret != HCCL_SUCCESS, HCCL_ERROR("[RankGraphBuilder::%s] fail", __func__), InternalException, "GetCommAddr fail" );

                desc.protocol = LinkProtocolToCommProtocol(protocol);
                desc.loc.locType = AddrPositionToEndpointLoc(iface->GetPos());

                HCCL_INFO("[RankGraphBuilder::SetEndpointDesc] local type[%d] protocol[%d]",
                          desc.loc.locType, desc.protocol);

                peer->SetEndpointToIface(desc.commAddr, desc.protocol, iface);
            }
        }
    }
}

std::shared_ptr<NetInstance> RankGraphBuilder::GetNetInstance(const RankLevelInfo &levelInfo){
    auto it = tempNetInsts_[levelInfo.netLayer].find(levelInfo.netInstId);
    if (it == tempNetInsts_[levelInfo.netLayer].end()) {
        return nullptr;
    }
    // 若NetInstance存在, type不一致则报错
    NetType netType = it->second->GetNetType();
    if (netType != levelInfo.netType) {
        HCCL_WARNING("[CreateNetInstance]FabType [%s] and [%s] no match", netType.Describe().c_str(),
                        levelInfo.netType.Describe().c_str());
        return nullptr;
    }
    return it->second;
}

std::shared_ptr<NetInstance> RankGraphBuilder::CreateNetInstance(const RankLevelInfo &levelInfo)
{
    std::shared_ptr<NetInstance> netInst;
    if (levelInfo.netType == NetType::TOPO_FILE_DESC) {
        netInst = std::make_shared<InnerNetInstance>(levelInfo.netLayer, levelInfo.netInstId);
    } else if (levelInfo.netType == NetType::CLOS) {
        netInst = std::make_shared<ClosNetInstance>(levelInfo.netLayer, levelInfo.netInstId);
    } else {
        THROW<NotSupportException>(StringFormat("[RankGraphBuilder][CreateNetInstance] netType: %s is not support", levelInfo.netType));
    }
    return netInst;
}

bool RankGraphBuilder::GetPeer2PeerConnInterfaces(u32 netLayer, RankId srcRankId, RankId dstRankId,
    const std::shared_ptr<PhyTopo::Link> &phyLink, u32 localDeviceId,
    std::vector<std::shared_ptr<NetInstance::ConnInterface>> &sourceIfaces,
    std::vector<std::shared_ptr<NetInstance::ConnInterface>> &targetIfaces) const
{
    const auto &srcLevelInfo = GetRankLevelInfoByNetLayer(GetRankInfo(srcRankId), netLayer);
    const auto &dstLevelInfo = GetRankLevelInfoByNetLayer(GetRankInfo(dstRankId), netLayer);
    sourceIfaces = ConstructConnIFromPhyTopoConnIAndPortMap(
        phyLink->GetSourceIFace(), srcLevelInfo.portAddrMap, phyLink->GetTopoType(),
        phyLink->GetTopoInstId(), localDeviceId);
    targetIfaces = ConstructConnIFromPhyTopoConnIAndPortMap(
        phyLink->GetTargetIFace(), dstLevelInfo.portAddrMap, phyLink->GetTopoType(),
        phyLink->GetTopoInstId(), localDeviceId);
    return !sourceIfaces.empty() && !targetIfaces.empty();
}

void RankGraphBuilder::BuildPeer2PeerLinksForRanks(u32 netLayer, NetInstance *topoDescNetInstance,
    RankId srcRankId, RankId dstRankId,
    const std::shared_ptr<Graph<PhyTopo::Node, PhyTopo::Link>> &phyTopoGraph, u32 localDeviceId)
{
    const LocalId srcLocalId = rankGraph_->GetLocalId(srcRankId);
    const LocalId dstLocalId = rankGraph_->GetLocalId(dstRankId);
    if (srcLocalId == BACKUP_LOCAL_ID || dstLocalId == BACKUP_LOCAL_ID) {
        return;
    }

    auto srcPeer = peers_.at(srcRankId);
    auto dstPeer = peers_.at(dstRankId);
    const auto phyLinks = GetPeer2PeerPhyLinks(phyTopoGraph, srcLocalId, dstLocalId);
    for (const auto &phyLink : phyLinks) {
        std::vector<std::shared_ptr<NetInstance::ConnInterface>> sourceIfaces;
        std::vector<std::shared_ptr<NetInstance::ConnInterface>> targetIfaces;
        if (!GetPeer2PeerConnInterfaces(
            netLayer, srcRankId, dstRankId, phyLink, localDeviceId, sourceIfaces, targetIfaces)) {
            HCCL_WARNING("[RankGraphBuilder][BuildPeer2PeerLinks] no available interface, "
                         "netLayer[%u] srcRankId[%d] dstRankId[%d].",
                         netLayer, srcRankId, dstRankId);
            continue;
        }
        srcPeer->AddConnInterfaces(netLayer, sourceIfaces);
        dstPeer->AddConnInterfaces(netLayer, targetIfaces);
        auto links = ConstructLinks(srcPeer, dstPeer, sourceIfaces, targetIfaces, phyLink);
        for (const auto &link : links) {
            topoDescNetInstance->AddLink(link);
        }
    }
}

void RankGraphBuilder::BuildPeer2PeerLinksForLayer(u32 netLayer, NetInstance *topoDescNetInstance,
    const std::shared_ptr<Graph<PhyTopo::Node, PhyTopo::Link>> &phyTopoGraph, u32 localDeviceId)
{
    const std::set<RankId> rankIds = topoDescNetInstance->GetRankIds();
    for (RankId srcRankId : rankIds) {
        for (RankId dstRankId : rankIds) {
            if (srcRankId == dstRankId) {
                continue;
            }
            BuildPeer2PeerLinksForRanks(
                netLayer, topoDescNetInstance, srcRankId, dstRankId, phyTopoGraph, localDeviceId);
        }
    }
}

// 从phytopo和ranktable中读取数据共同构建peer2peer的边。
void RankGraphBuilder::BuildPeer2PeerLinks()
{
    auto phyTopoGraph = PhyTopo::GetInstance()->GetTopoGraph();
    if (phyTopoGraph == nullptr) {
        THROW<NullPtrException>(StringFormat("[RankGraphBuilder][BuildPeer2PeerLinks] phyTopoGraph is nullptr"));
    }

    auto peer = rankGraph_->GetPeer(rankGraph_->GetMyRank());
    auto localDeviceId = peer->GetDeviceId();
    for (u32 netLayer : rankGraph_->GetLevels(myRank_)) {
        NetInstance *topoDescNetInstance = rankGraph_->GetNetInstanceByRankId(netLayer, myRank_);
        if (topoDescNetInstance->GetNetType() != NetType::TOPO_FILE_DESC) {
            continue;
        }
        BuildPeer2PeerLinksForLayer(netLayer, topoDescNetInstance, phyTopoGraph, localDeviceId);
    }
}

void RankGraphBuilder::UpdateTopoInstForRanks(u32 netLayer, const std::string &netInstId, RankId srcRankId,
    RankId dstRankId, const std::shared_ptr<Graph<PhyTopo::Node, PhyTopo::Link>> &phyTopoGraph, u32 localDeviceId)
{
    const LocalId srcLocalId = rankGraph_->GetLocalId(srcRankId);
    const LocalId dstLocalId = rankGraph_->GetLocalId(dstRankId);
    if (srcLocalId == BACKUP_LOCAL_ID || dstLocalId == BACKUP_LOCAL_ID) {
        return;
    }

    const auto phyLinks = GetPeer2PeerPhyLinks(phyTopoGraph, srcLocalId, dstLocalId);
    for (const auto &phyLink : phyLinks) {
        std::vector<std::shared_ptr<NetInstance::ConnInterface>> sourceIfaces;
        std::vector<std::shared_ptr<NetInstance::ConnInterface>> targetIfaces;
        if (!GetPeer2PeerConnInterfaces(
            netLayer, srcRankId, dstRankId, phyLink, localDeviceId, sourceIfaces, targetIfaces)) {
            continue;
        }
        tempNetInsts_[netLayer][netInstId]->UpdateTopoInst(
            phyLink->GetTopoInstId(), phyLink->GetTopoType(), dstRankId);
    }
}

void RankGraphBuilder::UpdateTopoInstForLayer(u32 netLayer, NetInstance *topoDescNetInstance,
    const std::shared_ptr<Graph<PhyTopo::Node, PhyTopo::Link>> &phyTopoGraph, u32 localDeviceId)
{
    const std::string netInstId = topoDescNetInstance->GetNetInstId();
    const std::set<RankId> rankIds = topoDescNetInstance->GetRankIds();
    if (rankIds.size() == 1) {
        const RankId singleId = *rankIds.begin();
        tempNetInsts_[netLayer][netInstId]->UpdateTopoInst(0, TopoType::MESH_1D, singleId);
        return;
    }

    for (RankId srcRankId : rankIds) {
        for (RankId dstRankId : rankIds) {
            if (srcRankId == dstRankId || (srcRankId != myRank_ && dstRankId != myRank_)) {
                continue;
            }
            UpdateTopoInstForRanks(netLayer, netInstId, srcRankId, dstRankId, phyTopoGraph, localDeviceId);
        }
    }
}

void RankGraphBuilder::UpdateTopoInstForMyRankOnly()
{
    auto phyTopoGraph = PhyTopo::GetInstance()->GetTopoGraph();
    if (phyTopoGraph == nullptr) {
        THROW<NullPtrException>(StringFormat("[RankGraphBuilder][UpdateTopoInstForMyRankOnly] phyTopoGraph is nullptr"));
    }

    auto peer = rankGraph_->GetPeer(rankGraph_->GetMyRank());
    auto localDeviceId = peer->GetDeviceId();
    for (u32 netLayer : rankGraph_->GetLevels(myRank_)) {
        NetInstance *topoDescNetInstance = rankGraph_->GetNetInstanceByRankId(netLayer, myRank_);
        if (topoDescNetInstance->GetNetType() != NetType::TOPO_FILE_DESC) {
            continue;
        }
        UpdateTopoInstForLayer(netLayer, topoDescNetInstance, phyTopoGraph, localDeviceId);
    }
}

std::vector<std::shared_ptr<NetInstance::ConnInterface>> ConstructConnIFromPhyTopoConnIAndPortMap(
        std::shared_ptr<PhyTopo::ConnInterface> phyConnIFace, const std::map<std::string, std::vector<IpAddress>>& portAddrMap, 
        const TopoType topoType, const u32 topoInstId, u32 localDeviceId) {
    std::vector<std::shared_ptr<NetInstance::ConnInterface>> netConnIFaces;
    std::set<string> phyPorts = phyConnIFace->GetPorts();
    std::map<IpAddress, std::set<string>> addr2Ports;
    for (auto port: phyPorts) {
        if (*(phyConnIFace->GetLinkProtocols().begin()) == LinkProtocol::PCIE) {
            IpAddress tempIp;
            HrtRaSocketGetVnicIpInfos(localDeviceId, DeviceIdType::DEVICE_ID_TYPE_PHY_ID, localDeviceId, tempIp);
            auto it = addr2Ports.find(tempIp);
            if (it == addr2Ports.end()) {
                std::set<std::string> newPorts;
                newPorts.insert("d2h");
                addr2Ports[tempIp] = newPorts;
            } else {
                it->second.insert("d2h");
            }
        } else {
            auto itPort = portAddrMap.find(port);
            if (itPort == portAddrMap.end()) {
                HCCL_WARNING("[RankGraphBuilder][ConstructConnIFromPhyTopoConnIAndPortMap] topo use port [%s] not find addrs in ranktable.", port.c_str());
                continue;
            }
            for (auto addr : itPort->second) {
                auto it = addr2Ports.find(addr);
                if (it == addr2Ports.end()) {
                    std::set<std::string> newPorts;
                    newPorts.insert(port);
                    addr2Ports[addr] = newPorts;
                } else {
                    it->second.insert("8080");
                }
            }
        }
    }

    for (auto it = addr2Ports.begin(); it != addr2Ports.end(); ++it) {
        auto linkType = *(phyConnIFace->GetLinkProtocols().begin()) == LinkProtocol::PCIE ? LinkType::PEER2NET : LinkType::PEER2PEER;
        shared_ptr<NetInstance::ConnInterface> netConnIFace =
            make_shared<NetInstance::ConnInterface>(it->first, it->second, phyConnIFace->GetPos(), linkType,
                                                    phyConnIFace->GetLinkProtocols(), topoType, topoInstId);
        netConnIFaces.push_back(netConnIFace);
    }
    return netConnIFaces;
}

std::vector<shared_ptr<NetInstance::Link>> ConstructLinks(shared_ptr<NetInstance::Peer> srcPeer, shared_ptr<NetInstance::Peer> dstPeer,
        std::vector<std::shared_ptr<NetInstance::ConnInterface>> sourceIfaces,
        std::vector<std::shared_ptr<NetInstance::ConnInterface>> targetIfaces, shared_ptr<PhyTopo::Link> phyLink) 
{
    std::vector<shared_ptr<NetInstance::Link>> links;
    for (auto sourceIFace : sourceIfaces) {
        for (auto targetIFace : targetIfaces) {
            shared_ptr<NetInstance::Link> link = make_shared<NetInstance::Link>(srcPeer, dstPeer, sourceIFace, targetIFace,
                                                                          LinkType::PEER2PEER, phyLink->GetLinkProtocols());
            links.push_back(link);
        }
    }
    return links;
}

std::vector<std::shared_ptr<PhyTopo::Link>> GetPeer2PeerPhyLinks(std::shared_ptr<Graph<PhyTopo::Node, PhyTopo::Link>> phyTopoGraph, LocalId srcLocalId, LocalId dstLocalId)
{
    std::vector<shared_ptr<PhyTopo::Link>> links;
    if (!phyTopoGraph->HasNode(srcLocalId) || !phyTopoGraph->HasNode(dstLocalId)) {
        HCCL_WARNING("[RankGraphBuilder][BuildFromPhytopo] srcLocalId[%u] dstLocalId[%u] not exist in phyTopoGraph.",
            srcLocalId,
            dstLocalId);
        return links;
    }
    // 得到phyTopoGraph对应的NodeId
    NodeId srcNodeId = PhyTopo::Peer::GetId(srcLocalId);
    NodeId dstNodeId = PhyTopo::Peer::GetId(dstLocalId);

    phyTopoGraph->TraverseEdge(srcNodeId, dstNodeId, [&](shared_ptr<PhyTopo::Link> link) {
        if (link != nullptr && link->GetType() == LinkType::PEER2PEER) {
            links.push_back(link);
        }
    });
    if (links.empty()) {
        HCCL_WARNING(
            "[RankGraphBuilder][GetPeer2PeerPhyLinks] srcLocalId[%u] dstLocalId[%u] edge does not exist.", srcLocalId, dstLocalId);
    }
    return links;
}

void RankGraphBuilder::CheckMyRankInRankTable() const
{
    if (myRank_ >= static_cast<s32>(rankTable_->rankCount)) {
        THROW<InvalidParamsException>(StringFormat("[RankGraphBuilder][CheckMyRankInRankTable]"
            "myRank[%d] is not in rankTable rankCount[%u].", myRank_, rankTable_->rankCount));
    }
}

void RankGraphBuilder::BuildRankGraph()
{
    // 创建VirtualTopo
    rankGraph_ = make_unique<RankGraph>(myRank_);

    // 校验myRank在rankTable中
    CheckMyRankInRankTable();

    // 根据ranktable构造添加peers和NetInstances, 每个NetInstance添加nodes和links(peer2net)
    BuildFromRankTable();

    // PEER2PEER 映射到实际的 TOPO_FILE_DESC 层，不要求该层为 layer 0。
    BuildPeer2PeerLinks();
    bool hasLayer0 = rankGraph_->HasRank(myRank_) && rankGraph_->GetLevels(myRank_).count(0) != 0;
    if (hasLayer0) {
        updaterFor64Plus1_.UpdateRankGraph(rankGraph_.get(), rankTable_.get());
    }
    UpdateTopoInstForMyRankOnly();
    if (hasLayer0) {
        DetourService::GetInstance().InsertDetourLinks(rankGraph_.get(), rankTable_.get());
    }

    // 设置endpoint
    SetEndpointDesc();

    // 构造完成
    rankGraph_->InitFinish();
}

std::unique_ptr<RankTableInfo> RankGraphBuilder::GetRankTableInfo()
{
    return move(rankTable_);
}

std::shared_ptr<TopoInfo> RankGraphBuilder::GetTopoInfo()
{
    return  topoInfo_;
}

unique_ptr<RankGraph> RankGraphBuilder::RecoverBuild(const RankTableInfo &rankTableInfo,const TopoInfo &topoInfo, RankId myRank)
{
    PhyTopoBuilder::GetInstance().RecoverBuild(topoInfo);

    rankTable_ = make_unique<RankTableInfo>(rankTableInfo);
    HCCL_INFO("[%s] RankTable[%s] RankTableInfo[%s]", __func__, rankTable_->Describe().c_str(),
              rankTableInfo.Describe().c_str());

    this->myRank_ = myRank;
    BuildRankGraph();

    HCCL_INFO("[RankGraphBuilder] Build VirtualTopo success!");
    rankGraph_->Dump();
    return std::move(rankGraph_);
}

} // namespace Hccl
