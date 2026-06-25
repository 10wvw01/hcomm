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
#include <mockcpp/mockcpp.hpp>
#include <cstring>
#include <thread>
#include <chrono>

#define private public
#define protected public
#include "heartbeat.h"
#include "hccl_socket.h"
#undef private
#undef protected

using namespace std;
using namespace hccl;

static bool g_recvCalled = false;

static HcclResult StubIRecv(void *, u32, u64 &compSize)
{
    compSize = 0;
    g_recvCalled = true;
    return HCCL_SUCCESS;
}

static HcclResult StubISend(void *, u64, u64 &compSize)
{
    compSize = 0;
    return HCCL_SUCCESS;
}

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
        hb_->lostThreshold_ = HCCL_LOST_THRESHOLD;
        hb_->deviceLogicId_ = static_cast<u32>(-1);
        hb_->isPaused_ = false;
        g_recvCalled = false;
    }
    void TearDown() override
    {
        hb_->rankId2SocketMap_.erase(uidRem_);
        hb_->rankId2SocketMap_.erase(uidSelf_);
        hb_->rankId2StatusMap_.erase(uidRem_);
        hb_->rankId2StatusMap_.erase(uidSelf_);
        GlobalMockObject::verify();
    }

    Heartbeat *hb_;
    UIDType uidSelf_;
    UIDType uidRem_;
};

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

TEST_F(HeartbeatLostReportTest, RecvLoop_LostNumExceedsThreshold_IncrementsLostReportCnt)
{
    MOCKER_CPP(&Heartbeat::CheckSnapshotStatus).stubs();
    MOCKER_CPP(&Heartbeat::StuckDetection).stubs();
    MOCKER_CPP(&Heartbeat::ProcessExceptionEvent).stubs();
    MOCKER_CPP(&Heartbeat::DelErrorSocket).stubs();
    MOCKER_CPP(&Heartbeat::ProcessCqeErrInfo).stubs();
    MOCKER_CPP(&Heartbeat::CreateHBLinksAsync).stubs();
    MOCKER_CPP(&Heartbeat::CheckRecvOpInfoList).stubs();
    MOCKER(&HcclSocket::IRecv).stubs().will(invoke(StubIRecv));
    MOCKER(&HcclSocket::ISend).stubs().will(invoke(StubISend));

    HcclNetDevCtx fakeCtx = reinterpret_cast<HcclNetDevCtx>(0x1);
    auto socket = std::make_shared<HcclSocket>(fakeCtx, HCCL_INVALID_PORT);

    ConnInfo connInfo;
    connInfo.socket = socket;
    connInfo.lostNum = hb_->lostThreshold_;
    connInfo.lostReportCnt = 0;
    hb_->rankId2SocketMap_.insert(uidRem_, connInfo);

    hb_->startSendRecvTask_ = true;
    std::thread monitorThread(&Heartbeat::HeartbeatStatusMonitor, hb_);

    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!g_recvCalled && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    hb_->startSendRecvTask_ = false;

    if (monitorThread.joinable()) {
        monitorThread.join();
    }

    EXPECT_TRUE(g_recvCalled);
    EXPECT_GE(hb_->rankId2SocketMap_[uidRem_].lostReportCnt, 1u);
}

TEST_F(HeartbeatLostReportTest, RecvLoop_LostNumBelowThreshold_NoIncrement)
{
    MOCKER_CPP(&Heartbeat::CheckSnapshotStatus).stubs();
    MOCKER_CPP(&Heartbeat::StuckDetection).stubs();
    MOCKER_CPP(&Heartbeat::ProcessExceptionEvent).stubs();
    MOCKER_CPP(&Heartbeat::DelErrorSocket).stubs();
    MOCKER_CPP(&Heartbeat::ProcessCqeErrInfo).stubs();
    MOCKER_CPP(&Heartbeat::CreateHBLinksAsync).stubs();
    MOCKER_CPP(&Heartbeat::CheckRecvOpInfoList).stubs();
    MOCKER(&HcclSocket::IRecv).stubs().will(invoke(StubIRecv));
    MOCKER(&HcclSocket::ISend).stubs().will(invoke(StubISend));

    HcclNetDevCtx fakeCtx = reinterpret_cast<HcclNetDevCtx>(0x1);
    auto socket = std::make_shared<HcclSocket>(fakeCtx, HCCL_INVALID_PORT);

    ConnInfo connInfo;
    connInfo.socket = socket;
    connInfo.lostNum = 0;
    connInfo.lostReportCnt = 0;
    hb_->rankId2SocketMap_.insert(uidRem_, connInfo);

    hb_->startSendRecvTask_ = true;
    std::thread monitorThread(&Heartbeat::HeartbeatStatusMonitor, hb_);

    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!g_recvCalled && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    hb_->startSendRecvTask_ = false;

    if (monitorThread.joinable()) {
        monitorThread.join();
    }

    EXPECT_TRUE(g_recvCalled);
    EXPECT_EQ(hb_->rankId2SocketMap_[uidRem_].lostReportCnt, 0u);
}

TEST_F(HeartbeatLostReportTest, RecvLoop_ExponentialBackoff_ThresholdDoubled)
{
    MOCKER_CPP(&Heartbeat::CheckSnapshotStatus).stubs();
    MOCKER_CPP(&Heartbeat::StuckDetection).stubs();
    MOCKER_CPP(&Heartbeat::ProcessExceptionEvent).stubs();
    MOCKER_CPP(&Heartbeat::DelErrorSocket).stubs();
    MOCKER_CPP(&Heartbeat::ProcessCqeErrInfo).stubs();
    MOCKER_CPP(&Heartbeat::CreateHBLinksAsync).stubs();
    MOCKER_CPP(&Heartbeat::CheckRecvOpInfoList).stubs();
    MOCKER(&HcclSocket::IRecv).stubs().will(invoke(StubIRecv));
    MOCKER(&HcclSocket::ISend).stubs().will(invoke(StubISend));

    HcclNetDevCtx fakeCtx = reinterpret_cast<HcclNetDevCtx>(0x1);
    auto socket = std::make_shared<HcclSocket>(fakeCtx, HCCL_INVALID_PORT);

    ConnInfo connInfo;
    connInfo.socket = socket;
    connInfo.lostNum = hb_->lostThreshold_;
    connInfo.lostReportCnt = 1;
    hb_->rankId2SocketMap_.insert(uidRem_, connInfo);

    hb_->startSendRecvTask_ = true;
    std::thread monitorThread(&Heartbeat::HeartbeatStatusMonitor, hb_);

    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!g_recvCalled && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    hb_->startSendRecvTask_ = false;

    if (monitorThread.joinable()) {
        monitorThread.join();
    }

    EXPECT_TRUE(g_recvCalled);
    EXPECT_EQ(hb_->rankId2SocketMap_[uidRem_].lostReportCnt, 1u);
}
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

// heartbeat.cc:1306 - ParseFrame STUCK清零 lostReportCnt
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

// heartbeat.cc:1333 - ParseFrameWithOpCheck OK清零 lostReportCnt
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

// heartbeat.cc:1333 - ParseFrameWithOpCheck STUCK清零 lostReportCnt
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

// heartbeat.cc:1590-1594 - 启动HeartbeatStatusMonitor一小段，让recv循环执行到threshold检查
TEST_F(HeartbeatLostReportTest, RecvLoop_ThresholdCheck_Executed)
{
    MOCKER(&HcclSocket::IRecv)
        .stubs()
        .will(invoke(StubIRecv));

    MOCKER(&HcclSocket::ISend)
        .stubs()
        .will(invoke(StubISend));

    HcclNetDevCtx fakeCtx = reinterpret_cast<HcclNetDevCtx>(0x1);
    auto socket = std::make_shared<HcclSocket>(fakeCtx, HCCL_INVALID_PORT);

    ConnInfo connInfo;
    connInfo.socket = socket;
    connInfo.lostNum = hb_->lostThreshold_;
    connInfo.lostReportCnt = 0;
    hb_->rankId2SocketMap_.insert(uidRem_, connInfo);

    hb_->startSendRecvTask_ = true;
    std::thread monitorThread(&Heartbeat::HeartbeatStatusMonitor, hb_);

    // 等待RecvFrame被调用
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!g_recvCalled && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    hb_->startSendRecvTask_ = false;

    if (monitorThread.joinable()) {
        monitorThread.join();
    }

    EXPECT_TRUE(g_recvCalled);
}
