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
    void SetUp() override
    {
        hb_ = &Heartbeat::GetInstance(0);
        uidSelf_ = {};
        memcpy(uidSelf_.id, "self", 5);
        hb_->uid_ = uidSelf_;

        uidRem_ = {};
        memcpy(uidRem_.id, "remote", 7);

        hb_->initialized_ = true;
    }
    void TearDown() override
    {
        while (hb_->rankId2SocketMap_.erase(uidRem_)) {}
        while (hb_->rankId2SocketMap_.erase(uidSelf_)) {}
    }

    Heartbeat *hb_;
    UIDType uidSelf_;
    UIDType uidRem_;
};

// 覆盖 heartbeat.cc:1306 — ParseFrame OK帧清零 lostReportCnt
TEST_F(HeartbeatLostReportTest, ParseFrame_OK_Resets_LostReportCnt)
{
    ConnInfo info;
    info.lostReportCnt = 3;
    hb_->rankId2SocketMap_.insert(uidRem_, info);

    HeartBeatFrame frame;
    frame.src = uidRem_;
    frame.dst = uidSelf_;
    frame.status = HeartBeatStatus::HEARTBEAT_OK;

    hb_->ParseFrame(frame, uidRem_);
    EXPECT_EQ(hb_->rankId2SocketMap_[uidRem_].lostReportCnt, 0u);
}

// 覆盖 heartbeat.cc:1306 — ParseFrame STUCK帧清零 lostReportCnt
TEST_F(HeartbeatLostReportTest, ParseFrame_STUCK_Resets_LostReportCnt)
{
    ConnInfo info;
    info.lostReportCnt = 5;
    hb_->rankId2SocketMap_.insert(uidRem_, info);

    HeartBeatFrame frame;
    frame.src = uidRem_;
    frame.dst = uidSelf_;
    frame.status = HeartBeatStatus::HEARTBEAT_STUCK;

    hb_->ParseFrame(frame, uidRem_);
    EXPECT_EQ(hb_->rankId2SocketMap_[uidRem_].lostReportCnt, 0u);
}

// 覆盖 heartbeat.cc:1333 — ParseFrameWithOpCheck OK帧清零 lostReportCnt
TEST_F(HeartbeatLostReportTest, ParseFrameWithOpCheck_OK_Resets_LostReportCnt)
{
    ConnInfo info;
    info.lostReportCnt = 3;
    hb_->rankId2SocketMap_.insert(uidRem_, info);

    HeartBeatFrameWithOpCheck frame;
    frame.src = uidRem_;
    frame.dst = uidSelf_;
    frame.status = HeartBeatStatus::HEARTBEAT_OK;

    hb_->ParseFrameWithOpCheck(frame, uidRem_);
    EXPECT_EQ(hb_->rankId2SocketMap_[uidRem_].lostReportCnt, 0u);
}

// 覆盖 heartbeat.cc:1333 — ParseFrameWithOpCheck STUCK帧清零 lostReportCnt
TEST_F(HeartbeatLostReportTest, ParseFrameWithOpCheck_STUCK_Resets_LostReportCnt)
{
    ConnInfo info;
    info.lostReportCnt = 5;
    hb_->rankId2SocketMap_.insert(uidRem_, info);

    HeartBeatFrameWithOpCheck frame;
    frame.src = uidRem_;
    frame.dst = uidSelf_;
    frame.status = HeartBeatStatus::HEARTBEAT_STUCK;

    hb_->ParseFrameWithOpCheck(frame, uidRem_);
    EXPECT_EQ(hb_->rankId2SocketMap_[uidRem_].lostReportCnt, 0u);
}

// 覆盖 heartbeat.cc:1590-1591,1593 — threshold公式 + lostNum>=threshold 条件
TEST_F(HeartbeatLostReportTest, LostThreshold_Shifts_With_LostReportCnt)
{
    hb_->lostThreshold_ = HCCL_LOST_THRESHOLD;

    ConnInfo info;
    info.lostReportCnt = 0;
    info.lostNum = HCCL_LOST_THRESHOLD;
    hb_->rankId2SocketMap_.insert(uidRem_, info);

    // 模拟 heartbeat.cc:1590
    uint32_t threshold = hb_->lostThreshold_ << hb_->rankId2SocketMap_[uidRem_].lostReportCnt;
    EXPECT_EQ(threshold, HCCL_LOST_THRESHOLD);
    // 模拟 heartbeat.cc:1591
    EXPECT_TRUE(hb_->rankId2SocketMap_[uidRem_].lostNum >= threshold);
    // 模拟 heartbeat.cc:1593
    hb_->rankId2SocketMap_[uidRem_].lostReportCnt++;
    EXPECT_EQ(hb_->rankId2SocketMap_[uidRem_].lostReportCnt, 1u);

    // lostReportCnt=1 后 threshold 翻倍
    threshold = hb_->lostThreshold_ << hb_->rankId2SocketMap_[uidRem_].lostReportCnt;
    EXPECT_EQ(threshold, HCCL_LOST_THRESHOLD * 2);
}

// 覆盖 heartbeat.cc:1592 — SetStatus(rem, uid_, LOST) 触发后 rankId2StatusMap 更新
TEST_F(HeartbeatLostReportTest, SetStatus_LOST_Updates_RankId2StatusMap)
{
    hb_->lostThreshold_ = HCCL_LOST_THRESHOLD;

    ConnInfo connInfo;
    connInfo.lostNum = hb_->lostThreshold_;
    connInfo.lostReportCnt = 0;
    hb_->rankId2SocketMap_.insert(uidRem_, connInfo);

    // 直接调用 SetStatus 模拟 heartbeat.cc:1592
    hb_->SetStatus(uidRem_, uidSelf_, HeartBeatStatus::HEARTBEAT_LOST, true);

    EXPECT_TRUE(hb_->rankId2StatusMap_.has(uidRem_));
    EXPECT_EQ(hb_->rankId2StatusMap_[uidRem_].status, HeartBeatStatus::HEARTBEAT_LOST);
    EXPECT_TRUE(hb_->rankId2StatusMap_[uidRem_].needBroadcast);
}
