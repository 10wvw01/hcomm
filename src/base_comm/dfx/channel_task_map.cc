/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "channel_task_map.h"
#include "log.h"

ChannelTaskMap &ChannelTaskMap::GetInstance()
{
    static ChannelTaskMap instance;
    return instance;
}

void ChannelTaskMap::Record(uint32_t sqId, uint32_t taskId, uint64_t channel)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto &taskMap = sqMap_[sqId];
    taskMap[taskId] = channel;
    if (taskMap.size() > MAX_ENTRIES_PER_SQ) {
        taskMap.erase(taskMap.begin());
    }
}

uint64_t ChannelTaskMap::Lookup(uint32_t sqId, uint32_t taskId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto sqIt = sqMap_.find(sqId);
    if (sqIt == sqMap_.end()) {
        HCCL_DEBUG("[ChannelTaskMap][Lookup] sqId[%u] not found", sqId);
        return UINT64_MAX;
    }
    auto taskIt = sqIt->second.find(taskId);
    if (taskIt == sqIt->second.end()) {
        HCCL_DEBUG("[ChannelTaskMap][Lookup] sqId[%u] taskId[%u] not found", sqId, taskId);
        return UINT64_MAX;
    }
    return taskIt->second;
}

void ChannelTaskMap::EraseSqId(uint32_t sqId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    sqMap_.erase(sqId);
}

void ChannelTaskMap::Clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    sqMap_.clear();
}
