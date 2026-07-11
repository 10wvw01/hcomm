/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <thread>
#include <vector>

#include "gtest/gtest.h"

#include "msg_id_allocator.h"

using namespace hcomm;

TEST(UtMsgIdAllocator, Allocate_When_CalledSequentially_ReturnsContinuousIds)
{
    MsgIdAllocator allocator(7U);

    EXPECT_EQ(allocator.Allocate(), 7U);
    EXPECT_EQ(allocator.Allocate(), 8U);
    EXPECT_EQ(allocator.Allocate(), 9U);
}

TEST(UtMsgIdAllocator, Allocate_When_ReachesUint32Max_WrapsToZero)
{
    MsgIdAllocator allocator(std::numeric_limits<uint32_t>::max());

    EXPECT_EQ(allocator.Allocate(), std::numeric_limits<uint32_t>::max());
    EXPECT_EQ(allocator.Allocate(), 0U);
}

TEST(UtMsgIdAllocator, Allocate_When_CalledConcurrently_ReturnsUniqueContinuousIds)
{
    constexpr size_t threadCount = 16;
    constexpr size_t allocationsPerThread = 64;
    constexpr size_t allocationCount = threadCount * allocationsPerThread;
    MsgIdAllocator allocator;
    std::array<uint32_t, allocationCount> msgIds{};
    std::atomic<size_t> readyThreadCount{0};
    std::atomic<bool> start{false};
    std::vector<std::thread> workers;
    workers.reserve(threadCount);

    for (size_t threadIndex = 0; threadIndex < threadCount; ++threadIndex) {
        workers.emplace_back([&, threadIndex]() {
            readyThreadCount.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            for (size_t allocationIndex = 0; allocationIndex < allocationsPerThread; ++allocationIndex) {
                msgIds[threadIndex * allocationsPerThread + allocationIndex] = allocator.Allocate();
            }
        });
    }
    while (readyThreadCount.load(std::memory_order_acquire) != threadCount) {
        std::this_thread::yield();
    }
    start.store(true, std::memory_order_release);
    for (auto &worker : workers) {
        worker.join();
    }

    std::sort(msgIds.begin(), msgIds.end());
    for (size_t index = 0; index < allocationCount; ++index) {
        EXPECT_EQ(msgIds[index], static_cast<uint32_t>(index));
    }
}
