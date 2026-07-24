/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_TIMER_H
#define HCOMM_TIMER_H

#include <cstdint>
#include <string>
#include <vector>

#include "log.h"

namespace hcomm {

struct HcommTimerEntry {
    uint64_t startTime;
    uint64_t endTime;
    uint32_t timerLevel;
    std::string name;

    HcommTimerEntry(uint64_t startTime, uint32_t timerLevel, const std::string &name)
        : startTime(startTime),
          endTime(0),
          timerLevel(timerLevel),
          name(name)
    {
    }

    void PrintLog() const;
};

class HcommTimerEntries {
public:
    HcommTimerEntries();

    std::vector<HcommTimerEntry> &GetTimerEntries();
    void DumpTimerEntries();

private:
    std::vector<HcommTimerEntry> timerEntries_;
};

class HcommTimer {
public:
    explicit HcommTimer(const std::string &name);
    ~HcommTimer();

    static void SetEnabled(bool enabled);
    static bool IsEnabled();
    static HcommTimerEntries &GetTimerEntries();
    static void ReleaseTimerEntries();

private:
    static uint64_t GetCurTimestamp();

    static bool startTrack_;
    static uint32_t timerCounter_;
    static HcommTimerEntries *timerEntries_;

    size_t timerIdx_ = 0;
    bool active_ = false;
};

} // namespace hcomm

#define HCOMM_CURRENT_FUNCTION_LOCATION std::string(__FILE__) + ":" + std::string(__func__)
#define HCOMM_TIMER_IMPL(name, counter) hcomm::HcommTimer hcommTimer##counter(name)
#define HCOMM_TIMER_EXPAND(name, counter) HCOMM_TIMER_IMPL(name, counter)
#define HCOMM_TIMER(name) HCOMM_TIMER_EXPAND(name, __COUNTER__)
#define HCOMM_FUNCTION_TRACE_IMPL(counter) hcomm::HcommTimer hcommTimer##counter(HCOMM_CURRENT_FUNCTION_LOCATION)
#define HCOMM_FUNCTION_TRACE_EXPAND(counter) HCOMM_FUNCTION_TRACE_IMPL(counter)
#define HCOMM_FUNCTION_TRACE HCOMM_FUNCTION_TRACE_EXPAND(__COUNTER__)

#endif // HCOMM_TIMER_H
