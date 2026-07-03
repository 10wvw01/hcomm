/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "host_task_id_mgr.h"
#include "log.h"

HostTaskIdMgr &HostTaskIdMgr::GetInstance()
{
    static HostTaskIdMgr instance;
    return instance;
}

uint32_t HostTaskIdMgr::Register(uint64_t channelHandle, uint64_t wrId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    uint32_t taskId = nextTaskId_++;
    taskMap_[{channelHandle, wrId}] = taskId;
    return taskId;
}

bool HostTaskIdMgr::GetTaskId(uint64_t channelHandle, uint64_t wrId, uint32_t &taskId) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = taskMap_.find({channelHandle, wrId});
    if (it == taskMap_.end()) {
        return false;
    }
    taskId = it->second;
    return true;
}

void HostTaskIdMgr::RemoveByChannel(uint64_t channelHandle)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = taskMap_.begin(); it != taskMap_.end();) {
        if (it->first.channelHandle == channelHandle) {
            it = taskMap_.erase(it);
        } else {
            ++it;
        }
    }
}

void HostTaskIdMgr::RemoveByWrId(uint64_t channelHandle, uint64_t wrId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    taskMap_.erase({channelHandle, wrId});
}
