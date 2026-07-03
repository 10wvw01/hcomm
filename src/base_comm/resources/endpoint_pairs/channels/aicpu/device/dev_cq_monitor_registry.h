/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef DEV_CQ_MONITOR_REGISTRY_H
#define DEV_CQ_MONITOR_REGISTRY_H

#include <cstdint>
#include <vector>
#include <unordered_map>
#include <mutex>
#include "channel.h"

struct DevCqEntry {
    uint64_t channelHandle;
    hcomm::HcommChannelKind channelKind;
    uint32_t cqn;
    uint64_t cqVa;
    uint32_t cqeSize;
    uint32_t cqDepth;
    uint64_t headAddr;
    uint64_t tailAddr;
};

class DevCqMonitorRegistry {
public:
    static DevCqMonitorRegistry &GetInstance();

    void Register(const DevCqEntry &entry);
    void Unregister(uint64_t channelHandle);
    std::vector<DevCqEntry> GetAll() const;

private:
    DevCqMonitorRegistry() = default;
    ~DevCqMonitorRegistry() = default;
    DevCqMonitorRegistry(const DevCqMonitorRegistry &) = delete;
    DevCqMonitorRegistry &operator=(const DevCqMonitorRegistry &) = delete;

    mutable std::mutex mutex_;
    std::unordered_map<uint64_t, DevCqEntry> entries_;
};

#endif
