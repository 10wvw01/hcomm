/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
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
#include "hccl/hccl_res.h"
#include "shared_jetty_channel_pool.h"

using namespace hccl;

class TestHcclChannelConfig : public testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override { GlobalMockObject::verify(); }
};

TEST_F(TestHcclChannelConfig, CreateAndDestroy_Success)
{
    void *config = nullptr;
    HcclResult ret = HcclChannelConfigCreate(&config);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_NE(config, nullptr);
    ret = HcclChannelConfigDestroy(config);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(TestHcclChannelConfig, Create_When_NullParam_Return_E_PTR)
{
    HcclResult ret = HcclChannelConfigCreate(nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestHcclChannelConfig, Destroy_When_Null_Return_Success)
{
    HcclResult ret = HcclChannelConfigDestroy(nullptr);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(TestHcclChannelConfig, SetInt_IS_SHARED_QUEUE_Success)
{
    void *config = nullptr;
    ASSERT_EQ(HcclChannelConfigCreate(&config), HCCL_SUCCESS);
    HcclResult ret = HcclChannelConfigSetInt(config, HCCL_CHANNEL_CONFIG_IS_SHARED_QUEUE, 1);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    (void)HcclChannelConfigDestroy(config);
}

TEST_F(TestHcclChannelConfig, SetInt_When_InvalidType_Return_E_PARA)
{
    void *config = nullptr;
    ASSERT_EQ(HcclChannelConfigCreate(&config), HCCL_SUCCESS);
    HcclResult ret = HcclChannelConfigSetInt(config, 999, 1);
    EXPECT_EQ(ret, HCCL_E_PARA);
    (void)HcclChannelConfigDestroy(config);
}

TEST_F(TestHcclChannelConfig, SetInt_When_NullConfig_Return_E_PTR)
{
    HcclResult ret = HcclChannelConfigSetInt(nullptr, HCCL_CHANNEL_CONFIG_IS_SHARED_QUEUE, 1);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestHcclChannelConfig, SetStr_SHARED_QUEUE_TAG_Success)
{
    void *config = nullptr;
    ASSERT_EQ(HcclChannelConfigCreate(&config), HCCL_SUCCESS);
    HcclResult ret = HcclChannelConfigSetStr(config, HCCL_CHANNEL_CONFIG_SHARED_QUEUE_TAG, "my_tag");
    EXPECT_EQ(ret, HCCL_SUCCESS);
    (void)HcclChannelConfigDestroy(config);
}

TEST_F(TestHcclChannelConfig, SetStr_When_InvalidType_Return_E_PARA)
{
    void *config = nullptr;
    ASSERT_EQ(HcclChannelConfigCreate(&config), HCCL_SUCCESS);
    HcclResult ret = HcclChannelConfigSetStr(config, 999, "test");
    EXPECT_EQ(ret, HCCL_E_PARA);
    (void)HcclChannelConfigDestroy(config);
}

TEST_F(TestHcclChannelConfig, SetStr_When_NullConfig_Return_E_PTR)
{
    HcclResult ret = HcclChannelConfigSetStr(nullptr, HCCL_CHANNEL_CONFIG_SHARED_QUEUE_TAG, "test");
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestHcclChannelConfig, SetStr_When_NullValue_Return_E_PTR)
{
    void *config = nullptr;
    ASSERT_EQ(HcclChannelConfigCreate(&config), HCCL_SUCCESS);
    HcclResult ret = HcclChannelConfigSetStr(config, HCCL_CHANNEL_CONFIG_SHARED_QUEUE_TAG, nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
    (void)HcclChannelConfigDestroy(config);
}

class TestHcclChannelAcquireWithConfig : public testing::Test {
protected:
    void SetUp() override
    {
        const char *dfsConfig = std::getenv("HCCL_DFS_CONFIG");
        hasOldDfsConfig_ = (dfsConfig != nullptr);
        oldDfsConfig_ = hasOldDfsConfig_ ? dfsConfig : "";
        setenv("HCCL_DFS_CONFIG", "task_exception:on", 1);
    }
    void TearDown() override
    {
        GlobalMockObject::verify();
        if (hasOldDfsConfig_) {
            setenv("HCCL_DFS_CONFIG", oldDfsConfig_.c_str(), 1);
        } else {
            unsetenv("HCCL_DFS_CONFIG");
        }
    }
    bool hasOldDfsConfig_ = false;
    std::string oldDfsConfig_;
};

TEST_F(TestHcclChannelAcquireWithConfig, When_CommNull_Return_E_PTR)
{
    HcclChannelDesc desc;
    (void)HcclChannelDescInit(&desc, 1);
    ChannelHandle channels[1] = {0};
    HcclResult ret = HcclChannelAcquireWithConfig(nullptr, COMM_ENGINE_AICPU, &desc, 1, nullptr, channels);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestHcclChannelAcquireWithConfig, When_DescsNull_Return_E_PTR)
{
    ChannelHandle channels[1] = {0};
    HcclResult ret = HcclChannelAcquireWithConfig(
        reinterpret_cast<HcclComm>(0x12345), COMM_ENGINE_AICPU, nullptr, 1, nullptr, channels);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestHcclChannelAcquireWithConfig, When_ChannelsNull_Return_E_PTR)
{
    HcclChannelDesc desc;
    (void)HcclChannelDescInit(&desc, 1);
    HcclResult ret = HcclChannelAcquireWithConfig(
        reinterpret_cast<HcclComm>(0x12345), COMM_ENGINE_AICPU, &desc, 1, nullptr, nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestHcclChannelAcquireWithConfig, When_NumZero_Return_E_PARA)
{
    HcclChannelDesc desc;
    (void)HcclChannelDescInit(&desc, 1);
    ChannelHandle channels[1] = {0};
    HcclResult ret = HcclChannelAcquireWithConfig(
        reinterpret_cast<HcclComm>(0x12345), COMM_ENGINE_AICPU, &desc, 0, nullptr, channels);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

class TestSharedJettyChannelPool : public testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override { GlobalMockObject::verify(); }
};

TEST_F(TestSharedJettyChannelPool, AcquireChannels_When_NullComm_Return_E_PARA)
{
    EndpointDescPair epPair{};
    ChannelHandle outChannels[1] = {0};
    auto createFunc = [](uint32_t, ChannelHandle *) -> HcclResult { return HCCL_SUCCESS; };
    HcclResult ret = SharedJettyChannelPool::GetInstance().AcquireChannels(
        nullptr, "tag", epPair, 1, createFunc, outChannels);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(TestSharedJettyChannelPool, AcquireChannels_When_NullOutChannels_Return_E_PARA)
{
    HcclComm comm = reinterpret_cast<HcclComm>(0x50000);
    EndpointDescPair epPair{};
    auto createFunc = [](uint32_t, ChannelHandle *) -> HcclResult { return HCCL_SUCCESS; };
    HcclResult ret = SharedJettyChannelPool::GetInstance().AcquireChannels(
        comm, "tag", epPair, 1, createFunc, nullptr);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(TestSharedJettyChannelPool, AcquireChannels_CreateAndReuse_Success)
{
    HcclComm comm = reinterpret_cast<HcclComm>(0x60000);
    EndpointDescPair epPair{};
    epPair.first.protocol = COMM_PROTOCOL_UBOE;
    epPair.second.protocol = COMM_PROTOCOL_UBOE;

    uint32_t createCallCount = 0;
    auto createFunc = [&createCallCount](uint32_t needCreate, ChannelHandle *outCh) -> HcclResult {
        for (uint32_t i = 0; i < needCreate; ++i) {
            outCh[i] = static_cast<ChannelHandle>(0x70000 + createCallCount);
            createCallCount++;
        }
        return HCCL_SUCCESS;
    };

    ChannelHandle ch1[1] = {0};
    HcclResult ret = SharedJettyChannelPool::GetInstance().AcquireChannels(
        comm, "test_tag", epPair, 1, createFunc, ch1);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_NE(ch1[0], 0);
    EXPECT_EQ(createCallCount, 1U);

    ChannelHandle ch2[1] = {0};
    ret = SharedJettyChannelPool::GetInstance().AcquireChannels(
        comm, "test_tag", epPair, 1, createFunc, ch2);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(ch2[0], ch1[0]);
    EXPECT_EQ(createCallCount, 1U);

    ChannelHandle ch3[2] = {0};
    ret = SharedJettyChannelPool::GetInstance().AcquireChannels(
        comm, "test_tag", epPair, 2, createFunc, ch3);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(createCallCount, 2U);

    (void)SharedJettyChannelPool::GetInstance().DestroyCommChannels(comm);
}

TEST_F(TestSharedJettyChannelPool, CheckCommDestroy_When_NoChannels_Return_Success)
{
    HcclComm comm = reinterpret_cast<HcclComm>(0x80000);
    HcclResult ret = SharedJettyChannelPool::GetInstance().CheckCommDestroy(comm);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(TestSharedJettyChannelPool, CheckCommDestroy_When_ChannelsExist_Return_E_UNAVAIL)
{
    HcclComm comm = reinterpret_cast<HcclComm>(0x90000);
    EndpointDescPair epPair{};
    epPair.first.protocol = COMM_PROTOCOL_UBG;
    epPair.second.protocol = COMM_PROTOCOL_UBG;

    auto createFunc = [](uint32_t, ChannelHandle *outCh) -> HcclResult {
        outCh[0] = 0x91000;
        return HCCL_SUCCESS;
    };

    ChannelHandle ch[1] = {0};
    ASSERT_EQ(SharedJettyChannelPool::GetInstance().AcquireChannels(
        comm, "check_tag", epPair, 1, createFunc, ch), HCCL_SUCCESS);

    HcclResult ret = SharedJettyChannelPool::GetInstance().CheckCommDestroy(comm);
    EXPECT_EQ(ret, HCCL_E_UNAVAIL);

    (void)SharedJettyChannelPool::GetInstance().DestroyCommChannels(comm);
    ret = SharedJettyChannelPool::GetInstance().CheckCommDestroy(comm);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}
