/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "aicpu_task_cache_entry.h"
#include "aicpu_task_utils.h"

#include "aicpu_indop_env.h"
#include "log.h"
#include "rma_buffer_lite.h"
#include "buffer.h"
#include "rmt_rma_buf_slice_lite.h"
#include "sqe_v82.h"

using Hccl::Rt91095StarsSqeType;
using Hccl::Rt91095StarsSqeHeader;
using Hccl::Rt91095StarsMemcpySqe;
using Hccl::Rt91095StarsWriteValueSqe;
using Hccl::Rt91095StarsUbdmaDBmodeSqe;
using Hccl::UdmaSqOpcode;
using Hccl::UdmaSqeCommon;
using Hccl::UdmaSqeWriteWithNotify;
using Hccl::UdmaSqeWrite;
using Hccl::UdmaSqeRead;
using Hccl::StreamLite;

namespace hcomm {

// 注意: 与ub_conn_lite.cc保持一致
constexpr uint32_t WRITE_WITH_NOTIFY_OPCODE   = 0x5;

AddrRefreshInfo::AddrRefreshInfo()
    : needRefresh(false), memIdx(0)
{
}

AddrRefreshInfo::AddrRefreshInfo(const uint32_t curMemIdx)
    : needRefresh(true), memIdx(curMemIdx)
{
}

AddrRefreshInfo::AddrRefreshInfo(const AddrRefreshInfo& other)
    : needRefresh(other.needRefresh), memIdx(other.memIdx)
{
}

AddrRefreshInfo::~AddrRefreshInfo()
{
}

const AddrRefreshInfo& AddrRefreshInfo::operator=(const AddrRefreshInfo& other)
{
    if (this != &other) {
        needRefresh = other.needRefresh;
        memIdx = other.memIdx;
    }
    return *this;
}

AicpuTaskCacheEntry::AicpuTaskCacheEntry() {
    if ((UNLIKELY(GetDebugConfig() & HCCL_TASK)) || UNLIKELY(HcclCheckLogLevel(HCCL_LOG_DEBUG))) {
        isTaskConfigDebug_ = true;
    }
}

AicpuTaskCacheEntry::~AicpuTaskCacheEntry()
{
    size_t sqeArrayCount = sqeArrayInfos_.size();
    size_t totalSqeCount = 0;
    for (size_t arrayIdx = 0; arrayIdx < sqeArrayCount; ++arrayIdx) {
        totalSqeCount += sqeArrayInfos_[arrayIdx].srcAddrRefreshInfoArray.size();

        uint8_t* curSqeArray = sqeArrayInfos_[arrayIdx].sqeArray;
        if (UNLIKELY(curSqeArray == nullptr)) {
            HCCL_ERROR("[AicpuTaskCacheEntry][~AicpuTaskCacheEntry] curSqeArray is nullptr");
        } else {
            free(curSqeArray);
            sqeArrayInfos_[arrayIdx].sqeArray = nullptr;
        }
    }

    size_t wqeArrayCount = wqeTaskArrayInfos_.size();
    size_t totalWqeCount = 0;
    for (size_t arrayIdx = 0; arrayIdx < wqeArrayCount; ++arrayIdx) {
        totalWqeCount += wqeTaskArrayInfos_[arrayIdx].wqeTaskArray.size();
    }

    HCCL_INFO("[AicpuTaskCacheEntry][~AicpuTaskCacheEntry] release %u SQE arrays "
        "(%u SQEs in total) and %u WQE arrays (%u WQEs in total) from a cache entry",
        sqeArrayCount, totalSqeCount, wqeArrayCount, totalWqeCount);
}

HcclResult AicpuTaskCacheEntry::InitCacheEntry(const uint64_t* baseAddrs, const uint64_t* memSizes, const uint32_t count)
{
    // 校验count (当前rank的userIn和userOut)
    constexpr uint64_t ADDRS_COUNT = 2;
    CHK_PRT_RET(count != ADDRS_COUNT,
        HCCL_ERROR("[AicpuTaskCacheEntry][SubmitCacheEntry] count[%llu] != ADDRS_COUNT[%llu]", count, ADDRS_COUNT),
        HCCL_E_INTERNAL);

    // 缓存baseAddrs
    CHK_PRT_RET(cachedBaseAddrs_.size() != 0,
        HCCL_ERROR("[AicpuTaskCacheEntry][SubmitCacheEntry] cachedBaseAddrs_.size[%u] != 0", cachedBaseAddrs_.size()),
        HCCL_E_INTERNAL);
    cachedBaseAddrs_.resize(count);
    entryBytes_ += count * sizeof(uint64_t);
    CHK_SAFETY_FUNC_RET(memcpy_s(cachedBaseAddrs_.data(), count * sizeof(uint64_t), baseAddrs, count * sizeof(uint64_t)));

    // 缓存sizes
    CHK_PRT_RET(cachedMemSizes_.size() != 0,
        HCCL_ERROR("[AicpuTaskCacheEntry][SubmitCacheEntry] cachedMemSizes_.size[%u] != 0", cachedMemSizes_.size()),
        HCCL_E_INTERNAL);
    cachedMemSizes_.resize(count);
    entryBytes_ += count * sizeof(uint64_t);
    CHK_SAFETY_FUNC_RET(memcpy_s(cachedMemSizes_.data(), count * sizeof(uint64_t), memSizes, count * sizeof(uint64_t)));

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::AddSqeArray(RtsqA5* rtsqPtr, AicpuTsThread* aicpuTsThreadPtr, const uint64_t sqeCount,
    const uint8_t* sqeArray, const uint32_t streamId)
{
    CHK_PTR_NULL(rtsqPtr);
    CHK_PTR_NULL(aicpuTsThreadPtr);
    CHK_PTR_NULL(sqeArray);
    CHK_PRT_RET(sqeCount == 0,
        HCCL_ERROR("[AicpuTaskCacheEntry][AddSqeArray] sqeCount is 0"),
        HCCL_E_INTERNAL);

    const size_t sqeBytes = sqeCount * AC_SQE_SIZE;
    uint8_t* newSqeArray = reinterpret_cast<uint8_t*>(malloc(sqeBytes));
    CHK_PTR_NULL(newSqeArray);
    HcclResult ret = AddSqeArray_(newSqeArray, sqeBytes, sqeArray, streamId);
    if (ret != HCCL_SUCCESS) {
        free(newSqeArray);
        return ret;
    }

    // 更新SQE数组
    SqeArrayInfo sqeArrayInfo;
    sqeArrayInfo.sqeArray = newSqeArray;
    sqeArrayInfo.rtsqPtr = rtsqPtr;
    sqeArrayInfo.aicpuTsThreadPtr = aicpuTsThreadPtr;
    sqeArrayInfo.sqeCount = sqeCount;
    sqeArrayInfos_.emplace_back(sqeArrayInfo);
    entryBytes_ += sqeArrayInfo.GetSize();

    // 更新下发顺序
    launchOrder_.emplace_back(TaskArrayType::kTaskArrayTypeSqe);
    entryBytes_ += sizeof(TaskArrayType);

    HCCL_INFO("[AicpuTaskCacheEntry][AddSqeArray] add %uth sqe array with sqeCount[%llu] streamId[%u]",
        sqeArrayInfos_.size() - 1, sqeCount, streamId);

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::AddWqeArray(UbConnLite* ubConnLitePtr, UbTransportLiteImpl* ubTransportLiteImplPtr, 
    const std::vector<WqeTask>& wqeTasks, const uint32_t streamId, const uint32_t dbSqeIdx, const bool isReportTask,
    const DbSqeProfInfo& dbSqeProfInfo)
{
    CHK_PRT_RET(isReportTask != dbSqeProfInfo.isValid,
        HCCL_ERROR("[AicpuTaskCacheEntry][AddWqeArray] isReportTask[%d] != dbSqeProfInfo.isValid[%d]",
            isReportTask, dbSqeProfInfo.isValid),
        HCCL_E_INTERNAL);

    const uint32_t wqeCount = wqeTasks.size();
    CHK_PRT_RET(wqeCount == 0,
        HCCL_ERROR("[AicpuTaskCacheEntry][AddWqeArray] wqeCount is 0"),
        HCCL_E_INTERNAL);

    // 更新streamIdToDbSqeTmpInfoMap_ (仅cache miss时临时维护, 展开完成后一定为空)
    DbSqeTmpInfo dbSqeTmpInfo;
    dbSqeTmpInfo.wqeArrayIdx = wqeTaskArrayInfos_.size();
    dbSqeTmpInfo.dbSqeIdx = dbSqeIdx;
    dbSqeTmpInfo.isReportTask = isReportTask;
    if (isReportTask) {
        dbSqeTmpInfo.dbSqeProfInfo = dbSqeProfInfo;
    }
    std::unordered_map<uint32_t, std::vector<DbSqeTmpInfo>>::iterator mapIter = streamIdToDbSqeTmpInfoMap_.find(streamId);
    if (mapIter == streamIdToDbSqeTmpInfoMap_.end()) {
        mapIter = streamIdToDbSqeTmpInfoMap_.emplace(streamId, std::vector<DbSqeTmpInfo>()).first;
    }
    mapIter->second.push_back(dbSqeTmpInfo);

    // 更新WQE数组
    WqeTaskArrayInfo wqeTaskArrayInfo;
    wqeTaskArrayInfo.wqeTaskArray = wqeTasks;
    CHK_PTR_NULL(ubConnLitePtr);
    wqeTaskArrayInfo.ubConnLitePtr = ubConnLitePtr;
    CHK_PTR_NULL(ubTransportLiteImplPtr);
    wqeTaskArrayInfo.ubTransportLiteImplPtr = ubTransportLiteImplPtr;
    wqeTaskArrayInfo.dbSqeLocation.dbSqeIdx = dbSqeIdx;
    wqeTaskArrayInfos_.emplace_back(wqeTaskArrayInfo);
    entryBytes_ += wqeTaskArrayInfo.GetSize();

    // 更新下发顺序
    launchOrder_.emplace_back(TaskArrayType::kTaskArrayTypeWqe);
    entryBytes_ += sizeof(TaskArrayType);

    // 初始化token info
    if (tokenInfosMap_.find(ubTransportLiteImplPtr) == tokenInfosMap_.end()) {
        const uint64_t addrCnt = cachedBaseAddrs_.size();
        tokenInfosMap_.emplace(ubTransportLiteImplPtr, std::vector<TokenInfo>(addrCnt));
        entryBytes_ += (sizeof(UbTransportLiteImplHandle) + addrCnt * sizeof(TokenInfo));
    }

    HCCL_INFO("[AicpuTaskCacheEntry][AddWqeArray] add %uth wqe array with wqeCount[%u] dbSqeTmpInfo[%u, %d, %u] streamId[%u]",
        wqeTaskArrayInfos_.size() - 1, wqeCount, dbSqeTmpInfo.wqeArrayIdx, dbSqeTmpInfo.isReportTask, dbSqeTmpInfo.dbSqeIdx, streamId);

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::SubmitCacheEntry()
{
    // 校验streamIdToDbSqeTmpInfoMap_
    // 注意: SubmitCacheEntry时, 算子展开一定完成且task全部launch, 因此所有DbSqe的临时信息一定均已消耗
    if (UNLIKELY(streamIdToDbSqeTmpInfoMap_.size() != 0)) {
        HCCL_ERROR("[AicpuTaskCacheEntry][SubmitCacheEntry] streamIdToDbSqeTmpInfoMap_.size[%u] != 0",
            streamIdToDbSqeTmpInfoMap_.size());
        for (const auto& mapIter : streamIdToDbSqeTmpInfoMap_) {
            HCCL_ERROR("[AicpuTaskCacheEntry][SubmitCacheEntry] streamId[%u] wqeArrayIdx[%u] dbSqeIdx[%u] isReportTask[%d]",
                mapIter.first, mapIter.second[0].wqeArrayIdx, mapIter.second[0].dbSqeIdx, mapIter.second[0].isReportTask);
        }
        return HCCL_E_INTERNAL;
    }

    // 地址信息已经通过InitCacheEntry保存
    const uint64_t count = cachedBaseAddrs_.size();
    CHK_PRT_RET(count == 0,
        HCCL_ERROR("[AicpuTaskCacheEntry][SubmitCacheEntry] cachedBaseAddrs_.size is 0"),
        HCCL_E_INTERNAL);

    // 打印dynamic memory ranges
    if (UNLIKELY(HcclCheckLogLevel(HCCL_LOG_INFO))) {
        for (size_t memIdx = 0; memIdx < count; memIdx++) {
            HCCL_INFO("[AicpuTaskCacheEntry][SubmitCacheEntry] memRanges[%u]: [0x%016llx, 0x%016llx)",
                memIdx, cachedBaseAddrs_[memIdx], cachedBaseAddrs_[memIdx] + cachedMemSizes_[memIdx]);
        }
    }

    // 更新每段SQE数组的AddrRefreshInfo
    for (size_t arrayIdx = 0; arrayIdx < sqeArrayInfos_.size(); arrayIdx++) {
        SqeArrayInfo &sqeArrayInfo = sqeArrayInfos_[arrayIdx];
        const uint64_t sqeCount = sqeArrayInfo.sqeCount;
        sqeArrayInfo.srcAddrRefreshInfoArray.resize(sqeCount);
        entryBytes_ += sqeCount * sizeof(AddrRefreshInfo);
        sqeArrayInfo.dstAddrRefreshInfoArray.resize(sqeCount);
        entryBytes_ += sqeCount * sizeof(AddrRefreshInfo);
        const uint8_t* sqePtr = sqeArrayInfo.sqeArray;
        CHK_PTR_NULL(sqePtr);
        for (size_t sqeIdx = 0; sqeIdx < sqeCount; sqeIdx++) {
            CHK_RET(UpdateSqeAddrRefreshInfo_(sqePtr, sqeArrayInfo.srcAddrRefreshInfoArray[sqeIdx],
                sqeArrayInfo.dstAddrRefreshInfoArray[sqeIdx]));
            
            // 打印SQE AddrRefreshInfo
            HCCL_INFO("[AicpuTaskCacheEntry][SubmitCacheEntry] sqeArrayInfos_[%u][%u]: "
                "srcAddrRefreshInfo[needRefresh-%d memIdx-%u] "
                "dstAddrRefreshInfo[needRefresh-%d memIdx-%u]",
                arrayIdx, sqeIdx, sqeArrayInfo.srcAddrRefreshInfoArray[sqeIdx].needRefresh,
                sqeArrayInfo.srcAddrRefreshInfoArray[sqeIdx].memIdx,
                sqeArrayInfo.dstAddrRefreshInfoArray[sqeIdx].needRefresh,
                sqeArrayInfo.dstAddrRefreshInfoArray[sqeIdx].memIdx);
            
            sqePtr += AC_SQE_SIZE;
        }
    }

    // 更新每段WQE数组的AddrRefreshInfo, 并更新token info
    for (size_t arrayIdx = 0; arrayIdx < wqeTaskArrayInfos_.size(); arrayIdx++) {
        // 获取token info
        WqeTaskArrayInfo &wqeTaskArrayInfo = wqeTaskArrayInfos_[arrayIdx];
        UbTransportLiteImpl* ubTransportLiteImplPtr = wqeTaskArrayInfo.ubTransportLiteImplPtr; // 注意: AddWqeArray时已校验非空
        std::unordered_map<UbTransportLiteImplHandle, std::vector<TokenInfo>>::iterator iter =
            tokenInfosMap_.find(ubTransportLiteImplPtr);
        CHK_PRT_RET(iter == tokenInfosMap_.end(),
            HCCL_ERROR("[AicpuTaskCacheEntry][SubmitCacheEntry] ubTransportLiteImplPtr[%p] not found in tokenInfosMap_",
                ubTransportLiteImplPtr),
            HCCL_E_INTERNAL);
        std::vector<TokenInfo>& tokenInfos = iter->second;

        // 更新AddrRefreshInfo和token info
        const uint32_t wqeCount = wqeTaskArrayInfo.wqeTaskArray.size();
        wqeTaskArrayInfo.locAddrRefreshInfoArray.resize(wqeCount);
        entryBytes_ += wqeCount * sizeof(AddrRefreshInfo);
        wqeTaskArrayInfo.rmtAddrRefreshInfoArray.resize(wqeCount);
        entryBytes_ += wqeCount * sizeof(AddrRefreshInfo);
        std::vector<WqeTask>& wqeTasks = wqeTaskArrayInfo.wqeTaskArray;
        for (size_t wqeIdx = 0; wqeIdx < wqeCount; wqeIdx++) {
            CHK_RET(UpdateWqeAddrRefreshInfoAndTokenInfo_(wqeTasks[wqeIdx], wqeTaskArrayInfo.locAddrRefreshInfoArray[wqeIdx],
                wqeTaskArrayInfo.rmtAddrRefreshInfoArray[wqeIdx], tokenInfos));

            // 打印WQE AddrRefreshInfo
            HCCL_INFO("[AicpuTaskCacheEntry][SubmitCacheEntry] wqeTaskArrayInfos_[%u][%u]: "
                "srcAddrRefreshInfo[needRefresh-%d memIdx-%u] needLocTokenIdFlag[%d] "
                "dstAddrRefreshInfo[needRefresh-%d memIdx-%u] needRmtTokenIdAndValueFlag[%d]",
                arrayIdx, wqeIdx, wqeTaskArrayInfo.locAddrRefreshInfoArray[wqeIdx].needRefresh,
                wqeTaskArrayInfo.locAddrRefreshInfoArray[wqeIdx].memIdx,
                tokenInfos[wqeTaskArrayInfo.locAddrRefreshInfoArray[wqeIdx].memIdx].needLocTokenIdFlag,
                wqeTaskArrayInfo.rmtAddrRefreshInfoArray[wqeIdx].needRefresh,
                wqeTaskArrayInfo.rmtAddrRefreshInfoArray[wqeIdx].memIdx,
                tokenInfos[wqeTaskArrayInfo.rmtAddrRefreshInfoArray[wqeIdx].memIdx].needRmtTokenIdAndValueFlag);
        }
    }

    // 更新每个DbSqeProfAndRefreshInfo的AddrRefreshInfo
    for (std::unordered_map<DbSqeLocation, DbSqeProfAndRefreshInfo>::iterator iter = dbSqeLocInfoMap_.begin();
        iter != dbSqeLocInfoMap_.end(); iter++) {
        DbSqeProfAndRefreshInfo& dbSqeProfAndRefreshInfo = iter->second;
        const DbSqeProfInfo& dbSqeProfInfo = dbSqeProfAndRefreshInfo.dbSqeProfInfo;
        switch (dbSqeProfInfo.taskParamType) {
            case TaskParamType::TASK_UB:
            case TaskParamType::TASK_UB_REDUCE_INLINE:
            case TaskParamType::TASK_WRITE_WITH_NOTIFY:
            case TaskParamType::TASK_WRITE_REDUCE_WITH_NOTIFY:
                CHK_RET(UpdateAddrRefreshInfo_(dbSqeProfInfo.srcAddr, dbSqeProfAndRefreshInfo.srcAddrRefreshInfo));
                CHK_RET(UpdateAddrRefreshInfo_(dbSqeProfInfo.dstAddr, dbSqeProfAndRefreshInfo.dstAddrRefreshInfo));
                break;
            case TaskParamType::TASK_UB_INLINE_WRITE:
                CHK_RET(UpdateAddrRefreshInfo_(dbSqeProfInfo.dstAddr, dbSqeProfAndRefreshInfo.dstAddrRefreshInfo));
                break;
            default:
                HCCL_ERROR("[AicpuTaskCacheEntry][RefreshAndLaunch] invalid taskParamType[%u]",
                    dbSqeProfInfo.taskParamType);
                return HCCL_E_INTERNAL;
        }
    }

    // 按照缓存时的下发顺序, 校验launchOrder_对应的sqe/wqeArrayIdx, 避免后续命中时重复校验
    size_t sqeArrayIdx = 0;
    size_t wqeArrayIdx = 0;
    for (size_t launchIdx = 0; launchIdx < launchOrder_.size(); launchIdx++) {
        const TaskArrayType taskType = launchOrder_[launchIdx];
        if (taskType == TaskArrayType::kTaskArrayTypeSqe) {
            // 校验arrayIdx
            CHK_PRT_RET(sqeArrayIdx >= sqeArrayInfos_.size(),
                HCCL_ERROR("[AicpuTaskCacheEntry][SubmitCacheEntry] sqeArrayIdx[%u] >= sqeArrayInfos_.size[%u]",
                    sqeArrayIdx, sqeArrayInfos_.size()),
                HCCL_E_PARA);
                
            ++sqeArrayIdx;
        } else if (taskType == TaskArrayType::kTaskArrayTypeWqe) {
            // 校验arrayIdx
            CHK_PRT_RET(wqeArrayIdx >= wqeTaskArrayInfos_.size(),
                HCCL_ERROR("[AicpuTaskCacheEntry][SubmitCacheEntry] wqeArrayIdx[%u] >= wqeTaskArrayInfos_.size[%u]",
                    wqeArrayIdx, wqeTaskArrayInfos_.size()),
                HCCL_E_PARA);

            ++wqeArrayIdx;
        } else {
            HCCL_ERROR("[AicpuTaskCacheEntry][SubmitCacheEntry] invalid task array type");
            return HCCL_E_INTERNAL;
        }
    }

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::RefreshAndLaunch(const uint64_t* baseAddrs, const uint64_t* memSizes, const uint32_t count)
{
    CHK_PRT_RET(cachedBaseAddrs_.size() != count || cachedMemSizes_.size() != count,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshAndLaunch] cachedBaseAddrs_.size[%u] / cachedMemSizes_.size[%u] != count[%u]",
            cachedBaseAddrs_.size(), cachedMemSizes_.size(), count),
        HCCL_E_INTERNAL);

    // 按需统一获取新传入内存地址的token信息用于WQE刷新, 避免重复构造Buffer
    for (std::unordered_map<UbTransportLiteImplHandle, std::vector<TokenInfo>>::iterator iter = tokenInfosMap_.begin();
        iter != tokenInfosMap_.end(); iter++) {
        std::vector<TokenInfo>& tokenInfos = iter->second;
        CHK_PRT_RET(tokenInfos.size() != count,
            HCCL_ERROR("[AicpuTaskCacheEntry][RefreshAndLaunch] tokenInfos.size[%u] != count[%u]",
                tokenInfos.size(), count),
            HCCL_E_INTERNAL);

        UbTransportLiteImpl* ubTransportLitePtr = reinterpret_cast<UbTransportLiteImpl*>(iter->first);
        CHK_PTR_NULL(ubTransportLitePtr);

        for (uint32_t memIdx = 0; memIdx < count; memIdx++) {
            const uint64_t baseAddr = baseAddrs[memIdx];
            const uint64_t memSize = memSizes[memIdx];
            TokenInfo& tokenInfo = tokenInfos[memIdx];

            if (tokenInfo.needLocTokenIdFlag) {
                // 参考hccl_api_data_aicpu_ts.cc (例如HcommWriteOnThread), 获取新loc token id
                // 注意: 无需通过ubTransportLitePtr->GetRmaBufSlicelite(locRmaBuf)构造Hccl::RmaBufSliceLite locRmaBufSlicelite,
                //     再调用locRmaBufSlicelite.GetTokenId()获取token id (一定与Hccl::RmaBufferLite locRmaBuf的token id相同)
                Hccl::RmaBufferLite locRmaBuf;
                CHK_RET(ubTransportLitePtr->BuildLocRmaBufferLite(reinterpret_cast<uintptr_t>(baseAddr), memSize, locRmaBuf));
                tokenInfo.locTokenId = locRmaBuf.GetTokenId();
            }

            if (tokenInfo.needRmtTokenIdAndValueFlag) {
                // 参考hccl_api_data_aicpu_ts.cc (例如HcommRead/Write/WriteReduce/WriteWithNotifyOnThread), 获取新rmt token id/value
                // 注意: Hccl::Buffer本身不含token id/value, 必须通过调用ubTransportLitePtr->GetRmtRmaBufSliceLite,
                //     构造Hccl::RmtRmaBufSliceLite, 再调用GetTokenId/Value获取token id/value
                const Hccl::Buffer rmtBuf{reinterpret_cast<uintptr_t>(baseAddr), memSize};
                Hccl::RmtRmaBufSliceLite rmtRmaBufSlicelite = ubTransportLitePtr->GetRmtRmaBufSliceLite(rmtBuf);
                tokenInfo.rmtTokenId = rmtRmaBufSlicelite.GetTokenId();
                tokenInfo.rmtTokenValue = rmtRmaBufSlicelite.GetTokenValue();
            }
        }
    }

    // 按照缓存时的下发顺序, 依次刷新并下发task
    size_t sqeArrayIdx = 0;
    size_t wqeArrayIdx = 0;
    for (size_t launchIdx = 0; launchIdx < launchOrder_.size(); launchIdx++) {
        const TaskArrayType taskType = launchOrder_[launchIdx];
        if (taskType == TaskArrayType::kTaskArrayTypeSqe) {
            // 注意: sqeArrayIdx已在SubmitCacheEntry校验, 无需重复校验
            const SqeArrayInfo &sqeArrayInfo = sqeArrayInfos_[sqeArrayIdx];

            // 刷新SQE数组
            u64 beginTime = ProfGetCurCpuTimestamp();
            CHK_RET(RefreshSqeTasks_(sqeArrayInfo, baseAddrs, memSizes, count));

            // 下发SQE
            CHK_RET(LaunchSqeTasks_(sqeArrayInfo));

            // 对刷新后的SQE构造profiling TaskParam并上报
            CHK_RET(ReportSqeArrayProfiling_(sqeArrayIdx, baseAddrs, memSizes, count, beginTime));
            
            ++sqeArrayIdx;
        } else if (taskType == TaskArrayType::kTaskArrayTypeWqe) {
            // 注意: wqeArrayIdx已在SubmitCacheEntry校验, 无需重复校验
            WqeTaskArrayInfo &wqeTaskArrayInfo = wqeTaskArrayInfos_[wqeArrayIdx];

            // 刷新WQE数组
            CHK_RET(RefreshWqeTasks_(wqeTaskArrayInfo, baseAddrs, memSizes, count));

            // 下发WQE数组
            CHK_RET(LaunchWqeTasks_(wqeTaskArrayInfo));

            // 刷新对应DbSqe
            CHK_RET(RefreshDbSqe_(wqeTaskArrayInfo));

            ++wqeArrayIdx;
        } else {
            HCCL_ERROR("[AicpuTaskCacheEntry][RefreshAndLaunch] invalid task array type[%u]", taskType);
            return HCCL_E_INTERNAL;
        }
    }

    // 更新缓存的dynamic memory ranges, 用于下次cache hit刷新缓存
    CHK_SAFETY_FUNC_RET(memcpy_s(cachedBaseAddrs_.data(), count * sizeof(uint64_t), baseAddrs, count * sizeof(uint64_t)));
    CHK_SAFETY_FUNC_RET(memcpy_s(cachedMemSizes_.data(), count * sizeof(uint64_t), memSizes, count * sizeof(uint64_t)));

    // 整体打印, 避免频繁校验log级别
    if (UNLIKELY(HcclCheckLogLevel(HCCL_LOG_INFO))) {
        // 打印更新后的token信息
        for (std::unordered_map<UbTransportLiteImplHandle, std::vector<TokenInfo>>::iterator iter = tokenInfosMap_.begin();
            iter != tokenInfosMap_.end(); iter++) {
            UbTransportLiteImpl* ubTransportLitePtr = reinterpret_cast<UbTransportLiteImpl*>(iter->first);
            std::vector<TokenInfo>& tokenInfos = iter->second;

            for (uint32_t memIdx = 0; memIdx < count; memIdx++) {
                TokenInfo& tokenInfo = tokenInfos[memIdx];
                HCCL_INFO("[AicpuTaskCacheEntry][RefreshAndLaunch] tokenInfosMap_[0x%016llx][%u]: "
                    "needLocTokenIdFlag[%d] locTokenId[%u]; rmtTokenIdAndValueFlag[%d] rmtTokenId[%u] rmtTokenValue[%llu]",
                    ubTransportLitePtr, memIdx, tokenInfo.needLocTokenIdFlag, tokenInfo.locTokenId,
                    tokenInfo.needRmtTokenIdAndValueFlag, tokenInfo.rmtTokenId, tokenInfo.rmtTokenValue);
            }
        }

        // 打印刷新的顺序
        sqeArrayIdx = 0;
        wqeArrayIdx = 0;
        for (size_t launchIdx = 0; launchIdx < launchOrder_.size(); launchIdx++) {
            const TaskArrayType taskType = launchOrder_[launchIdx];
            if (taskType == TaskArrayType::kTaskArrayTypeSqe) {
                HCCL_INFO("[AicpuTaskCacheEntry][RefreshAndLaunch] launchedArray[%u] is sqeArray[%u]",
                    launchIdx, sqeArrayIdx);
                ++sqeArrayIdx;
            } else if (taskType == TaskArrayType::kTaskArrayTypeWqe) {
                HCCL_INFO("[AicpuTaskCacheEntry][RefreshAndLaunch] launchedArray[%u] is wqeArray[%u]",
                    launchIdx, wqeArrayIdx);
                ++wqeArrayIdx;
            } else {
                HCCL_ERROR("[AicpuTaskCacheEntry][RefreshAndLaunch] invalid task array type[%u]", taskType);
                return HCCL_E_INTERNAL;
            }
        }

        // 打印更新后的dynamic memory ranges
        for (size_t memIdx = 0; memIdx < count; memIdx++) {
            HCCL_INFO("[AicpuTaskCacheEntry][RefreshAndLaunch] memRanges[%u]: [0x%016llx, 0x%016llx), memSize[%llu]",
                memIdx, cachedBaseAddrs_[memIdx], cachedBaseAddrs_[memIdx] + cachedMemSizes_[memIdx], cachedMemSizes_[memIdx]);
        }
    }

    return HCCL_SUCCESS;
}

inline HcclResult AicpuTaskCacheEntry::AddSqeArray_(
    uint8_t *newSqeArray, const size_t sqeBytes, const uint8_t *sqeArray, const uint32_t streamId)
{
    CHK_SAFETY_FUNC_RET(memcpy_s(newSqeArray, sqeBytes, sqeArray, sqeBytes));

    // 按需更新DbSqe相关信息
    std::unordered_map<uint32_t, std::vector<DbSqeTmpInfo>>::iterator mapIter
        = streamIdToDbSqeTmpInfoMap_.find(streamId);
    if (mapIter != streamIdToDbSqeTmpInfoMap_.end()) {
        // 当前SQE数组可能存在多个DbSqe, 需要逐一更新
        for (size_t i = 0; i < mapIter->second.size(); ++i) {
            // 更新DbSqeLocation (AddWqeArray时已分配并设置相关字段, 此处只需设置sqeArrayIdx)
            const DbSqeTmpInfo &dbSqeTmpInfo = mapIter->second[i];
            CHK_PRT_RET(dbSqeTmpInfo.wqeArrayIdx >= wqeTaskArrayInfos_.size(),
                HCCL_ERROR("[AicpuTaskCacheEntry][AddSqeArray_] streamIdToDbSqeTmpInfoMap_[%u][%u].wqeArrayIdx[%u] >= "
                           "wqeTaskArrayInfos_.size[%u]",
                    streamId, i, dbSqeTmpInfo.wqeArrayIdx, wqeTaskArrayInfos_.size()),
                HCCL_E_INTERNAL);
            DbSqeLocation &dbSqeLocation = wqeTaskArrayInfos_[dbSqeTmpInfo.wqeArrayIdx].dbSqeLocation;
            dbSqeLocation.sqeArrayIdx = static_cast<uint32_t>(sqeArrayInfos_.size());

            // 按需更新dbSqeLocInfoMap_
            if (dbSqeTmpInfo.isReportTask) {
                // dbSqeLocInfoMap_中一定不存在对应的DbSqeProfInfo
                CHK_PRT_RET(dbSqeLocInfoMap_.find(dbSqeLocation) != dbSqeLocInfoMap_.end(),
                    HCCL_ERROR("[AicpuTaskCacheEntry]AddSqeArray_] DbSqeLocation[%u, %u] already exists in "
                               "dbSqeLocInfoMap_ for streamId[%u]",
                        dbSqeLocation.sqeArrayIdx, dbSqeLocation.dbSqeIdx, streamId),
                    HCCL_E_INTERNAL);

                // 保存到dbSqeLocInfoMap_
                // 注意: dbSqeProfAndRefreshInfo中的src/dstAddrRefreshInfo在SubmitCacheEntry时更新
                DbSqeProfAndRefreshInfo dbSqeProfAndRefreshInfo;
                dbSqeProfAndRefreshInfo.dbSqeProfInfo = dbSqeTmpInfo.dbSqeProfInfo;
                dbSqeProfAndRefreshInfo.wqeArrayIdx = dbSqeTmpInfo.wqeArrayIdx;
                dbSqeLocInfoMap_.emplace(dbSqeLocation, dbSqeProfAndRefreshInfo);
            }

            HCCL_INFO("[AicpuTaskCacheEntry][AddSqeArray_] update dbSqeLocation[%u, %u] isReportTask[%d]",
                dbSqeLocation.sqeArrayIdx, dbSqeLocation.dbSqeIdx, dbSqeTmpInfo.isReportTask);
        }

        // 更新后清理当前SQE数组对应的DbSqe临时信息
        streamIdToDbSqeTmpInfoMap_.erase(mapIter);
    }
    return HCCL_SUCCESS;    
}

HcclResult AicpuTaskCacheEntry::UpdateSqeAddrRefreshInfo_(const uint8_t *sqePtr, AddrRefreshInfo &srcAddrRefreshInfo,
    AddrRefreshInfo &dstAddrRefreshInfo) const
{
    // 参考sqe_build_a5.h, 提取给定SQE的AddrRefreshInfo

    // 提取sqeType，频繁调用私有函数，上层保证指针不为空
    Rt91095StarsSqeHeader* sqeHeaderPtr = (Rt91095StarsSqeHeader*)sqePtr;
    const Rt91095StarsSqeType sqeType = static_cast<Rt91095StarsSqeType>(sqeHeaderPtr->type);
    
    // 根据sqeType提取AddrRefreshInfo
    switch (sqeType) {
        case Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_WAIT:
        case Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_RECORD:
        case Rt91095StarsSqeType::RT_91095_SQE_TYPE_UBDMA:
            // 无地址字段, 直接跳过
            break;
        case Rt91095StarsSqeType::RT_91095_SQE_TYPE_SDMA: {
            Rt91095StarsMemcpySqe *memcpySqePtr = (Rt91095StarsMemcpySqe *)sqePtr;
            CHK_RET(UpdateAddrRefreshInfo_(memcpySqePtr->u.strideMode0.srcAddrLow, memcpySqePtr->u.strideMode0.srcAddrHigh,
                srcAddrRefreshInfo));
            CHK_RET(UpdateAddrRefreshInfo_(memcpySqePtr->u.strideMode0.dstAddrLow, memcpySqePtr->u.strideMode0.dstAddrHigh,
                dstAddrRefreshInfo));
            break;
        }
        case Rt91095StarsSqeType::RT_91095_SQE_TYPE_WRITE_VALUE: {
            Rt91095StarsWriteValueSqe *writeValueSqePtr = (Rt91095StarsWriteValueSqe *)sqePtr;
            CHK_RET(UpdateAddrRefreshInfo_(writeValueSqePtr->writeAddrLow, writeValueSqePtr->writeAddrHigh,
                dstAddrRefreshInfo));
            break;
        }
        default:
            // sqe_build_a5.h中未使用的SQE类型, 告警后报错
            HCCL_ERROR("[AicpuTaskCacheEntry][UpdateSqeAddrRefreshInfo_] unexpected sqeType[%u]", sqeType);
            return HCCL_E_INTERNAL;
    }

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::UpdateWqeAddrRefreshInfoAndTokenInfo_(const WqeTask& wqeTask, AddrRefreshInfo& locAddrRefreshInfo,
    AddrRefreshInfo& rmtAddrRefreshInfo, std::vector<TokenInfo>& tokenInfos)
{
    // 参考ub_conn_lite.cc, 提取给定WQE的AddrRefreshInfo

    // 提取wqeCode
    // 注意: BatchOneSidedRead/Write只是对multi-slice封装的接口, 最终还是规约到normal read/write
    UdmaSqeCommon* wqeCommonPtr = (UdmaSqeCommon*)(&wqeTask);
    const uint8_t wqeCode = static_cast<uint8_t>(wqeCommonPtr->opcode); // opcode来自于UdmaSqOpcode, 一定在uint8范围内
    switch (wqeCode) {
        case UdmaSqOpcode::UDMA_OPC_READ: // UdmaSqeWrite
            // normal read
            CHK_RET(UpdateAddrRefreshInfo_(wqeTask.wqeWrite.u.sge.dataAddrLow, wqeTask.wqeWrite.u.sge.dataAddrHigh,
                locAddrRefreshInfo));
            CHK_RET(UpdateAddrRefreshInfo_(wqeTask.wqeWrite.comm.rmtAddrLow, wqeTask.wqeWrite.comm.rmtAddrHigh,
                rmtAddrRefreshInfo));
            break;
        case UdmaSqOpcode::UDMA_OPC_WRITE: {  // UdmaSqeWrite
            const uint32_t inlineEn = wqeTask.wqeWrite.comm.inlineEn;
            if (inlineEn) { // inline write
                CHK_RET(UpdateAddrRefreshInfo_(wqeTask.wqeWrite.comm.rmtAddrLow, wqeTask.wqeWrite.comm.rmtAddrHigh,
                    rmtAddrRefreshInfo));
            } else { // normal write or write reduce
                CHK_RET(UpdateAddrRefreshInfo_(wqeTask.wqeWrite.u.sge.dataAddrLow, wqeTask.wqeWrite.u.sge.dataAddrHigh,
                    locAddrRefreshInfo));
                CHK_RET(UpdateAddrRefreshInfo_(wqeTask.wqeWrite.comm.rmtAddrLow, wqeTask.wqeWrite.comm.rmtAddrHigh,
                    rmtAddrRefreshInfo));
            }
            break;
        }
        case WRITE_WITH_NOTIFY_OPCODE: // UdmaSqeWriteWithNotify
            // write with notify (对于给定slice的最后一个UB chunk)
            CHK_RET(UpdateAddrRefreshInfo_(wqeTask.wqeWriteWithNotify.localU.sge.dataAddrLow,
                wqeTask.wqeWriteWithNotify.localU.sge.dataAddrHigh, locAddrRefreshInfo));
            CHK_RET(UpdateAddrRefreshInfo_(wqeTask.wqeWriteWithNotify.comm.rmtAddrLow,
                wqeTask.wqeWriteWithNotify.comm.rmtAddrHigh, rmtAddrRefreshInfo));
            break;
        default:
            // ub_conn_lite.cc中未使用的WQE类型, 告警后报错
            HCCL_ERROR("[AicpuTaskCacheEntry][UpdateWqeAddrRefreshInfo_] unexpected wqeCode[%u]", wqeCode);
            return HCCL_E_INTERNAL;
    }

    // 按需更新loc token flag
    if (locAddrRefreshInfo.needRefresh) {
        CHK_PRT_RET(locAddrRefreshInfo.memIdx >= tokenInfos.size(),
            HCCL_ERROR("[AicpuTaskCacheEntry][UpdateWqeAddrRefreshInfo_] locAddrRefreshInfo.memIdx[%u] >= "
                "tokenInfos.size[%u]",
                locAddrRefreshInfo.memIdx, tokenInfos.size()),
            HCCL_E_INTERNAL);

        tokenInfos[locAddrRefreshInfo.memIdx].needLocTokenIdFlag = true;
    }

    // 按需更新rmt token flag
    if (rmtAddrRefreshInfo.needRefresh) {
        CHK_PRT_RET(rmtAddrRefreshInfo.memIdx >= tokenInfos.size(),
            HCCL_ERROR("[AicpuTaskCacheEntry][UpdateWqeAddrRefreshInfo_] rmtAddrRefreshInfo.memIdx[%u] >= "
                "tokenInfos.size[%u]",
                rmtAddrRefreshInfo.memIdx, tokenInfos.size()),
            HCCL_E_INTERNAL);

        tokenInfos[rmtAddrRefreshInfo.memIdx].needRmtTokenIdAndValueFlag = true;
    }

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::UpdateAddrRefreshInfo_(const uint64_t addr, AddrRefreshInfo& addrRefreshInfo) const
{
    // 检查是否为任意一段dynamic memory
    for (uint32_t memIdx = 0; memIdx < cachedBaseAddrs_.size(); memIdx++) {
        // Memory range: [baseAddr, baseAddr + memSize)
        const uint64_t baseAddr = cachedBaseAddrs_[memIdx];
        const uint64_t memSize = cachedMemSizes_[memIdx];
        CHK_PRT_RET(baseAddr == 0,
            HCCL_ERROR("[AicpuTaskCacheEntry][UpdateAddrRefreshInfo_] cachedBaseAddrs_[%u] is 0, memSize[%llu]",
                memIdx, memSize),
            HCCL_E_INTERNAL);

        // 检查是否在当前dynamic memory range
        bool isInRange = false;
        CHK_RET(AicpuTaskCacheEntry::InRange(baseAddr, memSize, addr, isInRange));
        if (isInRange) {
            addrRefreshInfo.needRefresh = true;
            addrRefreshInfo.memIdx = memIdx;
            return HCCL_SUCCESS;
        }
    }

    // 不是user input/ouput, 认为无需刷新
    addrRefreshInfo.needRefresh = false;
    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::RefreshSqeTasks_(
    const SqeArrayInfo &sqeArrayInfo, const uint64_t *baseAddrs, const uint64_t *memSizes, const uint32_t count)
{
    // sqe数组
    uint8_t *sqeArrayPtr = sqeArrayInfo.sqeArray;
    CHK_PTR_NULL(sqeArrayPtr);
    uint64_t sqeCount = sqeArrayInfo.sqeCount;
    RtsqA5 *rtsqA5Ptr = sqeArrayInfo.rtsqPtr;
    CHK_PTR_NULL(rtsqA5Ptr);
    const std::vector<AddrRefreshInfo>& sqeSrcAddrRefreshInfoArray = sqeArrayInfo.srcAddrRefreshInfoArray;
    const std::vector<AddrRefreshInfo>& sqeDstAddrRefreshInfoArray = sqeArrayInfo.dstAddrRefreshInfoArray;
    if (UNLIKELY(isTaskConfigDebug_)) {
        HCCL_CONFIG_DEBUG(HCCL_TASK, "[AicpuTaskCacheEntry][RefreshSqeTasks_] dump %llu cached SQEs in stream[%u]",
            sqeCount, rtsqA5Ptr->GetStreamId());
    }
    for (size_t sqeIdx = 0; sqeIdx < sqeCount; ++sqeIdx) {
        // 获取当前SQE的信息
        Rt91095StarsSqeHeader *sqeHeaderPtr = (Rt91095StarsSqeHeader *)sqeArrayPtr;
        const Rt91095StarsSqeType sqeType = static_cast<Rt91095StarsSqeType>(sqeHeaderPtr->type);
        const AddrRefreshInfo& srcAddrRefreshInfo = sqeSrcAddrRefreshInfoArray[sqeIdx];
        const AddrRefreshInfo& dstAddrRefreshInfo = sqeDstAddrRefreshInfoArray[sqeIdx];
        // 根据SQE type进行对应刷新 (task id始终要刷新; addr相关字段有条件刷新)
        switch (sqeType) {
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_WAIT:
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_RECORD:
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_UBDMA:
                // 无地址字段, 直接跳过
                break;
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_SDMA: {
                Rt91095StarsMemcpySqe *memcpySqePtr = (Rt91095StarsMemcpySqe *)sqeArrayPtr;
                // 刷新地址
                if (srcAddrRefreshInfo.needRefresh) {
                    CHK_RET(RefreshTaskAddr_(memcpySqePtr->u.strideMode0.srcAddrLow, memcpySqePtr->u.strideMode0.srcAddrHigh,
                        srcAddrRefreshInfo, baseAddrs, memSizes, count, nullptr));
                }
                if (dstAddrRefreshInfo.needRefresh) {
                    CHK_RET(RefreshTaskAddr_(memcpySqePtr->u.strideMode0.dstAddrLow, memcpySqePtr->u.strideMode0.dstAddrHigh,
                        dstAddrRefreshInfo, baseAddrs, memSizes, count, nullptr));
                }
                break;
            }
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_WRITE_VALUE: {
                Rt91095StarsWriteValueSqe *writeValueSqePtr = (Rt91095StarsWriteValueSqe *)sqeArrayPtr;
                // 刷新地址
                if (dstAddrRefreshInfo.needRefresh) {
                    uint32_t addrLow = writeValueSqePtr->writeAddrLow;
                    uint32_t addrHigh = writeValueSqePtr->writeAddrHigh;
                    CHK_RET(RefreshTaskAddr_(addrLow, addrHigh,
                        dstAddrRefreshInfo, baseAddrs, memSizes, count, nullptr));
                    writeValueSqePtr->writeAddrLow = addrLow;
                    writeValueSqePtr->writeAddrHigh = addrHigh;
                }                
                break;
            }
            default:
                // sqe_build_a5.h中未使用的SQE类型, 告警后报错
                HCCL_ERROR("[AicpuTaskCacheEntry][RefreshSqeTasks_] unexpected sqeType[%u]", sqeType);
                return HCCL_E_INTERNAL;
        }

        // 刷新streamId, taskId
        rtsqA5Ptr->RefreshSqeHeaderTaskField(sqeHeaderPtr);

        // 按需打印刷新后的SQE内容
        if (UNLIKELY(isTaskConfigDebug_)) {
            HCCL_CONFIG_DEBUG(HCCL_TASK, "[AicpuTaskCacheEntry][RefreshSqeTasks_] %uth cached SQE in stream[%u]",
                sqeIdx, rtsqA5Ptr->GetStreamId());
            CHK_RET(AicpuTaskUtils::DumpSqeContent(sqeArrayPtr));
        }

        // 切换至下一个SQE
        sqeArrayPtr += AC_SQE_SIZE;
    }

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::LaunchSqeTasks_(const SqeArrayInfo &sqeArrayInfo)
{
    RtsqA5 *rtsqA5Ptr = sqeArrayInfo.rtsqPtr;
    CHK_PTR_NULL(rtsqA5Ptr);
    CHK_PTR_NULL(sqeArrayInfo.sqeArray);
    rtsqA5Ptr->LaunchNewTask(sqeArrayInfo.sqeArray, (u32)sqeArrayInfo.sqeCount);
    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::RefreshWqeTasks_(WqeTaskArrayInfo &wqeTaskArrayInfo, const uint64_t* baseAddrs,
    const uint64_t* memSizes, const uint32_t count)
{
    // 逐个刷新地址
    std::vector<WqeTask>& wqeTasks = wqeTaskArrayInfo.wqeTaskArray;
    const std::vector<AddrRefreshInfo>& wqeLocAddrRefreshInfoArray = wqeTaskArrayInfo.locAddrRefreshInfoArray;
    const std::vector<AddrRefreshInfo>& wqeRmtAddrRefreshInfoArray = wqeTaskArrayInfo.rmtAddrRefreshInfoArray;
    UbTransportLiteImpl* ubTransportLitePtr = wqeTaskArrayInfo.ubTransportLiteImplPtr;
    CHK_PTR_NULL(ubTransportLitePtr);
    const uint64_t wqeCount = wqeTasks.size();
    if (UNLIKELY(isTaskConfigDebug_)) {
        HCCL_CONFIG_DEBUG(HCCL_TASK, "[AicpuTaskCacheEntry][RefreshWqeTasks_] dump %llu cached WQEs in jetty[%u, %u, %u]",
            wqeCount, wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetDieId(),
            wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetFuncId(),
            wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetJettyId());
    }
    for (size_t wqeIdx = 0; wqeIdx < wqeCount; wqeIdx++) {
        WqeTask& wqeTask = wqeTasks[wqeIdx];
        const AddrRefreshInfo& locAddrRefreshInfo = wqeLocAddrRefreshInfoArray[wqeIdx];
        const AddrRefreshInfo& rmtAddrRefreshInfo = wqeRmtAddrRefreshInfoArray[wqeIdx];

        // 根据WQE类型刷新对应地址字段及token id/value
        UdmaSqeCommon* wqeCommonPtr = (UdmaSqeCommon*)(&wqeTask);
        const uint8_t wqeCode = static_cast<uint8_t>(wqeCommonPtr->opcode); // opcode来自于UdmaSqOpcode, 一定在uint8范围内
        switch (wqeCode) {
            case UdmaSqOpcode::UDMA_OPC_READ: // UdmaSqeWrite
                // normal read

                // 如果需要刷新loc地址信息
                if (locAddrRefreshInfo.needRefresh) {
                    // 刷新loc addr
                    uint64_t newLocAddr = 0;
                    CHK_RET(RefreshTaskAddr_(wqeTask.wqeWrite.u.sge.dataAddrLow, wqeTask.wqeWrite.u.sge.dataAddrHigh,
                        locAddrRefreshInfo, baseAddrs, memSizes, count, &newLocAddr));
                    
                    // 根据刷新后的loc addr, 刷新loc token id (注意: loc不需要刷新token value)
                    CHK_RET(RefreshWqeLocTokenId_(wqeTask.wqeWrite.u.sge.tokenId, locAddrRefreshInfo, ubTransportLitePtr));
                }

                // 如果需要刷新rmt地址信息
                if (rmtAddrRefreshInfo.needRefresh) {
                    // 刷新rmt addr
                    uint64_t newRmtAddr = 0;
                    CHK_RET(RefreshTaskAddr_(wqeTask.wqeWrite.comm.rmtAddrLow, wqeTask.wqeWrite.comm.rmtAddrHigh,
                        rmtAddrRefreshInfo, baseAddrs, memSizes, count, &newRmtAddr));

                    // 根据刷新后的rmt addr, 刷新rmt token id/value
                    uint32_t rmtObjId = wqeTask.wqeWrite.comm.rmtObjId;
                    uint32_t rmtTokenValue = wqeTask.wqeWrite.comm.rmtTokenValue;
                    CHK_RET(RefreshWqeRmtTokenIdAndValue_(rmtObjId, rmtTokenValue,
                        rmtAddrRefreshInfo, ubTransportLitePtr));
                    wqeTask.wqeWrite.comm.rmtObjId = rmtObjId;
                    wqeTask.wqeWrite.comm.rmtTokenValue = rmtTokenValue;
                }

                break;
            case UdmaSqOpcode::UDMA_OPC_WRITE: { // UdmaSqeWrite
                const uint32_t inlineEn = wqeTask.wqeWrite.comm.inlineEn;
                if (inlineEn) { // inline write
                    // 注意: inline write使用WriteWqe实现notify功能 (类似A3使用WriteValue实现notify功能)
                    // 因为notify token id/value以及notify addr不会改变, 因此inline write无需刷新WQE
                    if (UNLIKELY(rmtAddrRefreshInfo.needRefresh)) {
                        // 打印地址刷新信息
                        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeTasks_] inline write should not refresh rmt addr: "
                            "rmtAddrRefreshInfo.needRefresh[%d] rmtAddrRefreshInfo.memIdx[%u]",
                            rmtAddrRefreshInfo.needRefresh, rmtAddrRefreshInfo.memIdx);

                        // 校验memIdx
                        CHK_PRT_RET(rmtAddrRefreshInfo.memIdx >= cachedBaseAddrs_.size() ||
                            rmtAddrRefreshInfo.memIdx >= cachedMemSizes_.size(),
                            HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeTasks_] invalid memIdx[%u] >= "
                                "cachedBaseAddrs_.size[%u] or cachedMemSizes_.size[%u]",
                                rmtAddrRefreshInfo.memIdx, cachedBaseAddrs_.size(), cachedMemSizes_.size()),
                            HCCL_E_INTERNAL);

                        // 打印地址信息
                        uint64_t rmtAddr = 0;
                        AicpuTaskCacheEntry::CombineUint32ToUint64(rmtAddr, wqeTask.wqeWrite.comm.rmtAddrHigh,
                            wqeTask.wqeWrite.comm.rmtAddrLow);
                        const uint64_t cachedBaseAddr = cachedBaseAddrs_[rmtAddrRefreshInfo.memIdx];
                        const uint64_t cachedMemSize = cachedMemSizes_[rmtAddrRefreshInfo.memIdx];
                        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeTasks_] rmtAddr[0x%016llx] "
                            "cachedBaseAddr[0x%016llx] endAddr[0x%016llx] memSize[%llu]",
                            rmtAddr, cachedBaseAddr, cachedBaseAddr + cachedMemSize, cachedMemSize);
                        
                        return HCCL_E_INTERNAL;
                    }
                } else { // normal write or write reduce
                    // 如果需要刷新loc地址信息
                    if (locAddrRefreshInfo.needRefresh) {
                        // 刷新loc addr
                        uint64_t newLocAddr = 0;
                        CHK_RET(RefreshTaskAddr_(wqeTask.wqeWrite.u.sge.dataAddrLow, wqeTask.wqeWrite.u.sge.dataAddrHigh,
                            locAddrRefreshInfo, baseAddrs, memSizes, count, &newLocAddr));

                        // 根据刷新后的loc addr, 刷新loc token id (注意: loc不需要刷新token value)
                        CHK_RET(RefreshWqeLocTokenId_(wqeTask.wqeWrite.u.sge.tokenId, locAddrRefreshInfo, ubTransportLitePtr));
                    }

                    // 如果需要刷新rmt地址信息
                    if (rmtAddrRefreshInfo.needRefresh) {
                        // 刷新rmt addr
                        uint64_t newRmtAddr = 0;
                        CHK_RET(RefreshTaskAddr_(wqeTask.wqeWrite.comm.rmtAddrLow, wqeTask.wqeWrite.comm.rmtAddrHigh,
                            rmtAddrRefreshInfo, baseAddrs, memSizes, count, &newRmtAddr));

                        // 根据刷新后的rmt addr, 刷新rmt token id/value
                        uint32_t rmtObjId = wqeTask.wqeWrite.comm.rmtObjId;
                        uint32_t rmtTokenValue = wqeTask.wqeWrite.comm.rmtTokenValue;
                        CHK_RET(RefreshWqeRmtTokenIdAndValue_(rmtObjId, rmtTokenValue,
                            rmtAddrRefreshInfo, ubTransportLitePtr));
                        wqeTask.wqeWrite.comm.rmtObjId = rmtObjId;
                        wqeTask.wqeWrite.comm.rmtTokenValue = rmtTokenValue;
                    }
                }

                break;
            }
            case WRITE_WITH_NOTIFY_OPCODE: // UdmaSqeWriteWithNotify
                // write with notify (对于给定slice的最后一个UB chunk)

                // 如果需要刷新loc地址信息
                if (locAddrRefreshInfo.needRefresh) {
                    // 刷新loc addr
                    uint64_t newLocAddr = 0;
                    CHK_RET(RefreshTaskAddr_(wqeTask.wqeWriteWithNotify.localU.sge.dataAddrLow,
                        wqeTask.wqeWriteWithNotify.localU.sge.dataAddrHigh,
                        locAddrRefreshInfo, baseAddrs, memSizes, count, &newLocAddr));
                    
                    // 根据刷新后的loc addr, 刷新loc token id (注意: loc不需要刷新token value)
                    CHK_RET(RefreshWqeLocTokenId_(wqeTask.wqeWriteWithNotify.localU.sge.tokenId, locAddrRefreshInfo,
                        ubTransportLitePtr));
                }

                // 如果需要刷新rmt地址信息
                if (rmtAddrRefreshInfo.needRefresh) {
                    // 刷新rmt addr
                    uint64_t newRmtAddr = 0;
                    CHK_RET(RefreshTaskAddr_(wqeTask.wqeWriteWithNotify.comm.rmtAddrLow,
                        wqeTask.wqeWriteWithNotify.comm.rmtAddrHigh,
                        rmtAddrRefreshInfo, baseAddrs, memSizes, count, &newRmtAddr));

                    // 根据刷新后的rmt addr, 刷新rmt token id/value
                    uint32_t rmtObjId = wqeTask.wqeWriteWithNotify.comm.rmtObjId;
                    uint32_t rmtTokenValue = wqeTask.wqeWriteWithNotify.comm.rmtTokenValue;
                    CHK_RET(RefreshWqeRmtTokenIdAndValue_(rmtObjId, rmtTokenValue,
                        rmtAddrRefreshInfo, ubTransportLitePtr));
                    wqeTask.wqeWriteWithNotify.comm.rmtObjId = rmtObjId;
                    wqeTask.wqeWriteWithNotify.comm.rmtTokenValue = rmtTokenValue;
                }

                break;
            default:
                // ub_conn_lite.cc中未使用的WQE类型, 告警后报错
                HCCL_ERROR("[AicpuTaskCacheEntry][UpdateWqeAddrRefreshInfo_] unexpected wqeCode[%u]", wqeCode);
                return HCCL_E_INTERNAL;
        } // switch(wqeCode)

        // 按需打印刷新后的WQE内容
        if (UNLIKELY(isTaskConfigDebug_)) {
            HCCL_CONFIG_DEBUG(HCCL_TASK, "[AicpuTaskCacheEntry][SubmitCacheEntry] %uth cached WQE in jetty[%u, %u, %u]",
                wqeIdx, wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetDieId(),
                wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetFuncId(),
                wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetJettyId());
            CHK_RET(AicpuTaskUtils::DumpWqeContent(reinterpret_cast<const uint8_t*>(&wqeTask)));
        }
    }

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::LaunchWqeTasks_(WqeTaskArrayInfo &wqeTaskArrayInfo)
{
    // 逐个下发WQE
    std::vector<WqeTask>& wqeTasks = wqeTaskArrayInfo.wqeTaskArray;
    UbConnLite* ubConnLitePtr = wqeTaskArrayInfo.ubConnLitePtr; // 注意: AddWqeArray时已校验非空
    const size_t wqeCount = wqeTasks.size();
    for (size_t wqeIdx = 0; wqeIdx < wqeCount; wqeIdx++) {
        WqeTask& wqeTask = wqeTasks[wqeIdx];

        // 根据WQE类型下发 (下发过程中会更新ubConnLitePtr中的pi)
        UdmaSqeCommon* wqeCommonPtr = (UdmaSqeCommon*)(&wqeTask);
        const uint8_t wqeCode = static_cast<uint8_t>(wqeCommonPtr->opcode); // opcode来自于UdmaSqOpcode, 一定在uint8范围内
        switch (wqeCode) {
            case UdmaSqOpcode::UDMA_OPC_READ: // UdmaSqeWrite
                // normal read
                ubConnLitePtr->LaunchOneWqe(&wqeTask.wqeWrite, UdmaSqOpcode::UDMA_OPC_READ);
                break;
            case UdmaSqOpcode::UDMA_OPC_WRITE: // UdmaSqeWrite
                // inline write, normal write, or write reduce
                ubConnLitePtr->LaunchOneWqe(&wqeTask.wqeWrite, UdmaSqOpcode::UDMA_OPC_WRITE);
                break;
            case WRITE_WITH_NOTIFY_OPCODE: // UdmaSqeWriteWithNotify
                // write with notify (对于给定slice的最后一个UB chunk)
                ubConnLitePtr->LaunchOneWqeWithNotify(&wqeTask.wqeWriteWithNotify, WRITE_WITH_NOTIFY_OPCODE);
                break;
            default:
                // ub_conn_lite.cc中未使用的WQE类型, 告警后报错
                HCCL_ERROR("[AicpuTaskCacheEntry][LaunchWqeTasks_] unexpected wqeCode[%u]", wqeCode);
                return HCCL_E_INTERNAL;
        }
    }

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::RefreshDbSqe_(WqeTaskArrayInfo &wqeTaskArrayInfo)
{
    // 获取pi
    UbConnLite* ubConnLitePtr = wqeTaskArrayInfo.ubConnLitePtr; // 注意: AddWqeArray时已校验非空
    const uint16_t pi = ubConnLitePtr->GetPi();

    // 校验dbSqeLocation
    const DbSqeLocation& dbSqeLocation = wqeTaskArrayInfo.dbSqeLocation;
    CHK_PRT_RET(dbSqeLocation.sqeArrayIdx >= sqeArrayInfos_.size(),
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshDbSqe_] dbSqeLocation.sqeArrayIdx[%u] >= sqeArrayInfos_.size[%u]",
            dbSqeLocation.sqeArrayIdx, sqeArrayInfos_.size()),
        HCCL_E_PARA);
    const uint64_t sqeCount = sqeArrayInfos_[dbSqeLocation.sqeArrayIdx].sqeCount;
    CHK_PRT_RET(dbSqeLocation.dbSqeIdx >= sqeCount,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshDbSqe_] dbSqeLocation.dbSqeIdx[%u] >= sqeCount[%u]",
            dbSqeLocation.dbSqeIdx, sqeCount),
        HCCL_E_PARA);
    
    // 校验SQE type
    CHK_PTR_NULL(sqeArrayInfos_[dbSqeLocation.sqeArrayIdx].sqeArray);
    uint8_t* sqePtr = sqeArrayInfos_[dbSqeLocation.sqeArrayIdx].sqeArray + dbSqeLocation.dbSqeIdx * AC_SQE_SIZE;
    Rt91095StarsSqeHeader* sqeHeaderPtr = (Rt91095StarsSqeHeader*)sqePtr;
    const Rt91095StarsSqeType sqeType = static_cast<Rt91095StarsSqeType>(sqeHeaderPtr->type);
    CHK_PRT_RET(sqeType != Rt91095StarsSqeType::RT_91095_SQE_TYPE_UBDMA,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshDbSqe_] dbSqeLocation[%u, %u] sqeType[%u] != RT_91095_SQE_TYPE_UBDMA",
            dbSqeLocation.sqeArrayIdx, dbSqeLocation.dbSqeIdx, static_cast<uint8_t>(sqeType)),
        HCCL_E_PARA);

    // 更新SQE pi value
    Rt91095StarsUbdmaDBmodeSqe *dbSqePtr = (Rt91095StarsUbdmaDBmodeSqe *)sqePtr;
    dbSqePtr->piValue1 = pi;

    // 注意: UbTransportLiteImpl只针对WQE按需构造TaskParam上报profiling, DB SQE无需上报profiling

    HCCL_INFO("[AicpuTaskCacheEntry][RefreshDbSqe_] update pi[%u] at dbSqeLocation[%u, %u]",
        pi, dbSqeLocation.sqeArrayIdx, dbSqeLocation.dbSqeIdx);

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::RefreshTaskAddr_(uint32_t& addrLow, uint32_t& addrHigh,
    const AddrRefreshInfo& addrRefreshInfo, const uint64_t* baseAddrs, const uint64_t* memSizes, const uint32_t count,
    uint64_t* refreshedAddr) const
{
    CHK_PRT_RET(!addrRefreshInfo.needRefresh,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshTaskAddr_] addrRefreshInfo.needRefresh[%u] should be true",
            addrRefreshInfo.needRefresh),
        HCCL_E_PARA);

    // 拼接地址
    uint64_t addr = 0;
    AicpuTaskCacheEntry::CombineUint32ToUint64(addr, addrHigh, addrLow);

    // 校验memIdx
    const uint32_t memIdx = addrRefreshInfo.memIdx;
    CHK_PRT_RET(memIdx >= cachedBaseAddrs_.size() || memIdx >= cachedMemSizes_.size() || memIdx >= count,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshTaskAddr_] memIdx[%u] >= cachedBaseAddrs_.size[%u] / "
            "cachedMemSizes_.size[%u] / count[%u]",
            memIdx, cachedBaseAddrs_.size(), cachedMemSizes_.size(), count),
        HCCL_E_INTERNAL);

    // 校验addr
    CHK_PRT_RET(addr < cachedBaseAddrs_[memIdx],
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshTaskAddr_] addr[0x%016llx] < cachedBaseAddr[0x%016llx]",
            addr, cachedBaseAddrs_[memIdx]),
        HCCL_E_INTERNAL);
    CHK_PRT_RET(addr >= cachedBaseAddrs_[memIdx] + cachedMemSizes_[memIdx],
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshTaskAddr_] addr[0x%016llx] >= cachedEndAddr[0x%016llx]",
            addr, cachedBaseAddrs_[memIdx] + cachedMemSizes_[memIdx]),
        HCCL_E_INTERNAL);

    // 校验memSize
    CHK_PRT_RET(cachedMemSizes_[memIdx] != memSizes[memIdx],
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshTaskAddr_] cachedMemSize[%u] != memSize[%u]",
            cachedMemSizes_[memIdx], memSizes[memIdx]),
        HCCL_E_INTERNAL);

    // 计算newAddr
    const uint64_t newAddr = (addr - cachedBaseAddrs_[memIdx]) + baseAddrs[memIdx];
    AicpuTaskCacheEntry::SplitUint64ToUint32(newAddr, addrHigh, addrLow);

    HCCL_INFO("[AicpuTaskCacheEntry][RefreshTaskAddr_] refresh addr[0x%016llx] in memRange[0x%016llx, 0x%016llx] "
        "to newAddr[0x%016llx] in newMemRange[0x%016llx, 0x%016llx]",
        addr, cachedBaseAddrs_[memIdx], cachedBaseAddrs_[memIdx] + cachedMemSizes_[memIdx],
        newAddr, baseAddrs[memIdx], baseAddrs[memIdx] + memSizes[memIdx]);

    // 注意: 如果需要刷新地址, 刷新后的地址一定不是0
    CHK_PRT_RET(newAddr == 0,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshTaskAddr_] newAddr[0x%016llx] is 0", newAddr),
        HCCL_E_INTERNAL);

    // 按需返回newAddr
    if (refreshedAddr != nullptr) {
        *refreshedAddr = newAddr;
        HCCL_INFO("[AicpuTaskCacheEntry][RefreshTaskAddr_] set *refreshedAddr as newAddr[0x%016llx]", newAddr);
    }

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::RefreshWqeLocTokenId_(uint32_t& tokenId, const AddrRefreshInfo& addrRefreshInfo,
    UbTransportLiteImpl* ubTransportLitePtr) const
{
    CHK_PRT_RET(!addrRefreshInfo.needRefresh,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeLocTokenId_] addrRefreshInfo.needRefresh[%u] should be true",
            addrRefreshInfo.needRefresh),
        HCCL_E_PARA);

    CHK_PTR_NULL(ubTransportLitePtr);

    // 当前UbTransportLiteImpl在对应内存上, 一定已经提前获取了locTokenId
    std::unordered_map<UbTransportLiteImplHandle, std::vector<TokenInfo>>::const_iterator constIter =
        tokenInfosMap_.find(ubTransportLitePtr);
    CHK_PRT_RET(constIter == tokenInfosMap_.end(),
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeLocTokenId_] ubTransportLitePtr[%p] not found in tokenInfosMap_",
            ubTransportLitePtr),
        HCCL_E_INTERNAL);
    const TokenInfo& tokenInfo = constIter->second[addrRefreshInfo.memIdx];

    CHK_PRT_RET(!tokenInfo.needLocTokenIdFlag,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeLocTokenId_] needLocTokenIdFlag is false"),
        HCCL_E_INTERNAL);

    // 刷新loc token id
    HCCL_INFO("[AicpuTaskCacheEntry][RefreshWqeLocTokenId_] refresh loc tokenId from %u to %u",
        tokenId, tokenInfo.locTokenId);
    tokenId = tokenInfo.locTokenId;

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::RefreshWqeRmtTokenIdAndValue_(uint32_t& tokenId, uint32_t& tokenValue,
    const AddrRefreshInfo& addrRefreshInfo, UbTransportLiteImpl* ubTransportLitePtr) const
{
    CHK_PRT_RET(!addrRefreshInfo.needRefresh,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeRmtTokenIdAndValue_] addrRefreshInfo.needRefresh[%u] should be true",
            addrRefreshInfo.needRefresh),
        HCCL_E_PARA);

    // 当前UbTransportLiteImpl在对应内存上, 一定已经提前获取了rmtTokenId/Value
    std::unordered_map<UbTransportLiteImplHandle, std::vector<TokenInfo>>::const_iterator constIter =
        tokenInfosMap_.find(ubTransportLitePtr);
    CHK_PRT_RET(constIter == tokenInfosMap_.end(),
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeRmtTokenIdAndValue_] ubTransportLitePtr[%p] not found in tokenInfosMap_",
            ubTransportLitePtr),
        HCCL_E_INTERNAL);
    const TokenInfo& tokenInfo = constIter->second[addrRefreshInfo.memIdx];
    CHK_PRT_RET(!tokenInfo.needRmtTokenIdAndValueFlag,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeRmtTokenIdAndValue_] needRmtTokenIdAndValueFlag is false"),
        HCCL_E_INTERNAL);

    // 刷新remote token id/value
    HCCL_INFO("[AicpuTaskCacheEntry][RefreshWqeRmtTokenIdAndValue_] refresh rmt tokenId from %u to %u, "
        "rmt tokenValue from %u to %u",
        tokenId, tokenInfo.rmtTokenId, tokenValue, tokenInfo.rmtTokenValue);
    tokenId = tokenInfo.rmtTokenId;
    tokenValue = tokenInfo.rmtTokenValue;

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::ReportDbSqeProfiling_(uint8_t *dbSqePtr, size_t arrayIdx, uint32_t dbSqeIdx, const uint64_t *baseAddrs,
    const uint64_t *memSizes, const uint32_t count, Hccl::TaskParam *taskParam)
{
    // 注意: 参考ub_transport_lite_impl.cc构造并上报TaskParam

    // 获取DbSqe对应的taskId
    CHK_PTR_NULL(dbSqePtr);
    Rt91095StarsSqeHeader *sqeHeaderPtr = (Rt91095StarsSqeHeader*)dbSqePtr;
    CHK_PRT_RET(static_cast<Rt91095StarsSqeType>(sqeHeaderPtr->type) != Rt91095StarsSqeType::RT_91095_SQE_TYPE_UBDMA,
        HCCL_ERROR("[AicpuTaskCacheEntry][ReportDbSqeProfiling_] sqeHeaderPtr->type[%u] is not RT_91095_SQE_TYPE_UBDMA", sqeHeaderPtr->type),
        HCCL_E_INTERNAL);
    const u32 taskId = (sqeHeaderPtr->taskId << 16) | (sqeHeaderPtr->rtStreamId);

    // 获取DbSqe对应的sqId
    const SqeArrayInfo& sqeArrayInfo = sqeArrayInfos_[arrayIdx];
    CHK_PTR_NULL(sqeArrayInfo.aicpuTsThreadPtr);
    StreamLite *streamLite = reinterpret_cast<StreamLite *>(sqeArrayInfo.aicpuTsThreadPtr->GetStreamLitePtr());
    CHK_PTR_NULL(streamLite);
    const u32 sqId = streamLite->GetSqId();

    HCCL_INFO("[AicpuTaskCacheEntry][ReportDbSqeProfiling_] report %lluth DbSqe profiling in %lluth SQE array: dbSqeType[%u], taskId[%u], sqId[%u]",
        dbSqeIdx, arrayIdx, sqeHeaderPtr->type, taskId, sqId);

    // 根据DbSqeLocation获得DbSqeProfAndRefreshInfo
    DbSqeLocation dbSqeLocation;
    dbSqeLocation.sqeArrayIdx = arrayIdx;
    dbSqeLocation.dbSqeIdx = dbSqeIdx;
    auto it = dbSqeLocInfoMap_.find(dbSqeLocation);

    // 校验DbSqeProfAndRefreshInfo是否有效
    CHK_PRT_RET(it == dbSqeLocInfoMap_.end(),
        HCCL_ERROR("[AicpuTaskCacheEntry][ReportDbSqeProfiling_] dbSqeLocation is not found"),
        HCCL_E_INTERNAL);
    CHK_PRT_RET(it->second.dbSqeProfInfo.isValid == false,
        HCCL_ERROR("[AicpuTaskCacheEntry][ReportDbSqeProfiling_] dbSqeProfInfo is invalid"),
        HCCL_E_INTERNAL);

    // 注意: dbSqeProfInfo中的src/dstAddr, 需要根据DbSqeProfAndRefreshInfo中的src/dstAddrRefreshInfo进行刷新
    // (原地修改dbSqeProfInfo中的src/dstAddr用于下次刷新) 才能构造TaskParam
    uint32_t addrLow = it->second.dbSqeProfInfo.srcAddr;
    uint32_t addrHigh = it->second.dbSqeProfInfo.srcAddr >> 32;
    if (it->second.srcAddrRefreshInfo.needRefresh) {
        CHK_RET(RefreshTaskAddr_(addrLow, addrHigh, it->second.srcAddrRefreshInfo, baseAddrs, memSizes, count,
            &it->second.dbSqeProfInfo.srcAddr));
    }
    addrLow = it->second.dbSqeProfInfo.dstAddr;
    addrHigh = it->second.dbSqeProfInfo.dstAddr >> 32;
    if (it->second.dstAddrRefreshInfo.needRefresh) {
        CHK_RET(RefreshTaskAddr_(addrLow, addrHigh, it->second.dstAddrRefreshInfo, baseAddrs, memSizes, count,
            &it->second.dbSqeProfInfo.dstAddr));
    }

    // 从DbSqeProfAndRefreshInfo中获取DbSqe对应的UbTransportLiteImpl
    const uint32_t wqeArrayIdx = it->second.wqeArrayIdx;
    CHK_PRT_RET(wqeArrayIdx >= wqeTaskArrayInfos_.size(),
        HCCL_ERROR("[AicpuTaskCacheEntry][ReportDbSqeProfiling_] wqeArrayIdx[%u] >= wqeTaskArrayInfos_.size[%u]",
            wqeArrayIdx, wqeTaskArrayInfos_.size()),
        HCCL_E_INTERNAL);
    UbTransportLiteImpl *ubTransportLitePtr = wqeTaskArrayInfos_[wqeArrayIdx].ubTransportLiteImplPtr;
    CHK_PTR_NULL(ubTransportLitePtr);

    // 从UbTransportLiteImpl中获取DbSqe对应的callback函数
    std::function<void(u32, u32, const Hccl::TaskParam&)> callback = ubTransportLitePtr->GetCallback();
    std::function<HcclResult(u32, u32, const Hccl::TaskParam&, u64)> newCallback = ubTransportLitePtr->GetNewCallback();

    // 构造TaskParam
    taskParam->taskType = it->second.dbSqeProfInfo.taskParamType;
    switch (it->second.dbSqeProfInfo.taskParamType) {
        case TaskParamType::TASK_UB_INLINE_WRITE: {
            taskParam->taskPara.DMA.dst = reinterpret_cast<void *>(it->second.dbSqeProfInfo.dstAddr);
            taskParam->taskPara.DMA.size = it->second.dbSqeProfInfo.size; /* 期望rmtBuffSliceLite的size */
            taskParam->taskPara.DMA.notifyID = it->second.dbSqeProfInfo.dstAddr;
            taskParam->taskPara.DMA.notifyValue = 1;
            taskParam->taskPara.DMA.linkType = Hccl::DfxLinkType::UB;
            taskParam->taskPara.DMA.dmaOp = it->second.dbSqeProfInfo.dmaOp;
            taskParam->taskPara.DMA.locEid = it->second.dbSqeProfInfo.locEid;
            taskParam->taskPara.DMA.rmtEid = it->second.dbSqeProfInfo.rmtEid;
            break;
        }
        case TaskParamType::TASK_UB: {
            taskParam->taskPara.DMA.src = reinterpret_cast<void *>(it->second.dbSqeProfInfo.srcAddr);
            taskParam->taskPara.DMA.dst = reinterpret_cast<void *>(it->second.dbSqeProfInfo.dstAddr);
            taskParam->taskPara.DMA.size = it->second.dbSqeProfInfo.size;
            taskParam->taskPara.DMA.notifyID = Hccl::INVALID_VALUE_NOTIFYID;
            taskParam->taskPara.DMA.notifyValue = 0xffffffff;
            taskParam->taskPara.DMA.linkType = Hccl::DfxLinkType::UB;
            taskParam->taskPara.DMA.dmaOp = it->second.dbSqeProfInfo.dmaOp;
            taskParam->taskPara.DMA.locEid = it->second.dbSqeProfInfo.locEid;
            taskParam->taskPara.DMA.rmtEid = it->second.dbSqeProfInfo.rmtEid;
            break;
        }
        case TaskParamType::TASK_UB_REDUCE_INLINE: {
            taskParam->taskPara.Reduce.src = reinterpret_cast<void *>(it->second.dbSqeProfInfo.srcAddr);
            taskParam->taskPara.Reduce.dst = reinterpret_cast<void *>(it->second.dbSqeProfInfo.dstAddr);
            taskParam->taskPara.Reduce.size = it->second.dbSqeProfInfo.size;
            taskParam->taskPara.Reduce.notifyID = Hccl::INVALID_VALUE_NOTIFYID;
            taskParam->taskPara.Reduce.notifyValue = 1;
            taskParam->taskPara.Reduce.linkType = Hccl::DfxLinkType::UB;
            taskParam->taskPara.Reduce.reduceOp = it->second.dbSqeProfInfo.reduceOp;
            taskParam->taskPara.Reduce.dataType = it->second.dbSqeProfInfo.dataType;
            taskParam->taskPara.Reduce.locEid = it->second.dbSqeProfInfo.locEid;
            taskParam->taskPara.Reduce.rmtEid = it->second.dbSqeProfInfo.rmtEid;
            break;
        }
        case TaskParamType::TASK_WRITE_WITH_NOTIFY: {
            taskParam->taskPara.DMA.src = reinterpret_cast<void *>(it->second.dbSqeProfInfo.srcAddr);
            taskParam->taskPara.DMA.dst = reinterpret_cast<void *>(it->second.dbSqeProfInfo.dstAddr);
            taskParam->taskPara.DMA.size = it->second.dbSqeProfInfo.size;
            taskParam->taskPara.DMA.notifyID = it->second.dbSqeProfInfo.notifyId;
            taskParam->taskPara.DMA.notifyValue = 1;
            taskParam->taskPara.DMA.linkType = Hccl::DfxLinkType::UB;
            taskParam->taskPara.DMA.dmaOp = it->second.dbSqeProfInfo.dmaOp; /* DmaOp::HCCL_DMA_WRITE */
            taskParam->taskPara.DMA.locEid = it->second.dbSqeProfInfo.locEid;
            taskParam->taskPara.DMA.rmtEid = it->second.dbSqeProfInfo.rmtEid;
            break;
        }
        case TaskParamType::TASK_WRITE_REDUCE_WITH_NOTIFY: {
            taskParam->taskPara.Reduce.src = reinterpret_cast<void *>(it->second.dbSqeProfInfo.srcAddr);
            taskParam->taskPara.Reduce.dst = reinterpret_cast<void *>(it->second.dbSqeProfInfo.dstAddr);
            taskParam->taskPara.Reduce.size = it->second.dbSqeProfInfo.size;
            taskParam->taskPara.Reduce.notifyID = it->second.dbSqeProfInfo.notifyId;
            taskParam->taskPara.Reduce.notifyValue = 1;
            taskParam->taskPara.Reduce.linkType = Hccl::DfxLinkType::UB;
            taskParam->taskPara.Reduce.reduceOp = it->second.dbSqeProfInfo.reduceOp;
            taskParam->taskPara.Reduce.dataType = it->second.dbSqeProfInfo.dataType;
            taskParam->taskPara.Reduce.locEid = it->second.dbSqeProfInfo.locEid;
            taskParam->taskPara.Reduce.rmtEid = it->second.dbSqeProfInfo.rmtEid;
            break;
        }
        default: {
            HCCL_ERROR("[AicpuTaskCacheEntry][ReportDbSqeProfiling_] taskType[%u] is unsupported",
                it->second.dbSqeProfInfo.taskParamType);
            return HCCL_E_INTERNAL;
        }
    }

    // 上报TaskParam
    if (callback != nullptr) {
        HCCL_INFO("[AicpuTaskCacheEntry][ReportDbSqeProfiling_] report TaskParam to callback");
        callback(sqId, taskId, *taskParam);
    }
    if (newCallback != nullptr) {
        HCCL_INFO("[AicpuTaskCacheEntry][ReportDbSqeProfiling_] report TaskParam to newCallback");
        newCallback(sqId, taskId, *taskParam, reinterpret_cast<u64>(ubTransportLitePtr));
    }

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheEntry::ReportSqeProfiling_(uint8_t *sqePtr, size_t arrayIdx, uint32_t sqeIdx, const uint64_t *baseAddrs,
    const uint64_t *memSizes, const uint32_t count, u64 beginTime)
{
    // 注意: 参考aicpu_ts_thread.cc构造并上报TaskParam

    // 获取SQE对应的sqeType和taskId
    CHK_PTR_NULL(sqePtr);
    Rt91095StarsSqeHeader *sqeHeaderPtr = (Rt91095StarsSqeHeader*)sqePtr;
    const Rt91095StarsSqeType sqeType = static_cast<Rt91095StarsSqeType>(sqeHeaderPtr->type);
    const u32 taskId = (sqeHeaderPtr->taskId << 16) | (sqeHeaderPtr->rtStreamId);

    // 获取SQE对应的sqId
    const SqeArrayInfo& sqeArrayInfo = sqeArrayInfos_[arrayIdx];
    CHK_PTR_NULL(sqeArrayInfo.aicpuTsThreadPtr);
    StreamLite *streamLite = reinterpret_cast<StreamLite *>(sqeArrayInfo.aicpuTsThreadPtr->GetStreamLitePtr());
    CHK_PTR_NULL(streamLite);
    const u32 sqId = streamLite->GetSqId();

    HCCL_INFO("[AicpuTaskCacheEntry][ReportSqeProfiling_] report %lluth SQE profiling in %lluth SQE array: sqeType[%d] sqId[%d] taskId[%d]",
        sqeIdx, arrayIdx, sqeType, sqId, taskId);

    // 构造TaskParam
    Hccl::TaskParam taskParam{};
    switch (sqeType) {
        case Rt91095StarsSqeType::RT_91095_SQE_TYPE_UBDMA: {
            CHK_RET(ReportDbSqeProfiling_(sqePtr, arrayIdx, sqeIdx, baseAddrs, memSizes, count, &taskParam));
            break;
        }
        case Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_RECORD:
        case Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_WAIT: {
            Hccl::Rt91095StarsNotifySqe *notifySqe = (Hccl::Rt91095StarsNotifySqe *)sqePtr;
            taskParam.taskType =
                ((sqeType == Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_RECORD) ? TaskParamType::TASK_NOTIFY_RECORD : TaskParamType::TASK_NOTIFY_WAIT);
            taskParam.beginTime = beginTime;
            taskParam.taskPara.Notify.notifyID = notifySqe->notifyId;
            taskParam.taskPara.Notify.value = 1;
            taskParam.endTime = ProfGetCurCpuTimestamp();
            break;
        }
        case Rt91095StarsSqeType::RT_91095_SQE_TYPE_SDMA: {
            Hccl::Rt91095StarsMemcpySqe *sdmaSqe = (Hccl::Rt91095StarsMemcpySqe *)sqePtr;
            taskParam.beginTime = beginTime;
            if (sdmaSqe->opcode == 0) {
                taskParam.taskType = Hccl::TaskParamType::TASK_SDMA;
                taskParam.taskPara.DMA.src = reinterpret_cast<void *>(((static_cast<uint64_t>(sdmaSqe->u.strideMode0.srcAddrHigh)) << 32) | sdmaSqe->u.strideMode0.srcAddrLow);
                taskParam.taskPara.DMA.dst = reinterpret_cast<void *>(((static_cast<uint64_t>(sdmaSqe->u.strideMode0.dstAddrHigh)) << 32) | sdmaSqe->u.strideMode0.dstAddrLow);
                taskParam.taskPara.DMA.size = sdmaSqe->u.strideMode0.lengthMove;
                taskParam.taskPara.DMA.notifyID = INVALID_U64;
                taskParam.taskPara.DMA.linkType = Hccl::DfxLinkType::ONCHIP;
                taskParam.taskPara.DMA.dmaOp = Hccl::DmaOp::HCCL_DMA_READ;
                taskParam.endTime = ProfGetCurCpuTimestamp();
            } else {
                taskParam.taskType = Hccl::TaskParamType::TASK_REDUCE_INLINE;
                taskParam.taskPara.Reduce.src = reinterpret_cast<void *>(((static_cast<uint64_t>(sdmaSqe->u.strideMode0.srcAddrHigh)) << 32) | sdmaSqe->u.strideMode0.srcAddrLow);
                taskParam.taskPara.Reduce.dst = reinterpret_cast<void *>(((static_cast<uint64_t>(sdmaSqe->u.strideMode0.dstAddrHigh)) << 32) | sdmaSqe->u.strideMode0.dstAddrLow);
                taskParam.taskPara.Reduce.size = sdmaSqe->u.strideMode0.lengthMove;
                taskParam.taskPara.Reduce.notifyID = INVALID_U64;
                taskParam.taskPara.Reduce.linkType = Hccl::DfxLinkType::ONCHIP;
                //taskParam.taskPara.Reduce.dataType = Hccl::HCCL_DATA_TYPE_INT32; //todo:stub
                //taskParam.taskPara.Reduce.reduceOp = Hccl::HCCL_REDUCE_MAX; //todo:stub
            }
            break;
        }
        default: {
            HCCL_ERROR("[AicpuTaskCacheEntry][ReportSqeProfiling_] sqeType[%u] is unsupported", sqeType);
            return HCCL_E_INTERNAL;
        }

        // 注意: 如果是DbSqe, ReportDbSqeProfiling_中已经通过callback上报TaskParam, 这里无需上报
        if (sqeType != Rt91095StarsSqeType::RT_91095_SQE_TYPE_UBDMA) {
            std::function<HcclResult(u32, u32, const Hccl::TaskParam&, u64)> callback = sqeArrayInfo.aicpuTsThreadPtr->GetCallback();
            if (callback != nullptr) {
                HCCL_INFO("[AicpuTaskCacheEntry][ReportSqeProfiling_] report TaskParam to callback");
                CHK_RET(callback(sqId, taskId, taskParam, INVALID_U64));
            }
        }
    }

    return HCCL_SUCCESS;
}


HcclResult AicpuTaskCacheEntry::ReportSqeArrayProfiling_(size_t arrayIdx, const uint64_t *baseAddrs,
    const uint64_t *memSizes, const uint32_t count, u64 beginTime)
{
    const bool enableTaskException = hcomm::GetTaskExceptionEnable();
    const bool l0State = Hccl::ProfilingHandlerLite::GetInstance().GetProfL0State();
    const bool l1State = Hccl::ProfilingHandlerLite::GetInstance().GetProfL1State();
    if (!(l0State || l1State || enableTaskException)) {
        HCCL_INFO("[AicpuTaskCacheEntry][ReportSqeArrayProfiling_] l0State[%d] l1State[%d] "
            "enableTaskException[%d], skip profiling of %lluth SQE array",
            l0State, l1State, enableTaskException, arrayIdx);
        return HCCL_SUCCESS;
    }

    // 注意: arrayIdx已在SubmitCacheEntry_校验, 这里无需重复校验
    const SqeArrayInfo& sqeArrayInfo = sqeArrayInfos_[arrayIdx];;

    HCCL_INFO("[AicpuTaskCacheEntry][ReportSqeArrayProfiling_] l0State[%d] l1State[%d] "
        "enableTaskException[%d], report profiling of %lluth SQE array with %llu SQEs",
        l0State, l1State, enableTaskException, arrayIdx, sqeArrayInfo.sqeCount);

    // sqe数组
    uint8_t *sqePtr = sqeArrayInfo.sqeArray;
    CHK_PTR_NULL(sqePtr);
    uint64_t sqeCount = sqeArrayInfo.sqeCount;
    for (size_t sqeIdx = 0; sqeIdx < sqeCount; ++sqeIdx) {
        HCCL_INFO("[AicpuTaskCacheEntry][ReportSqeArrayProfiling_] report %lluth SQE profiling in %lluth SQE array",
            sqeIdx, arrayIdx);

        CHK_PRT(ReportSqeProfiling_(sqePtr, arrayIdx, sqeIdx, baseAddrs, memSizes, count, beginTime));

        // 切换到下一个SQE
        sqePtr += AC_SQE_SIZE;
    }

    return HCCL_SUCCESS;
}

} // namespace hcomm
