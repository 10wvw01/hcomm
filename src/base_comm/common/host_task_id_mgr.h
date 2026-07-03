/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HOST_TASK_ID_MGR_H
#define HOST_TASK_ID_MGR_H

#include <cstdint>
#include <unordered_map>
#include <mutex>

class HostTaskIdMgr {
public:
    static HostTaskIdMgr &GetInstance();

    uint32_t Register(uint64_t channelHandle, uint64_t wrId);
    bool GetTaskId(uint64_t channelHandle, uint64_t wrId, uint32_t &taskId) const;
    void RemoveByChannel(uint64_t channelHandle);
    void RemoveByWrId(uint64_t channelHandle, uint64_t wrId);

private:
    HostTaskIdMgr() = default;
    ~HostTaskIdMgr() = default;
    HostTaskIdMgr(const HostTaskIdMgr &) = delete;
    HostTaskIdMgr &operator=(const HostTaskIdMgr &) = delete;

    struct ChannelWrKey {
        uint64_t channelHandle;
        uint64_t wrId;
        bool operator==(const ChannelWrKey &o) const
        {
            return channelHandle == o.channelHandle && wrId == o.wrId;
        }
    };

    struct ChannelWrKeyHash {
        size_t operator()(const ChannelWrKey &k) const
        {
            return std::hash<uint64_t>()(k.channelHandle) ^ (std::hash<uint64_t>()(k.wrId) << 1U);
        }
    };

    mutable std::mutex mutex_;
    std::unordered_map<ChannelWrKey, uint32_t, ChannelWrKeyHash> taskMap_;
    uint32_t nextTaskId_{1};
};

#endif
