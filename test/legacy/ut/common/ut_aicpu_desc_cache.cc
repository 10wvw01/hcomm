/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <array>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "aicpu_desc_cache.h"

namespace hcomm {
namespace {

    class AicpuDescCacheTest : public testing::Test {
    protected:
        void SetUp() override
        {
            AicpuDescCache::GetInstance().Abort();
        }

        void TearDown() override
        {
            AicpuDescCache::GetInstance().Abort();
        }
    };

    AicpuDescCacheSignature MakeSignature(AicpuDescCacheEntryKind kind, uintptr_t resource, uint64_t size)
    {
        AicpuDescCacheSignature signature{};
        signature.kind = kind;
        signature.resource = resource;
        signature.dataSize = size;
        return signature;
    }

    TEST_F(AicpuDescCacheTest, CaptureAndReplayDescriptorSequence)
    {
        auto &cache = AicpuDescCache::GetInstance();
        const auto sdmaSignature = MakeSignature(AicpuDescCacheEntryKind::SDMA_COPY, 1U, 64U);
        const auto udmaSignature = MakeSignature(AicpuDescCacheEntryKind::UDMA_WRITE, 2U, 128U);
        const auto doorbellSignature = MakeSignature(AicpuDescCacheEntryKind::UDMA_DOORBELL, 3U, 0U);
        std::array<uint8_t, AICPU_RTSQ_SQE_SIZE> sqe{};
        sqe[0] = 0x5AU;
        std::vector<AicpuUdmaWqeTemplate> wqes(1);
        wqes[0].size = AICPU_RTSQ_SQE_SIZE;

        ASSERT_TRUE(cache.Begin(3U));
        ASSERT_TRUE(cache.BeginRound(0U));
        cache.CaptureRtsqSqe(sdmaSignature, sqe.data());
        cache.CaptureUdmaWqes(udmaSignature, std::move(wqes));
        ASSERT_TRUE(cache.ShouldCacheUdmaDoorbell());
        cache.CaptureRtsqSqe(doorbellSignature, sqe.data());
        cache.FinishUdmaDoorbell();
        ASSERT_TRUE(cache.EndRound());
        ASSERT_EQ(cache.GetEntryCount(), 3U);

        for (uint32_t round = 1U; round < 3U; ++round) {
            ASSERT_TRUE(cache.BeginRound(round));
            const auto *sdma = cache.TryReplay(sdmaSignature);
            ASSERT_NE(sdma, nullptr);
            EXPECT_EQ(sdma->rtsqSqe[0], 0x5AU);
            ASSERT_NE(cache.TryReplay(udmaSignature), nullptr);
            EXPECT_TRUE(cache.ShouldCacheUdmaDoorbell());
            ASSERT_NE(cache.TryReplay(doorbellSignature), nullptr);
            cache.FinishUdmaDoorbell();
            EXPECT_TRUE(cache.EndRound());
        }
    }

    TEST_F(AicpuDescCacheTest, SignatureMismatchDisablesCurrentSession)
    {
        auto &cache = AicpuDescCache::GetInstance();
        const auto captured = MakeSignature(AicpuDescCacheEntryKind::SDMA_COPY, 1U, 64U);
        const auto changed = MakeSignature(AicpuDescCacheEntryKind::SDMA_COPY, 1U, 32U);
        std::array<uint8_t, AICPU_RTSQ_SQE_SIZE> sqe{};

        ASSERT_TRUE(cache.Begin(2U));
        ASSERT_TRUE(cache.BeginRound(0U));
        cache.CaptureRtsqSqe(captured, sqe.data());
        ASSERT_TRUE(cache.EndRound());
        ASSERT_TRUE(cache.BeginRound(1U));
        EXPECT_EQ(cache.TryReplay(changed), nullptr);
        EXPECT_FALSE(cache.IsEnabled());
        EXPECT_FALSE(cache.EndRound());
    }

    TEST_F(AicpuDescCacheTest, IndependentInlineNotifySuppressesDoorbellOnly)
    {
        auto &cache = AicpuDescCache::GetInstance();
        const auto udmaSignature = MakeSignature(AicpuDescCacheEntryKind::UDMA_WRITE, 2U, 128U);
        std::vector<AicpuUdmaWqeTemplate> wqes(1);
        wqes[0].size = AICPU_RTSQ_SQE_SIZE;

        ASSERT_TRUE(cache.Begin(2U));
        ASSERT_TRUE(cache.BeginRound(0U));
        cache.CaptureUdmaWqes(udmaSignature, std::move(wqes));
        cache.SuppressUdmaDoorbell();
        EXPECT_FALSE(cache.ShouldCacheUdmaDoorbell());
        cache.FinishUdmaDoorbell();
        ASSERT_TRUE(cache.EndRound());

        ASSERT_TRUE(cache.BeginRound(1U));
        ASSERT_NE(cache.TryReplay(udmaSignature), nullptr);
        cache.SuppressUdmaDoorbell();
        EXPECT_FALSE(cache.ShouldCacheUdmaDoorbell());
        cache.FinishUdmaDoorbell();
        EXPECT_TRUE(cache.EndRound());
    }

} // namespace
} // namespace hcomm
