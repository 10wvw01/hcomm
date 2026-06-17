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
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>
#include "hccl_comm_pub.h"
#include "hccl_api_base_test.h"
#include "ccu_comp.h"
#include "hcomm_c_adpt.h"

#define private public
#define protected public
#include "ccu_kernel.h"
#include "ccu_kernel_mgr.h"
#include "ccu_urma_channel.h"
#include "ccuTaskException.h"
#undef private
#undef protected

using namespace hccl;
using namespace hcomm;

extern std::mutex g_channelMapMutex;
extern std::unordered_map<uint16_t, uint64_t> g_channelIdToHandle;

class MockCcuKernelArg : public hcomm::CcuKernelArg {
public:
    CcuKernelSignature GetKernelSignature() const override
    {
        return CcuKernelSignature{};
    }
};

class MockCcuKernel : public hcomm::CcuKernel {
public:
    explicit MockCcuKernel(const hcomm::CcuKernelArg &arg) : hcomm::CcuKernel(arg) {}
    HcclResult Algorithm() override { return HCCL_SUCCESS; }
    std::vector<uint64_t> GeneArgs(const CcuTaskArg &arg) override { return {}; }
};

class FakeChannel : public Channel {
public:
    HcclResult Init() override { return HCCL_SUCCESS; }
    HcclResult GetNotifyNum(uint32_t *notifyNum) const override { return HCCL_SUCCESS; }
    HcclResult GetRemoteMems(uint32_t *memNum, CommMem **remoteMem, char ***memInfos) override { return HCCL_SUCCESS; }
    ChannelStatus GetStatus() override { return ChannelStatus::CHANNEL_INIT; }
    HcclResult Clean() override { return HCCL_SUCCESS; }
    HcclResult Resume() override { return HCCL_SUCCESS; }
    HcclResult NotifyRecord(const uint32_t remoteNotifyIdx) override { return HCCL_SUCCESS; }
    HcclResult NotifyWait(const uint32_t localNotifyIdx, const uint32_t timeout) override { return HCCL_SUCCESS; }
    HcclResult WriteWithNotify(void *dst, const void *src, const uint64_t len, uint32_t remoteNotifyIdx) override { return HCCL_SUCCESS; }
    HcclResult Write(void *dst, const void *src, uint64_t len) override { return HCCL_SUCCESS; }
    HcclResult Read(void *dst, const void *src, uint64_t len) override { return HCCL_SUCCESS; }
    HcclResult ChannelFence() override { return HCCL_SUCCESS; }
};

class InitChannelMapTest : public BaseInit {
public:
    void SetUp() override
    {
        BaseInit::SetUp();
        {
            std::lock_guard<std::mutex> lock(g_channelMapMutex);
            g_channelIdToHandle.clear();
        }
    }
    void TearDown() override
    {
        {
            std::lock_guard<std::mutex> lock(g_channelMapMutex);
            g_channelIdToHandle.clear();
        }
        BaseInit::TearDown();
        GlobalMockObject::verify();
    }
};

TEST_F(InitChannelMapTest, Ut_GetChannels_When_ChannelsEmpty_Expect_ReturnEmptySet)
{
    MockCcuKernelArg arg;
    MockCcuKernel kernel(arg);
    kernel.channels_.clear();

    const auto &channels = kernel.GetChannels();
    EXPECT_TRUE(channels.empty());
}

TEST_F(InitChannelMapTest, Ut_GetChannels_When_ChannelsHasElements_Expect_ReturnSameSet)
{
    MockCcuKernelArg arg;
    MockCcuKernel kernel(arg);
    kernel.channels_ = {100, 200, 300};

    const auto &channels = kernel.GetChannels();
    EXPECT_EQ(channels.size(), 3u);
    EXPECT_NE(channels.find(100), channels.end());
    EXPECT_NE(channels.find(200), channels.end());
    EXPECT_NE(channels.find(300), channels.end());
}

TEST_F(InitChannelMapTest, Ut_GetChannels_When_AddDuplicateChannel_Expect_SetSizeUnchanged)
{
    MockCcuKernelArg arg;
    MockCcuKernel kernel(arg);
    kernel.channels_ = {100, 200};
    kernel.channels_.insert(100);

    const auto &channels = kernel.GetChannels();
    EXPECT_EQ(channels.size(), 2u);
}

TEST_F(InitChannelMapTest, Ut_InitChannelMap_When_KernelNullptr_Expect_ReturnParaError)
{
    MOCKER_CPP(&hcomm::CcuKernelMgr::GetKernel)
        .stubs()
        .will(returnValue(static_cast<hcomm::CcuKernel *>(nullptr)));

    HcclResult ret = CcuTaskException::InitChannelMap(0, 0x1234);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(InitChannelMapTest, Ut_InitChannelMap_When_ChannelsEmpty_Expect_SuccessAndEmptyMap)
{
    MockCcuKernelArg arg;
    auto kernel = std::make_unique<MockCcuKernel>(arg);
    kernel->channels_.clear();

    MOCKER_CPP(&hcomm::CcuKernelMgr::GetKernel)
        .stubs()
        .will(returnValue(kernel.get()));

    HcclResult ret = CcuTaskException::InitChannelMap(0, 0x1234);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    std::lock_guard<std::mutex> lock(g_channelMapMutex);
    EXPECT_TRUE(g_channelIdToHandle.empty());
}

TEST_F(InitChannelMapTest, Ut_InitChannelMap_When_HcommChannelGetFail_Expect_ReturnError)
{
    MockCcuKernelArg arg;
    auto kernel = std::make_unique<MockCcuKernel>(arg);
    kernel->channels_ = {0xABCD};

    MOCKER_CPP(&hcomm::CcuKernelMgr::GetKernel)
        .stubs()
        .will(returnValue(kernel.get()));

    MOCKER(HcommChannelGet)
        .stubs()
        .with(mockcpp::any(), mockcpp::any())
        .will(returnValue(static_cast<HcommResult>(HCCL_E_PARA)));

    HcclResult ret = CcuTaskException::InitChannelMap(0, 0x1234);
    EXPECT_NE(ret, HCCL_SUCCESS);
}

TEST_F(InitChannelMapTest, Ut_InitChannelMap_When_DynamicCastFail_Expect_ReturnParaError)
{
    MockCcuKernelArg arg;
    auto kernel = std::make_unique<MockCcuKernel>(arg);
    kernel->channels_ = {0xABCD};

    FakeChannel fakeChannel;

    MOCKER_CPP(&hcomm::CcuKernelMgr::GetKernel)
        .stubs()
        .will(returnValue(kernel.get()));

    MOCKER(HcommChannelGet)
        .stubs()
        .with(mockcpp::any(), outBoundP(&fakeChannel))
        .will(returnValue(static_cast<HcommResult>(HCOMM_SUCCESS)));

    HcclResult ret = CcuTaskException::InitChannelMap(0, 0x1234);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(InitChannelMapTest, Ut_InitChannelMap_When_NormalWithChannels_Expect_ChannelMapPopulated)
{
    MockCcuKernelArg arg;
    auto kernel = std::make_unique<MockCcuKernel>(arg);
    ChannelHandle handle1 = 0x100;
    ChannelHandle handle2 = 0x200;
    kernel->channels_ = {handle1, handle2};

    HcommChannelDesc desc1{};
    HcommChannelDesc desc2{};
    CcuUrmaChannel channel1(nullptr, desc1);
    CcuUrmaChannel channel2(nullptr, desc2);

    void *channelPtr1 = static_cast<Channel *>(&channel1);
    void *channelPtr2 = static_cast<Channel *>(&channel2);

    MOCKER_CPP(&hcomm::CcuKernelMgr::GetKernel)
        .stubs()
        .will(returnValue(kernel.get()));

    MOCKER(HcommChannelGet)
        .stubs()
        .with(eq(handle1), outBoundP(&channelPtr1))
        .will(returnValue(static_cast<HcommResult>(HCOMM_SUCCESS)));
    MOCKER(HcommChannelGet)
        .stubs()
        .with(eq(handle2), outBoundP(&channelPtr2))
        .will(returnValue(static_cast<HcommResult>(HCOMM_SUCCESS)));

    MOCKER_CPP(&CcuUrmaChannel::GetChannelId)
        .stubs()
        .will(returnValue(10u))
        .then()
        .will(returnValue(20u));

    HcclResult ret = CcuTaskException::InitChannelMap(0, 0x1234);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    std::lock_guard<std::mutex> lock(g_channelMapMutex);
    EXPECT_EQ(g_channelIdToHandle.size(), 2u);
    EXPECT_EQ(g_channelIdToHandle[10], handle1);
    EXPECT_EQ(g_channelIdToHandle[20], handle2);
}

TEST_F(InitChannelMapTest, Ut_InitChannelMap_When_SingleChannel_Expect_ChannelMapPopulated)
{
    MockCcuKernelArg arg;
    auto kernel = std::make_unique<MockCcuKernel>(arg);
    ChannelHandle handle = 0xAAA;
    kernel->channels_ = {handle};

    HcommChannelDesc desc{};
    CcuUrmaChannel channel(nullptr, desc);
    void *channelPtr = static_cast<Channel *>(&channel);

    MOCKER_CPP(&hcomm::CcuKernelMgr::GetKernel)
        .stubs()
        .will(returnValue(kernel.get()));

    MOCKER(HcommChannelGet)
        .stubs()
        .with(eq(handle), outBoundP(&channelPtr))
        .will(returnValue(static_cast<HcommResult>(HCOMM_SUCCESS)));

    MOCKER_CPP(&CcuUrmaChannel::GetChannelId)
        .stubs()
        .will(returnValue(5u));

    HcclResult ret = CcuTaskException::InitChannelMap(0, 0x5678);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    std::lock_guard<std::mutex> lock(g_channelMapMutex);
    EXPECT_EQ(g_channelIdToHandle.size(), 1u);
    EXPECT_EQ(g_channelIdToHandle[5], handle);
}
