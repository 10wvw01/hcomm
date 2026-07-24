/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hcomm_timer.h"

#include <ctime>

namespace Hccl {}

namespace hcomm {

using namespace Hccl;

namespace {
    constexpr size_t TIMER_ENTRY_RESERVE_SIZE = 20000;
    constexpr uint64_t NANOSECONDS_PER_SECOND = 1000000000ULL;
} // namespace

bool HcommTimer::startTrack_ = false;
uint32_t HcommTimer::timerCounter_ = 0;
HcommTimerEntries *HcommTimer::timerEntries_ = nullptr;

void HcommTimerEntry::PrintLog() const
{
    const uint64_t elapsedNano = endTime - startTime;
    HCCL_ERROR("TIMER: Level: %u, Timer: %s, Start: %llu, End: %llu, Duration: %llu ns", timerLevel, name.c_str(),
        static_cast<unsigned long long>(startTime), static_cast<unsigned long long>(endTime),
        static_cast<unsigned long long>(elapsedNano));
}

HcommTimerEntries::HcommTimerEntries()
{
    timerEntries_.reserve(TIMER_ENTRY_RESERVE_SIZE);
}

std::vector<HcommTimerEntry> &HcommTimerEntries::GetTimerEntries()
{
    return timerEntries_;
}

void HcommTimerEntries::DumpTimerEntries()
{
    HCCL_ERROR("DumpTimerEntries: timerEntries.size=%zu", timerEntries_.size());
    for (const auto &entry : timerEntries_) {
        entry.PrintLog();
    }
    timerEntries_.clear();
}

HcommTimer::HcommTimer(const std::string &name)
{
    if (!startTrack_) {
        return;
    }

    ++timerCounter_;
    timerIdx_ = GetTimerEntries().GetTimerEntries().size();
    GetTimerEntries().GetTimerEntries().emplace_back(GetCurTimestamp(), timerCounter_, name);
    active_ = true;
}

HcommTimer::~HcommTimer()
{
    if (!active_ || timerIdx_ >= GetTimerEntries().GetTimerEntries().size()) {
        return;
    }

    GetTimerEntries().GetTimerEntries()[timerIdx_].endTime = GetCurTimestamp();
    --timerCounter_;
}

void HcommTimer::SetEnabled(bool enabled)
{
    startTrack_ = enabled;
}

bool HcommTimer::IsEnabled()
{
    return startTrack_;
}

HcommTimerEntries &HcommTimer::GetTimerEntries()
{
    if (timerEntries_ == nullptr) {
        timerEntries_ = new HcommTimerEntries();
    }
    return *timerEntries_;
}

void HcommTimer::ReleaseTimerEntries()
{
    delete timerEntries_;
    timerEntries_ = nullptr;
}

uint64_t HcommTimer::GetCurTimestamp()
{
    struct timespec timestamp = {};
    (void)clock_gettime(CLOCK_MONOTONIC, &timestamp);
    return static_cast<uint64_t>(timestamp.tv_sec) * NANOSECONDS_PER_SECOND + static_cast<uint64_t>(timestamp.tv_nsec);
}

} // namespace hcomm
