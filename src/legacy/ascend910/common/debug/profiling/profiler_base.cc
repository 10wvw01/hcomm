/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <sys/time.h> /* 获取时间 */

#include "profiler_base_pub.h"
#include "adapter_rts_common.h"
#include "coll_alg_utils.h"

using namespace hccl;
std::array<std::map<s32, StreamRecordInfo>, MAX_MODULE_DEVICE_NUM> ProfilerBase::streamRecordInfoMap_;
std::array<std::map<const std::string, const std::string>, MAX_MODULE_DEVICE_NUM> ProfilerBase::tagGroupMap_;
std::array<std::map<const std::string, const HcclWorkflowMode>, MAX_MODULE_DEVICE_NUM> ProfilerBase::tagModeMap_;
std::array<std::map<const std::string, GroupRankInfo>, MAX_MODULE_DEVICE_NUM> ProfilerBase::groupRankMap_;
std::array<std::map<const std::string, OpDataInfo>, MAX_MODULE_DEVICE_NUM> ProfilerBase::tagOpDataMap_;
std::array<std::map<const std::string, u32>, MAX_MODULE_DEVICE_NUM> ProfilerBase::groupIndexMap_;
std::array<std::map<const std::string, u32>, MAX_MODULE_DEVICE_NUM> ProfilerBase::aivGroupIndexMap_;
std::array<std::map<const std::string, u32>, MAX_MODULE_DEVICE_NUM> ProfilerBase::sendRecvGroupIndexMap_;
std::array<std::map<const std::string, std::string>, MAX_MODULE_DEVICE_NUM> ProfilerBase::groupUdiMap_;
std::array<std::mutex, MAX_MODULE_DEVICE_NUM> ProfilerBase::streamMutex_;
bool ProfilerBase::isSendRecv_[MAX_MODULE_DEVICE_NUM];
u32 ProfilerBase::index_[MAX_MODULE_DEVICE_NUM];

const std::array<uint32_t, HCCL_REDUCE_RESERVED> ProfilerBase::opString = {static_cast<u32>(OpDict::SUM),
    static_cast<u32>(OpDict::PROD), static_cast<u32>(OpDict::MAX), static_cast<u32>(OpDict::MIN)};

const std::array<uint32_t, HCCL_DATA_TYPE_RESERVED> ProfilerBase::dataTypeString = {
    static_cast<u32>(DataType::DINT8), static_cast<u32>(DataType::DINT16), static_cast<u32>(DataType::DINT32),
    static_cast<u32>(DataType::DFP16), static_cast<u32>(DataType::DFP32), static_cast<u32>(DataType::DINT64),
    static_cast<u32>(DataType::DUINT64)
};
// 16位浮点在CPU中找不到对应的数据类型, 故直接写立即数 : 2
const std::array<s32, HCCL_DATA_TYPE_RESERVED> ProfilerBase::sizeOf = { sizeof(s8),    sizeof(short), sizeof(s32), 2,
                                                                        sizeof(float), sizeof(s64),   sizeof(u64) };
ProfilerBase::ProfilerBase(u32 userDevId) : userDevId_(userDevId) {}

ProfilerBase::~ProfilerBase() {}

HcclResult ProfilerBase::AddStream(s32 streamID, const std::string &tag, s32 planeID, const AlgType &algType)
{
    s32 userDevId = -1;
    CHK_RET(hrtGetDevice(&userDevId));

    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_ERROR("[Add][Stream]userDevId_[%d]"
        "is bigger than HCCL_AISERVER_DEVICE_NUM[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);
    HCCL_DEBUG("AddStream: streamID[%d], tag[%s], planeId[%d], algType[%s], userDevId[%d]", streamID, tag.c_str(),
        planeID, AlgTypeToStr(algType).c_str(), userDevId);
    {
        std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
        streamRecordInfoMap_[userDevId][streamID] = StreamRecordInfo(planeID, algType, tag);
    }
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::DelStream(s32 streamID)
{
    s32 userDevId = -1;
    CHK_RET(hrtGetDevice(&userDevId));

    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_WARNING("userDevId_[%d] is bigger"
        "than maxDeviceNum[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);

    {
        std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
        HCCL_DEBUG("DelStream: streamID[%d] tag[%s], planeId[%d], algType[%s], userDevId[%d]", streamID,
            streamRecordInfoMap_[userDevId][streamID].tag.c_str(), streamRecordInfoMap_[userDevId][streamID].planeId,
            AlgTypeToStr(streamRecordInfoMap_[userDevId][streamID].algType).c_str(), userDevId);
        streamRecordInfoMap_[userDevId].erase(streamID);
    }
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::AddTag(const std::string &tag, const std::string &group, const HcclWorkflowMode &workFlowMode,
    bool isSendRecv, bool isAiv)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_ERROR("userDevId_[%d] is bigger than"
        " maxDeviceNum[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);
    HCCL_DEBUG("AddTag: tag[%s] group[%s] userDevId[%d] aivGroupIndexMap_ %d", tag.c_str(), group.c_str(), userDevId, aivGroupIndexMap_[userDevId][group]);
    {
        std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
        tagGroupMap_[userDevId].emplace(tag, group);
        tagModeMap_[userDevId].emplace(tag, workFlowMode);
        auto &targetMap = isAiv ? aivGroupIndexMap_[userDevId] :
            (isSendRecv ? sendRecvGroupIndexMap_[userDevId] : groupIndexMap_[userDevId]);
        const auto &emplaceResult = targetMap.emplace(group, 0);
        auto &it = emplaceResult.first;
        it->second++;
        index_[userDevId] = it->second;
        isSendRecv_[userDevId] = isSendRecv;
        HCCL_DEBUG("IndexMap: tag[%s] group[%s] groupIndexMap_[%d]:%u sendRecvGroupIndexMap_[%d]:%u AivGroupIndexMap_[%d] %u", tag.c_str(), group.c_str(),
            userDevId, groupIndexMap_[userDevId][group], userDevId, sendRecvGroupIndexMap_[userDevId][group], userDevId, aivGroupIndexMap_[userDevId][group]);
    }
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::DelTag(const std::string &tag)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_WARNING("userDevId_[%d] is bigger"
        "than maxDeviceNum[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);
    HCCL_DEBUG("DelTag: tag[%s] group[%s] userDevId[%d]", tag.c_str(), tagGroupMap_[userDevId][tag].c_str(),
        userDevId);
    {
        std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
        tagGroupMap_[userDevId].erase(tag);
        tagModeMap_[userDevId].erase(tag);
    }
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::AddOpData(const std::string &tag, u64 count, const void *src, const void *dst,
    HcclDataType dataType, u32 rootId, const std::string &group, HcclReduceOp reduceType)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_ERROR("userDevId_[%d] is bigger than"
        " maxDeviceNum[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);
    HCCL_DEBUG("AddOpData: tag[%s] count[%u] src[%p] dst[%p] dataType[%s] userDevId[%d] group[%s]",
        tag.c_str(), count, src, dst, GetDataTypeEnumStr(dataType).c_str(), userDevId, group.c_str());
    {
        std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
        OpDataInfo opData;
        opData.count = count;
        opData.deviceId = userDevId;
        opData.src = src;
        opData.dst = dst;
        opData.dataType = dataType;
        opData.index = index_[userDevId];
        opData.rootId = rootId;
        (void)gettimeofday(&opData.tv, nullptr);
        opData.reduceType = reduceType;
        tagOpDataMap_[userDevId][tag] = opData;
    }
    return HCCL_SUCCESS;
}
 
HcclResult ProfilerBase::DelOpData(const std::string &tag)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_WARNING("userDevId_[%d] is bigger"
        "than maxDeviceNum[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);
    HCCL_DEBUG("DelOpData: tag[%s] userDevId[%d]", tag.c_str(), userDevId);
    {
        std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
        tagOpDataMap_[userDevId].erase(tag);
    }
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::AddGroupRankInfo(const std::string &group, u32 rankSize, u32 rankId, bool isSendRecv,
    u32 remoteRankId)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_ERROR("userDevId_[%d] is bigger than"
        " maxDeviceNum[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);
    HCCL_DEBUG("AddGroupRankInfo: group[%s] rankSize[%u] rankId[%u] userDevId[%d]", group.c_str(), rankSize,
        rankId, userDevId);
    {
        std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
        GroupRankInfo groupRankInfo;
        groupRankInfo.rankSize = rankSize;
        groupRankInfo.rankId = rankId;
        groupRankInfo.remoteRankId = remoteRankId;
        groupRankMap_[userDevId][group] = groupRankInfo;
    }
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::DelGroupRankInfo(const std::string &group)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_WARNING("userDevId_[%d] is bigger"
        "than maxDeviceNum[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);
    HCCL_DEBUG("DelGroupRankInfo: group[%s] userDevId[%d]", group.c_str(), userDevId);
    {
        std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
        groupRankMap_[userDevId].erase(group);
    }
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::GetTagByStream(u32 &streamID, std::string &tag)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_WARNING("userDevId_[%d] is bigger"
        "than maxDeviceNum[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);

    std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
    auto &streamMap = streamRecordInfoMap_[userDevId];
    auto it = streamMap.find(streamID);
    CHK_PRT_RET((it == streamMap.end()), HCCL_DEBUG("stream id[%u] not found in profiler.", streamID), HCCL_SUCCESS);
    tag = it->second.tag;
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::GetAlgTypeByStream(u32 &streamID, AlgType &algType)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[GetAlgTypeByStream]rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_WARNING("[GetAlgTypeByStream] "
        "userDevId_[%d] is bigger than maxDeviceNum[%u]", userDevId, maxDeviceNum),
        HCCL_E_INTERNAL);

    std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
    auto &streamMap = streamRecordInfoMap_[userDevId];
    auto it = streamMap.find(streamID);
    CHK_PRT_RET((it == streamMap.end()), HCCL_DEBUG("[GetAlgTypeByStream] stream id[%u] not found in profiler.", streamID), HCCL_SUCCESS);
    algType = it->second.algType;
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::GetGroupNameByTag(const std::string &tag, std::string &group)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[GetGroupNameByTag]rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_WARNING("[GetGroupNameByTag] "
        "userDevId_[%d] is bigger than maxDeviceNum[%u]", userDevId, maxDeviceNum),
        HCCL_E_INTERNAL);

    std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
    CHK_PRT_RET(tagGroupMap_[userDevId].find(tag) == tagGroupMap_[userDevId].end(),
        HCCL_DEBUG("[GetGroupNameByTag] tag[%s] not found in profiler.", tag.c_str()), HCCL_SUCCESS);
    group = tagGroupMap_[userDevId][tag];
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::GetRankInfoByGroup(const std::string &group, GroupRankInfo &groupRankInfo)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[GetRankInfoByGroup]rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_WARNING("[GetRankInfoByGroup] "
        "userDevId_[%d] is bigger than maxDeviceNum[%u]", userDevId, maxDeviceNum),
        HCCL_E_INTERNAL);

    std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
    CHK_PRT_RET(groupRankMap_[userDevId].find(group) == groupRankMap_[userDevId].end(),
        HCCL_DEBUG("[GetRankInfoByGroup] group[%s] not found in profiler.", group.c_str()), HCCL_SUCCESS);
    groupRankInfo = groupRankMap_[userDevId][group];
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::GetOpDataInfoByTag(const std::string &tag, OpDataInfo &opDataInfo)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[GetOpDataInfoByTag]rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_WARNING("[GetOpDataInfoByTag] "
        "userDevId_[%d] is bigger than maxDeviceNum[%u]", userDevId, maxDeviceNum),
        HCCL_E_INTERNAL);

    std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
    CHK_PRT_RET(tagOpDataMap_[userDevId].find(tag) == tagOpDataMap_[userDevId].end(),
        HCCL_DEBUG("[GetOpDataInfoByTag] tag[%u] not found in profiler.", tag.c_str()), HCCL_SUCCESS);
    opDataInfo = tagOpDataMap_[userDevId][tag];
    return HCCL_SUCCESS;
}

void ProfilerBase::GetSubmittedOpCnt(u32 &index)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    index = 0;
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[GetSubmittedOpCnt]rts get device error");
        return;
    }
    u32 maxDeviceNum;
    ret = GetMaxDevNum(maxDeviceNum);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[GetMaxDevNum] get maxDeviceNum error");
        return;
    }
    if (static_cast<u32>(userDevId) >= maxDeviceNum) {
        HCCL_WARNING("[GetSubmittedOpCnt] "
        "userDevId_[%d] is bigger than maxDeviceNum[%u]", userDevId, maxDeviceNum);
        return;
    }

    std::unique_lock<std::mutex> lock(streamMutex_[userDevId]);
    HCCL_DEBUG("GetSubmittedOpCnt: index_[%d][%u]", userDevId, index_[userDevId]);
    index = index_[userDevId];
    return;
}

HcclResult ProfilerBase::AddGroupUdi(const std::string &group, const std::string &udi)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_ERROR("userDevId_[%d] is bigger than"
        " maxDeviceNum[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);
    HCCL_RUN_INFO("AddGroupUdi: group[%s] udi[%s] userDevId[%d]", group.c_str(), udi.c_str(),
        userDevId);
    std::lock_guard<std::mutex> lock(streamMutex_[userDevId]);
    groupUdiMap_[userDevId].insert(
        std::make_pair<const std::string &, const std::string &>(group, udi));
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::DelGroupUdi(const std::string &group)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_ERROR("userDevId_[%d] is bigger than"
        " maxDeviceNum[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);
    HCCL_DEBUG("DelGroupUdi: group[%s] userDevId[%d]", group.c_str(), userDevId);
    std::lock_guard<std::mutex> lock(streamMutex_[userDevId]);
    groupUdiMap_[userDevId].erase(group);
    return HCCL_SUCCESS;
}

HcclResult ProfilerBase::GetUdiByGroup(const std::string &group, std::string &udi)
{
    s32 userDevId = -1;
    HcclResult ret = hrtGetDevice(&userDevId);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("rts get device error"), ret);
    u32 maxDeviceNum;
    CHK_RET(GetMaxDevNum(maxDeviceNum));
    CHK_PRT_RET(static_cast<u32>(userDevId) >= maxDeviceNum, HCCL_ERROR("userDevId_[%d] is bigger than"
        " maxDeviceNum[%u]", userDevId, maxDeviceNum), HCCL_E_INTERNAL);
    HCCL_DEBUG("GetUdiByGroup: group[%s] userDevId[%d]", group.c_str(), userDevId);
    std::lock_guard<std::mutex> lock(streamMutex_[userDevId]);
    CHK_PRT_RET(groupUdiMap_[userDevId].find(group) == groupUdiMap_[userDevId].end(),
    HCCL_DEBUG("[GetUdiByGroup] group[%s] not found in profiler.", group.c_str()), HCCL_SUCCESS);
    udi = groupUdiMap_[userDevId].find(group)->second;
    return HCCL_SUCCESS;
}