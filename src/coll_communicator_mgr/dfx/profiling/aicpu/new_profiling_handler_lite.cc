/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "new_profiling_handler_lite.h"
#include "res_pub.h"
#include "log.h"
#include "sqe_a5.h"
#include "prof_sal_lite.h"
#include <map>

namespace Hccl {

static constexpr u32 aging = 1;
constexpr std::uint32_t HCCLINFO_REPORT_BATCH_NUM = 2;
NewProfilingHandlerLite NewProfilingHandlerLite::instance_;

static const std::map<OpTypeVal, std::string> OP_TYPE_NAME_MAP = {
    {OpTypeVal::OP_TYPE_ALLREDUCE,      "OpType::ALLREDUCE"},
    {OpTypeVal::OP_TYPE_BROADCAST,      "OpType::BROADCAST"},
    {OpTypeVal::OP_TYPE_ALLGATHER,      "OpType::ALLGATHER"},
    {OpTypeVal::OP_TYPE_REDUCESCATTER,  "OpType::REDUCESCATTER"},
    {OpTypeVal::OP_TYPE_SEND,           "OpType::SEND"},
    {OpTypeVal::OP_TYPE_RECV,           "OpType::RECV"},
    {OpTypeVal::OP_TYPE_BARRIER,        "OpType::BARRIER"},
    {OpTypeVal::OP_TYPE_ALLTOALL,       "OpType::ALLTOALL"},
    {OpTypeVal::OP_TYPE_REDUCE,         "OpType::REDUCE"},
    {OpTypeVal::OP_TYPE_GATHER,         "OpType::GATHER"},
    {OpTypeVal::OP_TYPE_SCATTER,        "OpType::SCATTER"},
    {OpTypeVal::OP_TYPE_ALLTOALLV,      "OpType::ALLTOALLV"},
    {OpTypeVal::OP_TYPE_ALLTOALLVC,     "OpType::ALLTOALLVC"},
    {OpTypeVal::OP_TYPE_HALFALLTOALLV,  "OpType::HALFALLTOALLV"},
    {OpTypeVal::OP_TYPE_BATCHSENDRECV,  "OpType::BATCHSENDRECV"},
    {OpTypeVal::OP_TYPE_BATCHGET,       "OpType::BATCHGET"},
    {OpTypeVal::OP_TYPE_BATCHPUT,       "OpType::BATCHPUT"},
    {OpTypeVal::OP_TYPE_ALLGATHERV,     "OpType::ALLGATHERV"},
    {OpTypeVal::OP_TYPE_REDUCESCATTERV, "OpType::REDUCESCATTERV"},
};

static const std::map<TaskParamTypeVal, std::string> TASK_PARAM_TYPE_NAME_MAP = {
    {TaskParamTypeVal::TASK_SDMA,                   "Memcpy"},
    {TaskParamTypeVal::TASK_RDMA,                   "RDMASend"},
    {TaskParamTypeVal::TASK_REDUCE_INLINE,          "Reduce_Inline"},
    {TaskParamTypeVal::TASK_REDUCE_TBE,             "Reduce_TBE"},
    {TaskParamTypeVal::TASK_NOTIFY_RECORD,          "Notify_Record"},
    {TaskParamTypeVal::TASK_NOTIFY_WAIT,            "Notify_Wait"},
    {TaskParamTypeVal::TASK_SEND_NOTIFY,            "Send_Notify"},
    {TaskParamTypeVal::TASK_SEND_PAYLOAD,           "Send_Payload"},
    {TaskParamTypeVal::TASK_WRITE_WITH_NOTIFY,      "Write_With_Notify"},
    {TaskParamTypeVal::TASK_UB_INLINE_WRITE,        "Ub_Inline_Write"},
    {TaskParamTypeVal::TASK_UB_REDUCE_INLINE,       "Ub_Reduce_Inline"},
    {TaskParamTypeVal::TASK_UB,                     "Ub_Write_Or_Read"},
    {TaskParamTypeVal::TASK_WRITE_REDUCE_WITH_NOTIFY,"Reuce_With_Notify"},
    {TaskParamTypeVal::TASK_CCU,                    "Ccu"},
    {TaskParamTypeVal::TASK_AICPU_KERNEL,           "AicpuKernel"},
    {TaskParamTypeVal::TASK_AICPU_REDUCE,           "Aicpu_Reduce"},
    {TaskParamTypeVal::TASK_AIV,                    "AivKernel"},
    {TaskParamTypeVal::TASK_DPU_KERNEL,             "DpuKernel"},
    {TaskParamTypeVal::TASK_DPU_THREAD_FENCE,       "Dpu_ThreadFence"},
    {TaskParamTypeVal::TASK_DPU_CHANNEL_FENCE,      "Dpu_ChannelFence"},
    {TaskParamTypeVal::TASK_DPU_INLINE_WRITE,       "Dpu_Notify_Record"},
    {TaskParamTypeVal::TASK_DPU_NOTIFY_WAIT,        "Dpu_Notify_Wait"},
    {TaskParamTypeVal::TASK_DPU_WRITE_WITH_NOTIFY,  "Dpu_Write_With_Notify"},
};

static const std::map<AlgTypeVal, std::string> ALG_TYPE_NAME_MAP = {
    {AlgTypeVal::ALG_TYPE_NOT_SPECIFIED, "AlgType::NOT_SPECIFIED"},
    {AlgTypeVal::ALG_TYPE_RING,          "AlgType::RING"},
    {AlgTypeVal::ALG_TYPE_MULTI_RING,    "AlgType::MULTI_RING"},
    {AlgTypeVal::ALG_TYPE_MESH,          "AlgType::MESH"},
    {AlgTypeVal::ALG_TYPE_RECURSIVE_HD,  "AlgType::RECURSIVE_HD"},
    {AlgTypeVal::ALG_TYPE_BINARY_HD,     "AlgType::BINARY_HD"},
    {AlgTypeVal::ALG_TYPE_PAIR_WISE,     "AlgType::PAIR_WISE"},
};

NewProfilingHandlerLite::NewProfilingHandlerLite()
{
}

NewProfilingHandlerLite::~NewProfilingHandlerLite()
{
}

NewProfilingHandlerLite &NewProfilingHandlerLite::GetInstance()
{
    return instance_;
}

void NewProfilingHandlerLite::SetCachedCommInfo(u64 groupName, u32 localRank, u32 rankSize)
{
    cachedGroupName_ = groupName;
    cachedLocalRank_ = localRank;
    cachedRankSize_ = rankSize;
}

void NewProfilingHandlerLite::SetCachedChannelRemoteRankIdMap(const std::unordered_map<u64, u32> *mapPtr)
{
    cachedChannelRemoteRankIdMap_ = mapPtr;
}

HcclResult NewProfilingHandlerLite::SetCurrDfxOpInfo(const NewDfxOpInfo *dfxOpInfo)
{
    currDfxOpInfo_ = dfxOpInfo;
    return HCCL_SUCCESS;
}

const NewDfxOpInfo *NewProfilingHandlerLite::GetCurrDfxOpInfo() const
{
    return currDfxOpInfo_;
}

HcclResult NewProfilingHandlerLite::Init()
{
    if (initializedFlag_) {
        return HCCL_SUCCESS;
    }
    cachedTid_ = SalGetTidLite();
    if (MsprofReportBatchAdditionalInfo == nullptr) {
        if (AdprofReportAdditionalInfo != nullptr) {
            reportAdditionalInfo_ = AdprofReportAdditionalInfo;
        }
        if (AdprofGetHashId != nullptr) {
            getProfHashId_ = AdprofGetHashId;
        }
        if (AdprofReportBatchAdditionalInfo != nullptr) {
            reportBatchAdditionalInfo_ = AdprofReportBatchAdditionalInfo;
        }
    } else {
        if (MsprofReportAdditionalInfo != nullptr) {
            reportAdditionalInfo_ = [](uint32_t flag, const void* data, uint32_t len) -> int32_t {
                return MsprofReportAdditionalInfo(flag, const_cast<void*>(data), len);
            };
        }
        if (MsprofStr2Id != nullptr) {
            getProfHashId_ = MsprofStr2Id;
        }
        reportBatchAdditionalInfo_ = [](uint32_t flag, const void* data, uint32_t len) -> int32_t {
            return MsprofReportBatchAdditionalInfo(flag, const_cast<void*>(data), len);
        };
    }
    if (reportAdditionalInfo_ == nullptr) {
        HCCL_ERROR("[NewProfilingHandlerLite][Init] reportAdditionalInfo_ is nullptr, profiling report will be skipped");
        return HCCL_E_PROFILING;
    }
    if (getProfHashId_ == nullptr) {
        HCCL_ERROR("[NewProfilingHandlerLite][Init] getProfHashId_ is nullptr, profiling hash will be invalid");
        return HCCL_E_PROFILING;
    }
    for (const auto &item : TASK_PARAM_TYPE_NAME_MAP) {
        u8 taskTypeValue = static_cast<u8>(item.first);
        taskTypeHashCache_[static_cast<uint32_t>(taskTypeValue)] = GetProfHashId(item.second.c_str(), item.second.length());
    }
    cachedAlgTypeHashId_ = GetProfHashId("AlgType::NHR", strlen("AlgType::NHR"));
    for (const auto &item : OP_TYPE_NAME_MAP) {
        u8 opTypeValue = static_cast<u8>(item.first);
        if (opTypeHashCache_.find(opTypeValue) == opTypeHashCache_.end()) {
            opTypeHashCache_[opTypeValue] = GetProfHashId(item.second.c_str(), item.second.length());
        }
    }
    for (const auto &item : ALG_TYPE_NAME_MAP) {
        u8 algTypeValue = static_cast<u8>(item.first);
        if (algTypeHashCache_.find(algTypeValue) == algTypeHashCache_.end()) {
            algTypeHashCache_[algTypeValue] = GetProfHashId(item.second.c_str(), item.second.length());
        }
    }

    initializedFlag_ = true;
    return HCCL_SUCCESS;
}

void NewProfilingHandlerLite::ReportHcclOpInfo(const NewDfxOpInfo &opInfo) const
{
    if (!GetProfL0State()) {
        HCCL_INFO("[NewProfilingHandlerLite][ReportHcclOpInfo] l0 is false.");
        return;
    }
    if (aicpu::GetTaskAndStreamId == nullptr) {
        HCCL_WARNING("[NewProfilingHandlerLite][ReportHcclOpInfo] GetTaskAndStreamId is nullptr.");
        return;
    }
    uint64_t taskId   = 0U;
    uint32_t streamId = 0;
    if (aicpu::GetTaskAndStreamId(taskId, streamId) != aicpu::status_t::AICPU_ERROR_NONE) {
        HCCL_ERROR("[NewProfilingHandlerLite][ReportHcclOpInfo] Failed to get task id and stream id.");
        return;
    }
    if (taskId > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())) {
        HCCL_ERROR("[NewProfilingHandlerLite][ReportHcclOpInfo] taskId is larger than u32.");
        return;
    }
    MsprofAdditionalInfo reporterData{};
    reporterData.level     = MSPROF_REPORT_AICPU_LEVEL;
    reporterData.type      = MSPROF_REPORT_AICPU_HCCL_OP_INFO;
    reporterData.threadId  = cachedTid_;
    reporterData.dataLen   = sizeof(MsprofAicpuHCCLOPInfo);
    reporterData.timeStamp = ProfGetCurCpuTimestampLite();
    auto *hcclOpInfo       = reinterpret_cast<MsprofAicpuHCCLOPInfo *>(reporterData.data);

    auto algTypeIt = algTypeHashCache_.find(opInfo.algType);
    hcclOpInfo->algType    = (algTypeIt != algTypeHashCache_.end()) ? algTypeIt->second : INVALID_U64;
    hcclOpInfo->taskId     = static_cast<uint32_t>(taskId);
    hcclOpInfo->streamId   = streamId;
    hcclOpInfo->count      = opInfo.count;
    hcclOpInfo->dataType   = opInfo.dataType;
    hcclOpInfo->groupName  = cachedGroupName_;
    hcclOpInfo->ranksize   = cachedRankSize_;
    if (LIKELY(HcclCheckLogLevel(HCCL_LOG_INFO) == 0)) {
        HCCL_INFO("[NewProfilingHandlerLite][ReportHcclOpInfo] relay:%u, retry:%u, dataType:%u, algType:%u, count:%llu, "
                  "groupName:%lu, ranksize:%u, taskId:%u, streamId:%u",
                  hcclOpInfo->relay, hcclOpInfo->retry, hcclOpInfo->dataType, hcclOpInfo->algType, hcclOpInfo->count,
                  hcclOpInfo->groupName, hcclOpInfo->ranksize, hcclOpInfo->taskId, hcclOpInfo->streamId);
    }
    ReportAdditionInfo(reporterData);
}

void NewProfilingHandlerLite::ReportMainStreamTask(const FlagTaskInfo &flagTaskInfo) const
{
    if (!GetProfL0State()) {
        HCCL_INFO("[NewProfilingHandlerLite][ReportMainStreamTask] l0 is false.");
        return;
    }
    if (aicpu::GetTaskAndStreamId == nullptr) {
        HCCL_WARNING("[NewProfilingHandlerLite][ReportMainStreamTask] aicpu::GetTaskAndStreamId is nullptr.");
        return;
    }
    uint64_t aicpuKernelTaskId   = 0U;
    uint32_t aicpuKernelStreamId = 0;
    if (aicpu::GetTaskAndStreamId(aicpuKernelTaskId, aicpuKernelStreamId) != aicpu::status_t::AICPU_ERROR_NONE) {
        HCCL_ERROR("[NewProfilingHandlerLite][ReportMainStreamTask] Failed to get task id and stream id.");
        return;
    }
    if (aicpuKernelTaskId > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())) {
        HCCL_ERROR("[NewProfilingHandlerLite][ReportMainStreamTask] aicpuKernelTaskId is larger than u32.");
        return;
    }
    MsprofAdditionalInfo reporterData{};
    reporterData.level     = MSPROF_REPORT_AICPU_LEVEL;
    reporterData.type      = MSPROF_REPORT_AICPU_HCCL_FLAG_TASK;
    reporterData.threadId  = cachedTid_;
    reporterData.dataLen   = sizeof(MsprofAicpuHcclMainStreamTask);
    reporterData.timeStamp = ProfGetCurCpuTimestampLite();
    auto *flagtask         = reinterpret_cast<MsprofAicpuHcclMainStreamTask *>(reporterData.data);
    flagtask->taskId       = static_cast<uint16_t>(flagTaskInfo.taskId >> 16);
    flagtask->streamId     = static_cast<uint16_t>(flagTaskInfo.taskId);
    flagtask->type         = flagTaskInfo.type;
    uint32_t aicpuKernelTaskIdLow32 = static_cast<uint32_t>(aicpuKernelTaskId);
    flagtask->aicpuTaskId   = static_cast<uint16_t>(aicpuKernelTaskIdLow32 >> 16);
    flagtask->aicpuStreamId = static_cast<uint16_t>(aicpuKernelTaskIdLow32);
    if (LIKELY(HcclCheckLogLevel(HCCL_LOG_INFO) == 0)) {
        HCCL_INFO("[NewProfilingHandlerLite][ReportMainStreamTask] streamId:%u, taskId:%u, type:%u,"
                  "aicpuStreamId:%u, aicpuTaskId:%u",
                  flagtask->streamId, flagtask->taskId, flagtask->type, flagtask->aicpuStreamId, flagtask->aicpuTaskId);
    }
    ReportAdditionInfo(reporterData);
}

void NewProfilingHandlerLite::ReportAdditionInfo(const MsprofAdditionalInfo& reporterData) const
{
    if (reportAdditionalInfo_(aging, &reporterData, sizeof(MsprofAdditionalInfo)) != 0) {
        HCCL_ERROR("[NewProfilingHandlerLite] ReportAdditionalInfo failed.");
    }
}

bool NewProfilingHandlerLite::FillBatchReporterData(uint32_t batchId, const MsprofAicpuHcclTaskInfo *taskInfos,
    MsprofAdditionalInfo &addInfo) const
{
    addInfo.level     = MSPROF_REPORT_AICPU_LEVEL;
    addInfo.type      = MSPROF_REPORT_AICPU_MC2_BATCH_HCCL_INFO;
    addInfo.threadId  = cachedTid_;
    addInfo.timeStamp = 0;
    addInfo.dataLen   = sizeof(MsprofAicpuHcclTaskInfo) * batchId;
    s32 sret = memcpy_s(addInfo.data, sizeof(addInfo.data), taskInfos, addInfo.dataLen);
    if (sret != 0) {
        HCCL_WARNING("[NewProfilingHandlerLite][FillBatchReporterData] memcpy failed, sret[%d]", sret);
        return false;
    }
    return true;
}

bool NewProfilingHandlerLite::ReportBatchAddInfo(uint32_t batchId, const MsprofAicpuHcclTaskInfo *taskInfos,
    MsprofAdditionalInfo *addInfoVec, uint32_t &addInfoIndx, uint32_t maxBatchNum, bool isLastBatch) const
{
    if (!FillBatchReporterData(batchId, taskInfos, addInfoVec[addInfoIndx])) { return false; }
    addInfoIndx++;
    if (addInfoIndx == maxBatchNum || isLastBatch) {
        if (reportBatchAdditionalInfo_(aging, addInfoVec, addInfoIndx * sizeof(MsprofAdditionalInfo)) != 0) {
            HCCL_WARNING("[NewProfilingHandlerLite][ReportStreamTaskDetails] reportBatchAdditionalInfo failed");
            return false;
        }
        addInfoIndx = 0;
    }
    return true;
}

void NewProfilingHandlerLite::UpdateProfSwitch()
{
    IsL1fromOffToOn();
    IsProfSwitchOn(ProfilingLevel::L0);
    IsProfSwitchOn(ProfilingLevel::L1);
}

bool NewProfilingHandlerLite::IsProfOn(uint64_t feature) const
{
    if (MsprofReportBatchAdditionalInfo == nullptr) {
        if (AdprofCheckFeatureIsOn == nullptr) {
            return false;
        }
        return AdprofCheckFeatureIsOn(feature) > 0;
    } else {
        if (feature == ADPROF_TASK_TIME_L1) {
            return enableHcclL1_;
        } else if (feature == ADPROF_TASK_TIME_L0) {
            return enableHcclL0_;
        }
    }
 
    return false;
}

bool NewProfilingHandlerLite::IsProfSwitchOn(ProfilingLevel level)
{
    bool res = false;
    if (level == ProfilingLevel::L0) {
        res           = IsProfOn(ADPROF_TASK_TIME_L0);
        enableHcclL0_ = res;
    } else if (level == ProfilingLevel::L1) {
        res           = IsProfOn(ADPROF_TASK_TIME_L1);
        enableHcclL1_ = res;
    }
    return res;
}

bool NewProfilingHandlerLite::IsL1fromOffToOn()
{
    if (((!GetProfL1State()) && IsProfSwitchOn(ProfilingLevel::L1))) {
        HCCL_INFO("Profiling L1 switch form off to on.");
        return true;
    }
    return false;
}

void NewProfilingHandlerLite::SetProL1On(bool val)
{
    HCCL_INFO("[%s] val = [%d]", __func__, val);
    enableHcclL1_ = val;
}
 
void NewProfilingHandlerLite::SetProL0On(bool val)
{
    HCCL_INFO("[%s] val = [%d]", __func__, val);
    enableHcclL0_ = val;
}

uint64_t NewProfilingHandlerLite::GetProfHashId(const char *name, uint32_t len) const
{
    if (name == nullptr || len == 0) {
        HCCL_WARNING("HashData is empty.  name:%s, len:%u", name, len);
        return INVALID_U64;
    }
    return getProfHashId_(name, len);
}

uint64_t NewProfilingHandlerLite::GetCachedAlgTypeHashId() const
{
    auto it = algTypeHashCache_.find(static_cast<u8>(AlgTypeVal::ALG_TYPE_NOT_SPECIFIED));
    return (it != algTypeHashCache_.end()) ? it->second : INVALID_U64;
}

void NewProfilingHandlerLite::GetTaskDetailInfosFromNewTaskInfo(
    const NewTaskInfo *it, MsprofAicpuHcclTaskInfo &taskDetailsInfos) const
{
    if (!it->IsTaskTypeValid()) {
        HCCL_WARNING("[NewProfilingHandlerLite] invalid taskType[%u], skip task detail", it->taskType);
        return;
    }

    auto cacheIt = taskTypeHashCache_.find(static_cast<uint32_t>(it->taskType));
    taskDetailsInfos.itemId = (cacheIt != taskTypeHashCache_.end()) ? cacheIt->second : INVALID_U64;

    if (it->dfxOpInfo != INVALID_U64) {
        auto *opInfo = reinterpret_cast<const NewDfxOpInfo*>(it->dfxOpInfo);
        auto opTypeCclTagIt = opTypeHashCache_.find(opInfo->opType);
        taskDetailsInfos.cclTag = (opTypeCclTagIt != opTypeHashCache_.end()) ? opTypeCclTagIt->second : INVALID_U64;
        taskDetailsInfos.remoteRank = INVALID_U32;
        if (cachedChannelRemoteRankIdMap_ != nullptr && it->channelHandle != INVALID_U64) {
            auto rankIt = cachedChannelRemoteRankIdMap_->find(it->channelHandle);
            if (rankIt != cachedChannelRemoteRankIdMap_->end()) {
                taskDetailsInfos.remoteRank = rankIt->second;
            }
        }
    } else {
        taskDetailsInfos.cclTag = INVALID_U64;
        taskDetailsInfos.remoteRank = INVALID_U32;
    }
    taskDetailsInfos.groupName = cachedGroupName_;
    taskDetailsInfos.localRank = cachedLocalRank_;
    taskDetailsInfos.rankSize  = cachedRankSize_;
    taskDetailsInfos.stage     = 0;
    taskDetailsInfos.timeStamp = ProfGetCurCpuTimestampLite();
    taskDetailsInfos.durationEstimated = 0;

    if (it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_REDUCE_INLINE)) {
        taskDetailsInfos.notifyID = it->taskPara.Reduce.notifyId;
        taskDetailsInfos.srcAddr  = it->taskPara.Reduce.srcAddr;
        taskDetailsInfos.dstAddr  = it->taskPara.Reduce.dstAddr;
        taskDetailsInfos.dataSize = static_cast<uint64_t>(it->taskPara.Reduce.size);
        taskDetailsInfos.linkType = it->linkType;
        taskDetailsInfos.opType   = it->taskPara.Reduce.reduceOp;
    } else if (it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_SDMA)
               || it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_RDMA)) {
        taskDetailsInfos.linkType = it->linkType;
        taskDetailsInfos.opType   = 0;
        taskDetailsInfos.notifyID = INVALID_U64;
        void* sqePtr = reinterpret_cast<void*>(it->taskPara.Dma.sqeAddr);
        if (sqePtr != nullptr) {
            auto* header = reinterpret_cast<Hccl::Rt91095StarsSqeHeader*>(sqePtr);
            if (static_cast<Hccl::Rt91095StarsSqeType>(header->type) == Hccl::Rt91095StarsSqeType::RT_91095_SQE_TYPE_SDMA) {
                auto* dmaSqe = reinterpret_cast<Hccl::Rt91095StarsMemcpySqe*>(sqePtr);
                taskDetailsInfos.srcAddr  = (static_cast<u64>(dmaSqe->u.strideMode0.srcAddrHigh) << 32)
                                          | dmaSqe->u.strideMode0.srcAddrLow;
                taskDetailsInfos.dstAddr  = (static_cast<u64>(dmaSqe->u.strideMode0.dstAddrHigh) << 32)
                                          | dmaSqe->u.strideMode0.dstAddrLow;
                taskDetailsInfos.dataSize = dmaSqe->u.strideMode0.lengthMove;
            }
        }
        // [PROFILING-LITE-UNAVAIL] SDMA/RDMA: notifyID 无法从 Rt91095StarsMemcpySqe 中获取（SQE 无此字段）；
        // 纯搬移不涉及 notify，与 legacy 一致赋值为 INVALID
    } else if (it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_UB)
               || it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_UB_INLINE_WRITE)
               || it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_UB_REDUCE_INLINE)
               || it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_WRITE_WITH_NOTIFY)
               || it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_WRITE_REDUCE_WITH_NOTIFY)) {
        taskDetailsInfos.notifyID = it->taskPara.ubDma.notifyId;
        taskDetailsInfos.srcAddr  = it->taskPara.ubDma.srcAddr;
        taskDetailsInfos.dstAddr  = it->taskPara.ubDma.dstAddr;
        taskDetailsInfos.dataSize = static_cast<uint64_t>(it->taskPara.ubDma.size);
        taskDetailsInfos.linkType = it->linkType;
        if (it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_UB_REDUCE_INLINE)
            || it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_WRITE_REDUCE_WITH_NOTIFY)) {
            taskDetailsInfos.opType = it->taskPara.Reduce.reduceOp;
        } else {
            taskDetailsInfos.opType = 0;
        }
    } else if (it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_NOTIFY_RECORD)
               || it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_NOTIFY_WAIT)) {
        taskDetailsInfos.linkType = it->linkType;
        taskDetailsInfos.notifyID = INVALID_U64;
        void* sqePtr = reinterpret_cast<void*>(it->taskPara.Notify.sqeAddr);
        if (sqePtr != nullptr) {
            auto* header = reinterpret_cast<Hccl::Rt91095StarsSqeHeader*>(sqePtr);
            if (static_cast<Hccl::Rt91095StarsSqeType>(header->type) == Hccl::Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_RECORD
                || static_cast<Hccl::Rt91095StarsSqeType>(header->type) == Hccl::Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_WAIT) {
                auto* notifySqe = reinterpret_cast<Hccl::Rt91095StarsNotifySqe*>(sqePtr);
                taskDetailsInfos.notifyID = notifySqe->notifyId;
            }
        }
    } else if (it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_SEND_NOTIFY)
               || it->taskType == static_cast<u8>(TaskParamTypeVal::TASK_SEND_PAYLOAD)) {
        // 注：legacy ProfilingHandlerLite::FillTaskParamDetails 对 SEND_NOTIFY/SEND_PAYLOAD 同样走 default:break，无赋值
        taskDetailsInfos.linkType = it->linkType;
        taskDetailsInfos.notifyID = INVALID_U64;
    } else {
        // TASK_CCU / TASK_AICPU_KERNEL / TASK_AICPU_REDUCE / TASK_AIV /
        // TASK_DPU_KERNEL / TASK_DPU_THREAD_FENCE / TASK_DPU_CHANNEL_FENCE /
        // TASK_DPU_INLINE_WRITE / TASK_DPU_NOTIFY_WAIT / TASK_DPU_WRITE_WITH_NOTIFY
        // 注：legacy ProfilingHandlerLite::FillTaskParamDetails 对这些类型同样走 default:break，无赋值
        taskDetailsInfos.linkType = it->linkType;
        taskDetailsInfos.notifyID = INVALID_U64;
    }

    taskDetailsInfos.taskId       = it->taskId;
    taskDetailsInfos.streamId     = it->sqId;
    taskDetailsInfos.planeID      = 0;
    if (it->dfxOpInfo != INVALID_U64) {
        taskDetailsInfos.dataType = reinterpret_cast<const NewDfxOpInfo*>(it->dfxOpInfo)->dataType;
    }
    taskDetailsInfos.transportType    = static_cast<int32_t>(NewTransportType::NEW_TRANSPORT_TYPE_UB);
    if (taskDetailsInfos.remoteRank == INVALID_VALUE_RANKID) {
        taskDetailsInfos.transportType = static_cast<int32_t>(NewTransportType::NEW_TRANSPORT_TYPE_LOCAL);
        taskDetailsInfos.remoteRank = taskDetailsInfos.localRank;
    }
    taskDetailsInfos.rdmaType     = 0;
    taskDetailsInfos.role         = static_cast<uint32_t>(NewTaskRole::NEW_TASK_ROLE_DST);
    taskDetailsInfos.workFlowMode = static_cast<uint32_t>(NewWorkflowMode::NEW_WORKFLOW_MODE_OP_BASE);
}

void NewProfilingHandlerLite::ReportStreamTaskDetailsLog(TaskInfoCircularQueue &taskQueue) const
{
    if (LIKELY(HcclCheckLogLevel(HCCL_LOG_INFO) == 0)) {
        return;
    }
    u16 begin = taskQueue.GetBegin();
    u16 count = taskQueue.GetCount();
    for (u16 idx = begin, i = 0; i < count; idx = (idx + 1) % TaskInfoCircularQueue::GetCapacity(), i++) {
        NewTaskInfo *ptr = taskQueue.GetSlot(idx);
        if (ptr == nullptr) {
            continue;
        }
        HCCL_INFO("[NewProfilingHandlerLite] DumpTaskDetails sqId:%u, taskId:%u, taskType:%u",
            ptr->sqId, ptr->taskId, ptr->taskType);
    }
}

void NewProfilingHandlerLite::ReportStreamTaskDetails(TaskInfoCircularQueue &taskQueue) const
{
    u16 begin = taskQueue.GetBegin();
    u16 count = taskQueue.GetCount();
    if (taskQueue.IsEmpty()) {
        return;
    }

    ReportStreamTaskDetailsLog(taskQueue);

    MsprofAicpuHcclTaskInfo taskInfos[HCCLINFO_REPORT_BATCH_NUM] = {};
    bool isSupportBatchReport = (reportBatchAdditionalInfo_ != nullptr);
    constexpr int32_t MAX_BATCH_REPORT_NUM = 512;
    MsprofAdditionalInfo addInfoVec[MAX_BATCH_REPORT_NUM] = {};
    uint32_t addInfoIndx = 0;
    uint32_t batchId = 0;
    u32 totalTasks = 0;
    u32 reportedTasks = 0;

    for (u16 idx = begin, i = 0; i < count; idx = (idx + 1) % TaskInfoCircularQueue::GetCapacity(), i++) {
        totalTasks++;
    }

    for (u16 idx = begin, i = 0; i < count; idx = (idx + 1) % TaskInfoCircularQueue::GetCapacity(), i++) {
        NewTaskInfo *ptr = taskQueue.GetSlot(idx);
        if (ptr == nullptr) {
            continue;
        }
        GetTaskDetailInfosFromNewTaskInfo(ptr, taskInfos[batchId++]);
        reportedTasks++;
        if (batchId == HCCLINFO_REPORT_BATCH_NUM || reportedTasks == totalTasks) {
            if (!isSupportBatchReport) {
                MsprofAdditionalInfo reporterData{};
                if (!FillBatchReporterData(batchId, taskInfos, reporterData)) { return; }
                ReportAdditionInfo(reporterData);
            } else {
                if (!ReportBatchAddInfo(batchId, taskInfos, addInfoVec, addInfoIndx,
                                        MAX_BATCH_REPORT_NUM, reportedTasks == totalTasks)) { return; }
            }
            batchId = 0;
            memset_s(taskInfos, sizeof(taskInfos), 0, sizeof(taskInfos));
        }
    }
}

} // namespace Hccl
