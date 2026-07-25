/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef HCOMM_AICPU_DESC_CACHE_H
#define HCOMM_AICPU_DESC_CACHE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hcomm {

constexpr std::size_t AICPU_RTSQ_SQE_SIZE = 64;
constexpr std::size_t AICPU_UDMA_WQE_MAX_SIZE = 128;

enum class AicpuDescCacheEntryKind : uint8_t {
    SDMA_COPY = 0,
    SDMA_REDUCE,
    UDMA_READ,
    UDMA_READ_REDUCE,
    UDMA_WRITE,
    UDMA_WRITE_REDUCE,
    UDMA_WRITE_WITH_NOTIFY,
    UDMA_WRITE_REDUCE_WITH_NOTIFY,
    UDMA_DOORBELL
};

struct AicpuDescCacheSignature {
    AicpuDescCacheEntryKind kind{AicpuDescCacheEntryKind::SDMA_COPY};
    uintptr_t resource{0};
    uint64_t dataSize{0};
    uint32_t attr0{0};
    uint32_t attr1{0};
    uint32_t attr2{0};
    uint32_t attr3{0};

    bool operator==(const AicpuDescCacheSignature &other) const;
};

struct AicpuUdmaWqeTemplate {
    std::array<uint8_t, AICPU_UDMA_WQE_MAX_SIZE> data{};
    uint32_t size{0};
    uint64_t localOffset{0};
    uint64_t remoteOffset{0};
};

struct AicpuDescCacheEntry {
    AicpuDescCacheSignature signature{};
    std::array<uint8_t, AICPU_RTSQ_SQE_SIZE> rtsqSqe{};
    std::vector<AicpuUdmaWqeTemplate> udmaWqes{};
};

class AicpuDescCache {
public:
    static AicpuDescCache &GetInstance();

    bool Begin(uint32_t repeatCount);
    bool BeginRound(uint32_t roundIndex);
    bool EndRound();
    void End();
    void Abort();

    bool IsCaptureRound() const;
    bool IsReplayRound() const;
    bool IsEnabled() const;

    AicpuDescCacheEntry *TryReplay(const AicpuDescCacheSignature &signature);
    void CaptureRtsqSqe(const AicpuDescCacheSignature &signature, const uint8_t *sqe);
    void CaptureUdmaWqes(const AicpuDescCacheSignature &signature, std::vector<AicpuUdmaWqeTemplate> &&wqes);

    bool ShouldCacheUdmaDoorbell() const;
    void SuppressUdmaDoorbell();
    void FinishUdmaDoorbell();
    void Disable();

    std::size_t GetEntryCount() const;
    std::size_t GetReplayCursor() const;

private:
    enum class Mode : uint8_t { INACTIVE = 0, CAPTURE, REPLAY, DISABLED };

    void Reset();
    static bool IsUdmaDataEntry(AicpuDescCacheEntryKind kind);

    Mode mode_{Mode::INACTIVE};
    bool sessionActive_{false};
    bool udmaDataSinceDoorbell_{false};
    bool udmaDoorbellSuppressed_{false};
    uint32_t repeatCount_{0};
    uint32_t nextRoundIndex_{0};
    std::size_t replayCursor_{0};
    std::vector<AicpuDescCacheEntry> entries_{};
};

} // namespace hcomm

#endif // HCOMM_AICPU_DESC_CACHE_H
