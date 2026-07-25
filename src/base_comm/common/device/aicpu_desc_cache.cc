/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "aicpu_desc_cache.h"

#include <algorithm>
#include <utility>

namespace hcomm {

bool AicpuDescCacheSignature::operator==(const AicpuDescCacheSignature &other) const
{
    return kind == other.kind && resource == other.resource && dataSize == other.dataSize && attr0 == other.attr0
           && attr1 == other.attr1 && attr2 == other.attr2 && attr3 == other.attr3;
}

AicpuDescCache &AicpuDescCache::GetInstance()
{
    static thread_local AicpuDescCache cache;
    return cache;
}

bool AicpuDescCache::Begin(uint32_t repeatCount)
{
    Reset();
    repeatCount_ = repeatCount;
    sessionActive_ = repeatCount > 1;
    return true;
}

bool AicpuDescCache::BeginRound(uint32_t roundIndex)
{
    if (!sessionActive_) {
        return true;
    }
    if (mode_ != Mode::INACTIVE || roundIndex != nextRoundIndex_ || roundIndex >= repeatCount_) {
        Disable();
        return false;
    }

    replayCursor_ = 0;
    udmaDataSinceDoorbell_ = false;
    udmaDoorbellSuppressed_ = false;
    if (roundIndex == 0) {
        entries_.clear();
        mode_ = Mode::CAPTURE;
    } else if (entries_.empty()) {
        Disable();
        return false;
    } else {
        mode_ = Mode::REPLAY;
    }
    return true;
}

bool AicpuDescCache::EndRound()
{
    if (!sessionActive_) {
        return true;
    }
    bool valid = true;
    if (mode_ == Mode::CAPTURE) {
        valid = !entries_.empty() && !udmaDataSinceDoorbell_;
    } else if (mode_ == Mode::REPLAY) {
        valid = replayCursor_ == entries_.size() && !udmaDataSinceDoorbell_;
    } else if (mode_ == Mode::DISABLED) {
        valid = false;
    } else {
        valid = false;
    }

    if (!valid) {
        Disable();
        return false;
    }
    mode_ = Mode::INACTIVE;
    ++nextRoundIndex_;
    return true;
}

void AicpuDescCache::End()
{
    Reset();
}

void AicpuDescCache::Abort()
{
    Reset();
}

bool AicpuDescCache::IsCaptureRound() const
{
    return sessionActive_ && mode_ == Mode::CAPTURE;
}

bool AicpuDescCache::IsReplayRound() const
{
    return sessionActive_ && mode_ == Mode::REPLAY;
}

bool AicpuDescCache::IsEnabled() const
{
    return sessionActive_ && mode_ != Mode::DISABLED;
}

AicpuDescCacheEntry *AicpuDescCache::TryReplay(const AicpuDescCacheSignature &signature)
{
    if (!IsReplayRound()) {
        return nullptr;
    }
    if (replayCursor_ >= entries_.size() || !(entries_[replayCursor_].signature == signature)) {
        Disable();
        return nullptr;
    }

    AicpuDescCacheEntry *entry = &entries_[replayCursor_++];
    if (IsUdmaDataEntry(signature.kind)) {
        udmaDataSinceDoorbell_ = true;
    }
    return entry;
}

void AicpuDescCache::CaptureRtsqSqe(const AicpuDescCacheSignature &signature, const uint8_t *sqe)
{
    if (!IsCaptureRound() || sqe == nullptr) {
        return;
    }
    AicpuDescCacheEntry entry{};
    entry.signature = signature;
    std::copy_n(sqe, AICPU_RTSQ_SQE_SIZE, entry.rtsqSqe.begin());
    entries_.push_back(std::move(entry));
}

void AicpuDescCache::CaptureUdmaWqes(const AicpuDescCacheSignature &signature, std::vector<AicpuUdmaWqeTemplate> &&wqes)
{
    if (!IsCaptureRound()) {
        return;
    }
    if (wqes.empty()) {
        Disable();
        return;
    }
    AicpuDescCacheEntry entry{};
    entry.signature = signature;
    entry.udmaWqes = std::move(wqes);
    entries_.push_back(std::move(entry));
    udmaDataSinceDoorbell_ = true;
}

bool AicpuDescCache::ShouldCacheUdmaDoorbell() const
{
    return (IsCaptureRound() || IsReplayRound()) && udmaDataSinceDoorbell_ && !udmaDoorbellSuppressed_;
}

void AicpuDescCache::SuppressUdmaDoorbell()
{
    if (IsCaptureRound() || IsReplayRound()) {
        udmaDoorbellSuppressed_ = true;
    }
}

void AicpuDescCache::FinishUdmaDoorbell()
{
    udmaDataSinceDoorbell_ = false;
    udmaDoorbellSuppressed_ = false;
}

void AicpuDescCache::Disable()
{
    if (sessionActive_) {
        mode_ = Mode::DISABLED;
        udmaDataSinceDoorbell_ = false;
        udmaDoorbellSuppressed_ = false;
    }
}

std::size_t AicpuDescCache::GetEntryCount() const
{
    return entries_.size();
}

std::size_t AicpuDescCache::GetReplayCursor() const
{
    return replayCursor_;
}

void AicpuDescCache::Reset()
{
    mode_ = Mode::INACTIVE;
    sessionActive_ = false;
    udmaDataSinceDoorbell_ = false;
    udmaDoorbellSuppressed_ = false;
    repeatCount_ = 0;
    nextRoundIndex_ = 0;
    replayCursor_ = 0;
    entries_.clear();
}

bool AicpuDescCache::IsUdmaDataEntry(AicpuDescCacheEntryKind kind)
{
    return kind >= AicpuDescCacheEntryKind::UDMA_READ && kind <= AicpuDescCacheEntryKind::UDMA_WRITE_REDUCE_WITH_NOTIFY;
}

} // namespace hcomm
