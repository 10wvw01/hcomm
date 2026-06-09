/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "topoinfo_ranktableParser_pub.h"

#include <map>
#include <vector>
#include <string>
#include <fstream>
#include <algorithm>
#include <unistd.h>
#include <chrono>
#include <iostream>
#include <arpa/inet.h>

#include "hccl_comm_pub.h"
#include "topoinfo_ranktableStandard.h"
#include "topoinfo_ranktableConcise.h"
#include "topoinfo_ranktableHeterog.h"
#include "config.h"
#include "adapter_error_manager_pub.h"
#include "json_utils.h"

using namespace std;
using namespace hccl;

HcclResult CheckAverageDev(u32 uDeviceNum, u32 uServerNum)
{
    (void)uDeviceNum;
    (void)uServerNum;
    return HCCL_E_NOT_SUPPORT;
}

TopoInfoRanktableParser::TopoInfoRanktableParser(const std::string &rankTableM, const std::string &identify)
    : rankTableFile_(rankTableM), identify_(identify), statusCompleted_(false),
      uniqueInfoCheckPool_(static_cast<u32>(JsonUniqueInfoType::UNIQUE_INFO_NUM)), devMap_()
{
}

TopoInfoRanktableParser::~TopoInfoRanktableParser()
{
}

HcclResult TopoInfoRanktableParser::ReadFile(const std::string &readFile)
{
    (void)readFile;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::LoadFile(const std::string &file)
{
    (void)file;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::LoadRankTableString(const std::string &string)
{
    (void)string;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::LoadConfigString(const std::string &string)
{
    (void)string;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::LoadString(const std::string &string)
{
    (void)string;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::GetClusterInfo(RankTable_t &clusterInfo)
{
    (void)clusterInfo;
    return HCCL_E_NOT_SUPPORT;
}
HcclResult TopoInfoRanktableParser::GetClusterInfo(hccl::HcclCommParams &params,
    hccl::RankTable_t &rankTable)
{
    (void)params;
    (void)rankTable;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::Init()
{
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::LoadFileInit(std::string &rankTableM)
{
    (void)rankTableM;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::SetIsInterSuperPodRetryEnable(bool isRetryEnable)
{
    (void)isRetryEnable;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::GetRanktableVersion(std::string &version)
{
    (void)version;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::RefreshStatus()
{
    return HCCL_E_NOT_SUPPORT;
}

bool TopoInfoRanktableParser::IsReady() const
{
    return this->statusCompleted_;
}

HcclResult TopoInfoRanktableParser::GetJsonProperty(const nlohmann::json &obj, const char *propName,
    std::string &propValue, bool optionalProp) const
{
    (void)obj;
    (void)optionalProp;
    (void)propName;
    (void)propValue;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::GetJsonProperty(const nlohmann::json &obj, const char *propName,
    nlohmann::json &propValue, bool optionalProp) const
{
    (void)obj;
    (void)optionalProp;
    (void)propName;
    (void)propValue;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::GetJsonArrayMemberProperty(const nlohmann::json &obj, const u32 index,
    const char *propName, std::string &propValue, bool optionalProp) const
{
    (void)index;
    (void)obj;
    (void)optionalProp;
    (void)propName;
    (void)propValue;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::GetJsonArrayMemberProperty(const nlohmann::json &obj, const u32 index,
    const char *propName, u32 &propValue, bool optionalProp)
{
    (void)index;
    (void)obj;
    (void)optionalProp;
    (void)propName;
    (void)propValue;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::GetJsonArrayMemberProperty(const nlohmann::json &obj, const u32 index,
    const char *propName, nlohmann::json &propValue, bool optionalProp) const
{
    (void)index;
    (void)obj;
    (void)optionalProp;
    (void)propName;
    (void)propValue;
    return HCCL_E_NOT_SUPPORT;
}

/* 依据检查类型进行入参内容检查，并将检查选项转为strType带出以便后续信息打印 */
HcclResult TopoInfoRanktableParser::CheckUniquePara(const JsonUniqueInfoType &type, const std::string &value,
    string &strType) const
{
    (void)strType;
    (void)type;
    (void)value;
    return HCCL_E_NOT_SUPPORT;
}

HcclResult TopoInfoRanktableParser::CheckUniqueAndInsertPool(const JsonUniqueInfoType &type,
    const std::string &value, const JsonCheckOpType &opType)
{
    (void)opType;
    (void)type;
    (void)value;
    return HCCL_E_NOT_SUPPORT;
}

void TopoInfoRanktableParser::GenerateServerIdx(const std::string &serverId, u32 &serverIdx)
{
    (void)serverId;
    (void)serverIdx;
    return;
}

void TopoInfoRanktableParser::GenerateSuperPodIdx(const std::string &superPodId, u32 &superPodIdx)
{
    (void)superPodId;
    (void)superPodIdx;
    return;
}

HcclResult TopoInfoRanktableParser::ConvertIpAddress(const std::string &ipStr, HcclIpAddress &ipAddr)
{
    (void)ipAddr;
    (void)ipStr;
    return HCCL_E_NOT_SUPPORT;
}
