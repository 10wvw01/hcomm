/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "rank_table_info.h"

#include <unordered_set>
#include <unordered_map>
#include <sstream>
#include <string>
#include "json_parser.h"
#include "invalid_params_exception.h"
#include "exception_util.h"
#include "adapter_error_manager_pub.h"

namespace Hccl {

void RankTableInfo::Check()
{
    HCCL_INFO("[RankTableInfo::%s] start checking rankTable, version[%s], rankCount[%u], ranks size[%u]",
              __func__, version.c_str(), rankCount, ranks.size());

    CheckVersionAndRankCount();

    std::unordered_set<u32> rankIdSet;
    std::unordered_set<u32> localIdSet;
    u32 recordedReplaceLocalId{UNDEFIEND_LOCAL_ID};
    CheckRankIds(rankIdSet, localIdSet, recordedReplaceLocalId);
    CheckRankIdContinuity(rankIdSet);
    CheckRankAddrConsistency();
    CheckReplacedLocalId(localIdSet, recordedReplaceLocalId);

    HCCL_INFO("[RankTableInfo::%s] rankTable check success, version[%s], rankCount[%u]",
              __func__, version.c_str(), rankCount);
}

void RankTableInfo::CheckVersionAndRankCount() const
{
    if (version != "2.0") {
        HCCL_ERROR("[RankTableInfo::%s] failed with version [%s] is not \"2.0\".", __func__ , version.c_str());
        RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
                            std::vector<std::string>({version, "version", "2.0"}));
        THROW<InvalidParamsException>(
            StringFormat("[RankTableInfo::%s] failed with version is not \"2.0\" in ranktable file.", __func__));
    }

    if (rankCount > MAX_RANKCOUNT) {
        HCCL_ERROR("[RankTableInfo::%s] failed with rankCount [%u] exceeds maximum limit of [%u].",
                   __func__, rankCount, MAX_RANKCOUNT);
        RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
                            std::vector<std::string>({std::to_string(rankCount), "rankCount", "lower than " + std::to_string(MAX_RANKCOUNT)}));
        THROW<InvalidParamsException>(StringFormat(
            "[RankTableInfo::%s] failed with rankCount [%u] exceeds maximum limit of [%u]",
            __func__, rankCount, MAX_RANKCOUNT));
    }

    if (rankCount == 0) {
        HCCL_ERROR("[RankTableInfo::%s] failed with rankCount is 0.", __func__);
        RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
                            std::vector<std::string>({std::to_string(rankCount), "rankCount", "should not be 0"}));
        THROW<InvalidParamsException>(StringFormat(
            "[RankTableInfo::%s] failed with rankCount [%u] exceeds minimum limit of [%u]",__func__, rankCount, 0));
    }

    if (rankCount != ranks.size()) {
        HCCL_ERROR("[RankTableInfo::%s] failed with rankCount [%u] is not equal to rank_list size [%u].",
                   __func__, rankCount, ranks.size());
        RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
                            std::vector<std::string>({std::to_string(rankCount), "rankCount","rankCount is equal to rankSize[" + std::to_string(ranks.size()) + "]"}));
        THROW<InvalidParamsException>(StringFormat("[RankTableInfo::%s] failed with rankCount is not equal "
                                                   "to rank_list size. version[%s], rankCount[%u], ranks.size[%u]",
                                                   __func__, version.c_str(), rankCount, ranks.size()));
    }
}

void RankTableInfo::CheckRankIds(std::unordered_set<u32> &rankIdSet, std::unordered_set<u32> &localIdSet,
                                 u32 &recordedReplaceLocalId) const
{
    for (const auto &rank : ranks) {
        if (static_cast<u32>(rank.rankId) >= rankCount) {
            HCCL_ERROR("[RankTableInfo::%s] rank_id [%d] is out of range [0, %u).",
                       __func__, rank.rankId, rankCount);
            RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
                            std::vector<std::string>({std::to_string(rank.rankId), "rankId", "[0," + std::to_string(rankCount) + ")"}));
            THROW<InvalidParamsException>(StringFormat("[Parse][ClusterInfo][RankTableInfo::%s] failed with rank_id is "
                                                       "out of range. version[%s], rankCount[%u], rank_id[%d]",
                                                       __func__, version.c_str(), rankCount, rank.rankId));
        }
        if (rankIdSet.count(rank.rankId) > 0) {
            HCCL_ERROR("[RankTableInfo::%s] rank_id [%d] is repeat.", __func__, rank.rankId);
            RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
                            std::vector<std::string>({std::to_string(rank.rankId), "rankId", "rank_id is not repeat."}));
            THROW<InvalidParamsException>(StringFormat("[Parse][ClusterInfo][RankTableInfo::%s] failed with rank_id is "
                                                       "repeat. version[%s], rankCount[%u], rank_id[%d]",
                                                       __func__, version.c_str(), rankCount, rank.rankId));
        }
        rankIdSet.insert(rank.rankId);

        if (rank.localId != BACKUP_LOCAL_ID && rank.localId != rank.replacedLocalId) {
            HCCL_ERROR("[RankTableInfo::Check] replacedLocalId [%u] is not equal to localId [%u].",
                       rank.replacedLocalId, rank.localId);
            RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
                            std::vector<std::string>({std::to_string(rank.replacedLocalId), "replacedLocalId", 
                                "replacedLocalId equal to locaId[" + std::to_string(rank.localId) + "]"}));
            THROW<InvalidParamsException>(StringFormat("[Parse][ClusterInfo][RankTableInfo::Check] "
            "failed with replacedLocalId[%u] not equal to localId[%u].", rank.replacedLocalId, rank.localId));
        } else if (rank.localId == BACKUP_LOCAL_ID) {
            if (recordedReplaceLocalId == UNDEFIEND_LOCAL_ID) {
                recordedReplaceLocalId = rank.replacedLocalId;
                HCCL_DEBUG("[RankTableInfo::Check] recorded replacedLocalId [%u] for backup rank [%d].",
                           recordedReplaceLocalId, rank.rankId);
            } else {
                HCCL_ERROR("[RankTableInfo::Check] multiple replaced rank is configured, "
                           "existing replacedLocalId [%u], new rankId [%d].",
                           recordedReplaceLocalId, rank.rankId);
                RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
                            std::vector<std::string>({"NA", "NA", "multiple replaced rank is configured."}));
                THROW<InvalidParamsException>(StringFormat("[Parse][ClusterInfo][RankTableInfo::Check] "
                                                           "multiple replaced rank is configured"));
            }
        } else {
            localIdSet.emplace(rank.localId);
        }
    }
}

void RankTableInfo::CheckRankIdContinuity(const std::unordered_set<u32> &rankIdSet) const
{
    for (u32 rankRange = 0; rankRange < rankCount; rankRange++) {
        if (rankIdSet.find(rankRange) == rankIdSet.end()) {
            HCCL_ERROR("[RankTableInfo::%s] rank_id [%u] is missing, rank_id should be continuous from 0 to %u.",
                       __func__, rankRange, rankCount - 1);
            RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
                            std::vector<std::string>({std::to_string(rankRange),"rankId", "rank_id is continuous."}));
            THROW<InvalidParamsException>(StringFormat("[Parse][ClusterInfo][RankTableInfo::%s] failed with rank_id is "
                                                       "not continuous. version[%s], rankCount[%u], rankRange[%d]",
                                                           __func__, version.c_str(), rankCount, rankRange));
        }
    }
}

void RankTableInfo::CheckRankAddrConsistency() const
{
    // verifyRankAddr[netLayer][netInstId] = rankAddrs.size()
    // All ranks sharing the same (netLayer, netInstId) must report the same rankAddrs size.
    HCCL_DEBUG("[RankTableInfo::%s] start checking rankAddrs size consistency across ranks.", __func__);
    std::vector<std::unordered_map<std::string, u32>> verifyRankAddr;
    for (const auto &rank : ranks) {
        for (const auto &levelInfo : rank.rankLevelInfos) {
            if (verifyRankAddr.size() <= levelInfo.netLayer) {
                verifyRankAddr.resize(levelInfo.netLayer + 1);
            }
            CheckAndInsert(levelInfo.netInstId, static_cast<u32>(levelInfo.rankAddrs.size()),
                           verifyRankAddr[levelInfo.netLayer]);
        }
    }
    HCCL_DEBUG("[RankTableInfo::%s] rankAddrs size consistency check passed.", __func__);
}

void RankTableInfo::CheckReplacedLocalId(const std::unordered_set<u32> &localIdSet,
                                         u32 recordedReplaceLocalId) const
{
    if (localIdSet.find(recordedReplaceLocalId) != localIdSet.end()) {
        HCCL_ERROR("[RankTableInfo::%s] replacedLocalId [%u] conflicts with an existing localId.",
                   __func__, recordedReplaceLocalId);
        RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
                            std::vector<std::string>({std::to_string(recordedReplaceLocalId), "recordedReplacedLocalId",
                                 "failed with configuring same local_id with replaced one simutaneously."}));
        THROW<InvalidParamsException>(StringFormat("[Parse][ClusterInfo][RankTableInfo::%s] failed with configuring "
                                                   "same local_id[%u] with replaced one simutaneously",
                                                    __func__, recordedReplaceLocalId));
    }
}

void RankTableInfo::Deserialize(const nlohmann::json &rankTableInfoJson, bool isCheck)
{
    HCCL_INFO("[RankTableInfo::%s] start deserializing rankTable, isCheck[%d].", __func__, static_cast<int>(isCheck));

    std::string msgVersion   = "error occurs when parser object of propName \"version\"";
    TRY_CATCH_THROW(InvalidParamsException, msgVersion, version = GetJsonProperty(rankTableInfoJson, "version"););
    std::string msgStatus    = "error occurs when parser object of propName \"status\"";

    std::string detourStr;
    std::string msgDetour   = "error occurs when parser object of propName \"detour\"";
    TRY_CATCH_THROW(InvalidParamsException, msgDetour, detourStr = GetJsonProperty(rankTableInfoJson, "detour", false););
    if (detourStr == "true") {
        detour = true;
    } else if (detourStr == "false" || detourStr == "") {
        detour = false;
    } else {
        HCCL_ERROR("[RankTableInfo::%s] invalid detour value [%s].", __func__, detourStr.c_str());
        THROW<InvalidParamsException>(StringFormat("Invalid detour value [%s]", detourStr.c_str()));
    }

    std::string msgRankcount = "error occurs when parser object of propName \"rank_count\"";
    TRY_CATCH_THROW(InvalidParamsException, msgRankcount, rankCount = GetJsonPropertyUInt(rankTableInfoJson, "rank_count"););

    nlohmann::json rankJsons;
    std::string    msgRanklist = "error occurs when parser object of propName \"rank_list\"";
    TRY_CATCH_THROW(InvalidParamsException, msgRanklist,
                         GetJsonPropertyList(rankTableInfoJson, "rank_list", rankJsons););
    for (auto &rankJson : rankJsons) {
        NewRankInfo rankInfo;
        rankInfo.Deserialize(rankJson);
        ranks.emplace_back(rankInfo);
    }
   
    HCCL_INFO("[RankTableInfo::%s] deserialize success, version[%s], rankCount[%u], ranks size[%u], detour[%d].",
              __func__, version.c_str(), rankCount, ranks.size(), static_cast<int>(detour));

    // check
    if (isCheck) {
        Check();
    }
}

void RankTableInfo::CheckAndInsert(const std::string &levelId, u32 rankAddrSize,
                                   std::unordered_map<std::string, u32> &idRankSizeMap) const
{
    auto it = idRankSizeMap.find(levelId);
    if (it != idRankSizeMap.end() && it->second != rankAddrSize) {
        HCCL_ERROR("[RankTableInfo::%s] failed with the size of rank_addrs with the same id is different. "
                   "levelId[%s], rankAddrSize[%u], existingSize[%u]",
                   __func__, levelId.c_str(), rankAddrSize, it->second);
        RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
                            std::vector<std::string>({std::to_string(rankAddrSize), "rankAddrSize",
                                std::to_string(it->second)}));
        THROW<InvalidParamsException>(StringFormat("[RankTableInfo::%s] failed with the size of "
                                                   "rank_addrs with the same id is different. leveId[%s],"
                                                   "rankAddrSize[%u]",
                                                   __func__, levelId.c_str(), rankAddrSize));
    }
    idRankSizeMap[levelId] = rankAddrSize;
}

std::string RankTableInfo::Describe() const
{
    return StringFormat("RankTableInfo[version=%s, rankCount=%u, ranks size=%d]", version.c_str(), rankCount,
                        ranks.size());
}

void RankTableInfo::Dump() const
{
    HCCL_DEBUG("RankTableInfo Dump:");
    HCCL_DEBUG("%s", Describe().c_str());
    HCCL_DEBUG("ranks:");
    for (const auto& rank : ranks) {
        HCCL_DEBUG("%s", rank.Describe().c_str());
        for (const auto& levelInfo : rank.rankLevelInfos) {
            HCCL_DEBUG("    %s", levelInfo.Describe().c_str());
        }
    }
}

RankTableInfo::RankTableInfo(BinaryStream& binaryStream){
    binaryStream >> version >> rankCount;
    size_t ranksSize = 0;
    binaryStream >> ranksSize;
    HCCL_INFO("[%s] version[%s] rankCount[%u] ranks size[%u]", __func__, version.c_str(), rankCount, ranksSize);
    for(u32 i = 0; i < ranksSize; i++){
        NewRankInfo rankInfo(binaryStream);
        ranks.emplace_back(rankInfo);
    }
    binaryStream>>detour;
}

void RankTableInfo::GetBinStream(bool isContainLocId, BinaryStream& binaryStream) const{
    if(ranks.size() == 0) {
        std::string msg = StringFormat("ranks size is zero.");
        THROW<InvalidParamsException>(msg);
    }
    HCCL_INFO("[%s] version[%s] rankCount[%u] ranks size[%u]", __func__, version.c_str(), rankCount, ranks.size());

    binaryStream << version  << rankCount;
    binaryStream << ranks.size();
    for(auto& it: ranks){
        it.GetBinStream(isContainLocId, binaryStream);
    }
    binaryStream<<detour;
}

vector<char> RankTableInfo::GetUniqueId(bool isContainLocId) const
{
    if(ranks.size() == 0) {
        std::string msg = StringFormat("ranks size is zero.");
        THROW<InvalidParamsException>(msg);
    }
    std::vector<char> result(0);

    BinaryStream binaryStream;
    binaryStream << version << rankCount;

    u32 ranksSize = ranks.size();
    binaryStream << ranksSize;
    for(auto& it: ranks) {
        it.GetBinStream(isContainLocId, binaryStream);
    }

    binaryStream.Dump(result);
    return result; 
}

void RankTableInfo::UpdateRankTable(const RankTableInfo &localRankInfo)
{
    // version
    if (detour) {
        CHK_PRT_THROW(localRankInfo.detour != true,
            HCCL_ERROR("[%s] detour cfg is not same with other ranks.", __func__),
            InvalidParamsException, 
            "updateRankTableInfo error");
    }
    detour = localRankInfo.detour; 
    if (rankCount == 0) {
        version = localRankInfo.version;
    } else {
        CHK_PRT_THROW(version != localRankInfo.version, 
            HCCL_ERROR("[%s] version[%s] error, local version[%s] .", __func__, version.c_str(), localRankInfo.version.c_str()), 
            InvalidParamsException, "updateRankTableInfo error");
    }

    // ranks size
    CHK_PRT_THROW(localRankInfo.ranks.size() == 0, HCCL_ERROR("[%s] ranks size is zero.", __func__), 
            InvalidParamsException, "updateRankTableInfo error");

    ranks.insert(ranks.end(), localRankInfo.ranks.begin(), localRankInfo.ranks.end());
    rankCount++;

    HCCL_INFO("[%s] success, current rankTableInfo[%s]", __func__, Describe().c_str());
}

std::unordered_map<u32, std::unordered_map<IpAddress, u32>> RankTableInfo::GetRankDeviceListenPortMap() 
{
    std::unordered_map<u32, std::unordered_map<IpAddress, u32>> ranklListenPortMap;
    for (auto &rankinfo : ranks) {
        std::unordered_map<IpAddress, u32> listenPortMap;
        for (auto &rankLevelInfo : rankinfo.rankLevelInfos) {
            for (auto &rankAddr : rankLevelInfo.rankAddrs) {
                listenPortMap.insert(std::make_pair(rankAddr.addr, rankAddr.socketPort_));
            }
        }
        listenPortMap.insert(std::make_pair(DEVICE_PORT_KEY_IPADDRESS, rankinfo.devicePort));
        ranklListenPortMap.insert(std::make_pair(rankinfo.rankId, listenPortMap));
    }
    return ranklListenPortMap;
}

} // namespace Hccl
