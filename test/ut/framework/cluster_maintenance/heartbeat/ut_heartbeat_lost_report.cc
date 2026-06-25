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

#define private public
#define protected public
#include "heartbeat.h"
#undef private
#undef protected

using namespace std;
using namespace hccl;

constexpr u32 kLostThreshold = HCCL_LOST_THRESHOLD;

static u32 ComputeLostThreshold(u32 lostReportCnt)
{
    return kLostThreshold << lostReportCnt;
}

class HeartbeatLostReportTest : public testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override {}
};

TEST_F(HeartbeatLostReportTest, ConnInfo_Default_LostReportCnt_Is_Zero)
{
    ConnInfo info;
    EXPECT_EQ(info.lostReportCnt, 0u);
}

TEST_F(HeartbeatLostReportTest, LostThreshold_ReportCnt_0_Equals_Base)
{
    EXPECT_EQ(ComputeLostThreshold(0), kLostThreshold);
}

TEST_F(HeartbeatLostReportTest, LostThreshold_ReportCnt_1_Doubled)
{
    EXPECT_EQ(ComputeLostThreshold(1), kLostThreshold * 2);
}

TEST_F(HeartbeatLostReportTest, LostThreshold_ReportCnt_2_Quadrupled)
{
    EXPECT_EQ(ComputeLostThreshold(2), kLostThreshold * 4);
}

TEST_F(HeartbeatLostReportTest, LostThreshold_ReportCnt_3_Octupled)
{
    EXPECT_EQ(ComputeLostThreshold(3), kLostThreshold * 8);
}

TEST_F(HeartbeatLostReportTest, ConnInfo_LostReportCnt_Reset_After_Increment)
{
    ConnInfo info;
    EXPECT_EQ(info.lostReportCnt, 0u);

    info.lostReportCnt++;
    EXPECT_EQ(info.lostReportCnt, 1u);
    EXPECT_EQ(ComputeLostThreshold(info.lostReportCnt), kLostThreshold * 2);

    info.lostReportCnt = 0;
    EXPECT_EQ(info.lostReportCnt, 0u);
    EXPECT_EQ(ComputeLostThreshold(info.lostReportCnt), kLostThreshold);
}
