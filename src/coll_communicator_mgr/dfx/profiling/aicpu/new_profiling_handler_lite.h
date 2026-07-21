/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef HCCL_NEWPROFILING_HANDLER_LITE_H
#define HCCL_NEWPROFILING_HANDLER_LITE_H

#include <vector>
#include <unordered_map>
#include "hccl/hccl_types.h"
#include "prof_common.h"
#include "aprof_pub.h"
#include "new_circular_queue.h"
#include "res_pub.h"

extern "C" {
__attribute__((weak)) int32_t MsprofReportBatchAdditionalInfo(uint32_t nonPersistantFlag, const VOID_PTR data, uint32_t length);
__attribute__((weak)) int32_t AdprofReportBatchAdditionalInfo(uint32_t nonPersistantFlag, const void *data, uint32_t length);
__attribute__((weak)) int32_t AdprofReportAdditionalInfo(uint32_t agingFlag, const void *data, uint32_t length);
__attribute__((weak)) int32_t MsprofReportAdditionalInfo(uint32_t nonPersistantFlag, const VOID_PTR data, uint32_t length);
__attribute__((weak)) int32_t AdprofCheckFeatureIsOn(uint64_t feature);
__attribute__((weak)) int32_t MsprofRegisterCallback(uint32_t moduleId, ProfCommandHandle handle);
__attribute__((weak)) uint64_t AdprofGetHashId(const char *hashInfo, size_t length);
__attribute__((weak)) uint64_t MsprofStr2Id(const char *hashInfo, size_t length);
};

namespace aicpu {
#ifndef AICPU_STATUS_T_DEFINED
#define AICPU_STATUS_T_DEFINED
enum status_t : uint8_t { AICPU_ERROR_NONE = 0, AICPU_ERROR_FAILED = 1 };
#endif
status_t __attribute__((weak)) GetTaskAndStreamId(uint64_t &taskId, uint32_t &streamId);
}
 
namespace Hccl {
#ifndef HCCL_MAIN_STREAM_TASK_TYPE_DEFINED
#define HCCL_MAIN_STREAM_TASK_TYPE_DEFINED
enum MainStreamTaskType : uint8_t { HEAD = 0, TAIL = 1 };
#endif

#ifndef HCCL_PROFILING_LEVEL_DEFINED
#define HCCL_PROFILING_LEVEL_DEFINED
enum ProfilingLevel : uint8_t { L0 = 0, L1 = 1 };
#endif

#ifndef HCCL_FLAG_TASK_INFO_DEFINED
#define HCCL_FLAG_TASK_INFO_DEFINED
struct FlagTaskInfo {
    uint32_t           taskId;
    MainStreamTaskType type;
};
#endif

class NewProfilingHandlerLite {
public:
    ~NewProfilingHandlerLite();
    NewProfilingHandlerLite(const NewProfilingHandlerLite &that)                   = delete;
    NewProfilingHandlerLite        &operator=(const NewProfilingHandlerLite &that) = delete;
    static NewProfilingHandlerLite &GetInstance();
    HcclResult                   Init();
    void                         ReportHcclOpInfo(const NewDfxOpInfo &opInfo) const;
    void                         ReportMainStreamTask(const FlagTaskInfo &flagTaskInfo) const;
    uint64_t                     GetCachedAlgTypeHashId() const;
    void                         UpdateProfSwitch();
    void                         SetProL0On(bool val);
    void                         SetProL1On(bool val);
    inline bool                  GetProfL0State() const { return enableHcclL0_; }
    inline bool                  GetProfL1State() const { return enableHcclL1_; }
    uint64_t                     GetProfHashId(const char *name, uint32_t len) const;

    void                         ReportStreamTaskDetails(TaskInfoCircularQueue &taskQueue) const;
    void                         ReportStreamTaskDetailsLog(TaskInfoCircularQueue &taskQueue) const;
    void                         SetCachedCommInfo(u64 groupName, u32 localRank, u32 rankSize);
    void                         SetCachedChannelRemoteRankIdMap(const std::unordered_map<u64, u32> *mapPtr);
    HcclResult                   SetCurrDfxOpInfo(const NewDfxOpInfo *dfxOpInfo);
    const NewDfxOpInfo          *GetCurrDfxOpInfo() const;

private:
    explicit NewProfilingHandlerLite();
    void ReportAdditionInfo(const MsprofAdditionalInfo& reporterData) const;

    bool IsProfOn(uint64_t feature) const;
    bool IsProfSwitchOn(ProfilingLevel level);
    bool IsL1fromOffToOn();
    bool FillBatchReporterData(uint32_t batchId, const MsprofAicpuHcclTaskInfo *taskInfos,
                               MsprofAdditionalInfo &addInfo) const;
    bool ReportBatchAddInfo(uint32_t batchId, const MsprofAicpuHcclTaskInfo *taskInfos,
                            MsprofAdditionalInfo *addInfoVec, uint32_t &addInfoIndx,
                            uint32_t maxBatchNum, bool isLastBatch) const;

    void GetTaskDetailInfosFromNewTaskInfo(const NewTaskInfo *it, MsprofAicpuHcclTaskInfo &taskDetailsInfos) const;

private:
    static NewProfilingHandlerLite instance_;
    bool                        enableHcclL0_{false};
    bool                        enableHcclL1_{false};
    bool                        initializedFlag_{false};
    uint64_t                    cachedGroupName_{INVALID_U64};
    u32                         cachedRankSize_{0};
    u32                         cachedLocalRank_{INVALID_U32};
    uint32_t                    cachedTid_{0};
    std::unordered_map<uint32_t, uint64_t> taskTypeHashCache_;
    std::unordered_map<u8, uint64_t> opTypeHashCache_;
    std::unordered_map<u8, uint64_t> algTypeHashCache_;
    uint64_t                    cachedAlgTypeHashId_{0};
    const std::unordered_map<u64, u32> *cachedChannelRemoteRankIdMap_{nullptr};
    const NewDfxOpInfo         *currDfxOpInfo_{nullptr};
    using ReportAdditionalInfoHandle = int32_t (*)(uint32_t, const void*, uint32_t);
    ReportAdditionalInfoHandle reportAdditionalInfo_{nullptr};
    using ReportBatchAdditionalInfoHandle = int32_t (*)(uint32_t, const void*, uint32_t);
    ReportBatchAdditionalInfoHandle reportBatchAdditionalInfo_{nullptr};
    using GetProfHashIdHandle = uint64_t (*)(const char *, size_t);
    GetProfHashIdHandle getProfHashId_{nullptr};
};
} // namespace Hccl

#endif // HCCL_NEWPROFILING_HANDLER_LITE_H
