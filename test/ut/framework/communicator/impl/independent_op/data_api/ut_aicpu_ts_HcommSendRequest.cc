/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "gtest/gtest.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "aicpu_ts_sync_data_c_adpt.h"

namespace {
constexpr size_t SHARED_MEMORY_SIZE = 512;
constexpr size_t MSG_TAG_SIZE = 256;
}

TEST(UtAicpuTsHcommSendRequest, Ut_HcommSendRequest_When_MsgTagIsShort_Expect_RemainingSlotIsCleared)
{
    std::array<uint8_t, SHARED_MEMORY_SIZE> sharedMemory{};
    sharedMemory.fill(0x5A);

    std::array<char, MSG_TAG_SIZE> msgTag{};
    msgTag.fill('x');
    constexpr char shortMsgTag[] = "tag";
    std::copy(shortMsgTag, shortMsgTag + sizeof(shortMsgTag), msgTag.begin());
    const char data[] = "data";
    uint32_t msgId = 0;

    ASSERT_EQ(HcommSendRequest(reinterpret_cast<MsgHandle>(sharedMemory.data()), msgTag.data(), data, sizeof(data),
        &msgId), HCCL_SUCCESS);

    const char *dstMsgTag = reinterpret_cast<const char *>(sharedMemory.data() + sizeof(uint8_t));
    EXPECT_STREQ(dstMsgTag, shortMsgTag);
    EXPECT_TRUE(std::all_of(dstMsgTag + sizeof(shortMsgTag) - 1, dstMsgTag + MSG_TAG_SIZE,
        [](char value) { return value == '\0'; }));
}
