/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "new_profiling_reporter_lite.h"
#include "aicpu_ts_thread.h"

namespace Hccl {
NewProfilingReporterLite::NewProfilingReporterLite(NewProfilingHandlerLite *profilingHandlerLite)
    : profilingHandlerLite_(profilingHandlerLite)
{
}

NewProfilingReporterLite::~NewProfilingReporterLite()
{
}

HcclResult NewProfilingReporterLite::Init()
{
    if (initializedFlag_) {
        return HCCL_SUCCESS;
    }
    if (UNLIKELY(profilingHandlerLite_ == nullptr)) {
        HCCL_ERROR("[NewProfilingReporterLite][Init] profilingHandlerLite is nullptr.");
        return HCCL_E_PTR;
    }
    initializedFlag_ = true;
    return HCCL_SUCCESS;
}

void NewProfilingReporterLite::ReportStreamTask(TaskInfoCircularQueue *taskQueue)
{
    if (taskQueue == nullptr) {
        return;
    }
    if (!profilingHandlerLite_->GetProfL1State()) {
        taskQueue->MarkReported(); // L1关闭时跳过上报，但仍需标记已读，防止L1重新开启后重复上报
        return;
    }
    profilingHandlerLite_->ReportStreamTaskDetails(*taskQueue);
    taskQueue->MarkReported(); // 将队列begin推到end，标记已上报的task为已读，下次只遍历新增task
}

void NewProfilingReporterLite::ReportAllTasksLog(const std::vector<hccl::Thread*> &threads) const
{
    if (LIKELY(HcclCheckLogLevel(HCCL_LOG_INFO) == 0)) {
        return;
    }
    for (auto *thread : threads) {
        auto *aicpuThread = static_cast<hccl::AicpuTsThread *>(thread);
        if (aicpuThread == nullptr) {
            continue;
        }
        auto *taskQueue = aicpuThread->GetTaskInfos();
        if (taskQueue == nullptr || taskQueue->IsEmpty()) {
            continue;
        }
        profilingHandlerLite_->ReportStreamTaskDetailsLog(*taskQueue);
    }
}

void NewProfilingReporterLite::ReportAllTasks(const std::vector<hccl::Thread*> &threads)
{
    ReportAllTasksLog(threads);
    if (!profilingHandlerLite_->GetProfL1State()) {
        HCCL_DEBUG("[NewProfilingReporterLite][ReportAllTasks] L1 is off, MarkReported and skip report.");
        for (auto *thread : threads) {
            auto *aicpuThread = static_cast<hccl::AicpuTsThread *>(thread);
            if (aicpuThread == nullptr) {
                continue;
            }
            auto *taskQueue = aicpuThread->GetTaskInfos();
            if (taskQueue != nullptr) {
                taskQueue->MarkReported(); // L1关闭时跳过上报，但仍需标记已读，防止L1重新开启后重复上报关闭期间的task
            }
        }
        return;
    }

    for (auto *thread : threads) {
        auto *aicpuThread = static_cast<hccl::AicpuTsThread *>(thread);
        if (aicpuThread == nullptr) {
            continue;
        }
        ReportStreamTask(aicpuThread->GetTaskInfos());
    }
}

void NewProfilingReporterLite::UpdateProfStat()
{
    profilingHandlerLite_->UpdateProfSwitch();
}

} // namespace Hccl
