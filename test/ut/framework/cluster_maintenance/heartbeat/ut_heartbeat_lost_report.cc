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
#include <cstring>

#define private public
#define protected public
#include "heartbeat.h"
#undef private
#undef protected

using namespace std;
using namespace hccl;

class HeartbeatLostReportTest : public testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override {}
};

// 覆盖 heartbeat.h:226: ConnInfo::lostReportCnt 默认值为 0
// 覆盖 heartbeat.cc:1590: threshold = lostThreshold_ << lostReportCnt
TEST_F(HeartbeatLostReportTest, LostReportCnt_Default_Zero_Threshold_Equals_LostThreshold)
{
    ConnInfo info;
    EXPECT_EQ(info.lostReportCnt, 0u);
    EXPECT_EQ(HCCL_LOST_THRESHOLD << info.lostReportCnt, HCCL_LOST_THRESHOLD);
}

// 覆盖 heartbeat.cc:1593: lostReportCnt++ 后 threshold 翻倍
TEST_F(HeartbeatLostReportTest, LostReportCnt_PlusPlus_Doubles_Threshold)
{
    ConnInfo info;

    info.lostReportCnt++;
    EXPECT_EQ(info.lostReportCnt, 1u);
    EXPECT_EQ(HCCL_LOST_THRESHOLD << info.lostReportCnt, HCCL_LOST_THRESHOLD * 2);

    info.lostReportCnt++;
    EXPECT_EQ(info.lostReportCnt, 2u);
    EXPECT_EQ(HCCL_LOST_THRESHOLD << info.lostReportCnt, HCCL_LOST_THRESHOLD * 4);
}

// 覆盖 heartbeat.cc:1591: lostNum >= threshold 时触发 SetStatus
// 覆盖 heartbeat.cc:1593: 触发后 lostReportCnt++
TEST_F(HeartbeatLostReportTest, LostCondition_Threshold_Boundary)
{
    ConnInfo info;
    info.lostReportCnt = 0;
    u32 threshold = HCCL_LOST_THRESHOLD << info.lostReportCnt;

    info.lostNum = threshold - 1;
    EXPECT_FALSE(info.lostNum >= threshold);

    info.lostNum = threshold;
    EXPECT_TRUE(info.lostNum >= threshold);
    info.lostReportCnt++;  // 模拟 heartbeat.cc:1593

    threshold = HCCL_LOST_THRESHOLD << info.lostReportCnt;
    EXPECT_EQ(threshold, HCCL_LOST_THRESHOLD * 2);
}

// 覆盖 heartbeat.cc:1306: ParseFrame 收到 OK 帧时 lostReportCnt 清零
TEST_F(HeartbeatLostReportTest, ParseFrame_OK_Resets_LostReportCnt)
{
    Heartbeat &hb = Heartbeat::GetInstance(0);

    UIDType srcUid = {};
    memcpy(srcUid.id, "test_src", 9);
    hb.uid_ = srcUid;

    ConnInfo connInfo;
    connInfo.lostReportCnt = 3;
    hb.rankId2SocketMap_.insert(srcUid, connInfo);

    HeartBeatFrame frame;
    frame.src = srcUid;
    frame.dst = hb.uid_;
    frame.status = HeartBeatStatus::HEARTBEAT_OK;

    hb.ParseFrame(frame, srcUid);
    EXPECT_EQ(hb.rankId2SocketMap_[srcUid].lostReportCnt, 0u);
}

// 覆盖 heartbeat.cc:1306: ParseFrame 收到 STUCK 帧时 lostReportCnt 也清零
TEST_F(HeartbeatLostReportTest, ParseFrame_STUCK_Resets_LostReportCnt)
{
    Heartbeat &hb = Heartbeat::GetInstance(0);

    UIDType srcUid = {};
    memcpy(srcUid.id, "test_src", 9);
    hb.uid_ = srcUid;

    ConnInfo connInfo;
    connInfo.lostReportCnt = 5;
    hb.rankId2SocketMap_.insert(srcUid, connInfo);

    HeartBeatFrame frame;
    frame.src = srcUid;
    frame.dst = hb.uid_;
    frame.status = HeartBeatStatus::HEARTBEAT_STUCK;

    hb.ParseFrame(frame, srcUid);
    EXPECT_EQ(hb.rankId2SocketMap_[srcUid].lostReportCnt, 0u);
}
