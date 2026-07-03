/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "dev_cq_monitor_registry.h"
#include "log.h"

DevCqMonitorRegistry &DevCqMonitorRegistry::GetInstance()
{
    static DevCqMonitorRegistry instance;
    return instance;
}

void DevCqMonitorRegistry::Register(const DevCqEntry &entry)
{
    std::lock_guard<std::mutex> lock(mutex_);
    entries_[entry.channelHandle] = entry;
    HCCL_INFO("[DevCqMonitorRegistry][Register] channelHandle[0x%llx], kind[%u], cqn[%u], cqVa[0x%llx]",
        entry.channelHandle, static_cast<uint32_t>(entry.channelKind), entry.cqn, entry.cqVa);
}

void DevCqMonitorRegistry::Unregister(uint64_t channelHandle)
{
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.erase(channelHandle);
    HCCL_DEBUG("[DevCqMonitorRegistry][Unregister] channelHandle[0x%llx]", channelHandle);
}

std::vector<DevCqEntry> DevCqMonitorRegistry::GetAll() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<DevCqEntry> result;
    result.reserve(entries_.size());
    for (const auto &pair : entries_) {
        result.push_back(pair.second);
    }
    return result;
}
