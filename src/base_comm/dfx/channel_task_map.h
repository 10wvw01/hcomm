/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef CHANNEL_TASK_MAP_H
#define CHANNEL_TASK_MAP_H

#include <cstdint>
#include <map>
#include <mutex>
#include <unordered_map>
#include "stream_lite.h"

class ChannelTaskMap {
public:
    static ChannelTaskMap &GetInstance();

    void Record(uint32_t sqId, uint32_t taskId, uint64_t channel);
    uint64_t Lookup(uint32_t sqId, uint32_t taskId);
    void EraseSqId(uint32_t sqId);
    void Clear();

private:
    ChannelTaskMap() = default;
    ~ChannelTaskMap() = default;
    ChannelTaskMap(const ChannelTaskMap &) = delete;
    ChannelTaskMap &operator=(const ChannelTaskMap &) = delete;

    static constexpr size_t MAX_ENTRIES_PER_SQ = 2176;

    std::mutex mutex_;
    std::unordered_map<uint32_t, std::map<uint32_t, uint64_t>> sqMap_;
};

class TaskChannelRecorder {
public:
    TaskChannelRecorder(const Hccl::StreamLite &streamLite, uint64_t channel)
        : streamLite_(streamLite), channel_(channel),
          taskIdBegin_(streamLite_.GetRtsq()->GetTaskId()) {}

    ~TaskChannelRecorder()
    {
        uint32_t taskIdEnd = streamLite_.GetRtsq()->GetTaskId();
        uint32_t sqId = streamLite_.GetSqId();
        for (uint32_t t = taskIdBegin_; t < taskIdEnd; t++) {
            ChannelTaskMap::GetInstance().Record(sqId, t, channel_);
        }
    }

private:
    const Hccl::StreamLite &streamLite_;
    uint64_t channel_;
    uint32_t taskIdBegin_;
};

#endif
