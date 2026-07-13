/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "../../ut_hcomm_base.h"
#include "gtest/gtest.h"
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>
#include "hcomm_c_adpt.h"
#include "hcomm_res_defs.h"
#include "channel_config.h"
#include "shared_jetty_mgr.h"
#include "channel_process.h"
#include "endpoint_map.h"
#include "adapter_rts_common.h"

using namespace hcomm;

class TestHcommChannelConfig : public testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override { GlobalMockObject::verify(); }
};

TEST_F(TestHcommChannelConfig, CreateAndDestroy_Success)
{
    void *config = nullptr;
    HcommResult ret = HcommChannelConfigCreate(&config);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_NE(config, nullptr);
    ret = HcommChannelConfigDestroy(config);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(TestHcommChannelConfig, Create_When_NullParam_Return_E_PTR)
{
    HcommResult ret = HcommChannelConfigCreate(nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestHcommChannelConfig, Destroy_When_Null_Return_Success)
{
    HcommResult ret = HcommChannelConfigDestroy(nullptr);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(TestHcommChannelConfig, SetInt_IS_SHARED_QUEUE_Success)
{
    void *config = nullptr;
    ASSERT_EQ(HcommChannelConfigCreate(&config), HCCL_SUCCESS);
    HcommResult ret = HcommChannelConfigSetInt(config, HCOMM_CHANNEL_CONFIG_IS_SHARED_QUEUE, 1);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    auto *cfg = static_cast<HcommChannelConfig *>(config);
    EXPECT_TRUE(cfg->isSharedQueue);
    (void)HcommChannelConfigDestroy(config);
}

TEST_F(TestHcommChannelConfig, SetInt_SQ_DEPTH_Success)
{
    void *config = nullptr;
    ASSERT_EQ(HcommChannelConfigCreate(&config), HCCL_SUCCESS);
    HcommResult ret = HcommChannelConfigSetInt(config, HCOMM_CHANNEL_CONFIG_SQ_DEPTH, 64);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    auto *cfg = static_cast<HcommChannelConfig *>(config);
    EXPECT_EQ(cfg->sqDepth, 64U);
    (void)HcommChannelConfigDestroy(config);
}

TEST_F(TestHcommChannelConfig, SetInt_When_InvalidType_Return_E_PARA)
{
    void *config = nullptr;
    ASSERT_EQ(HcommChannelConfigCreate(&config), HCCL_SUCCESS);
    HcommResult ret = HcommChannelConfigSetInt(config, 999, 1);
    EXPECT_EQ(ret, HCCL_E_PARA);
    (void)HcommChannelConfigDestroy(config);
}

TEST_F(TestHcommChannelConfig, SetInt_When_NullConfig_Return_E_PTR)
{
    HcommResult ret = HcommChannelConfigSetInt(nullptr, HCOMM_CHANNEL_CONFIG_IS_SHARED_QUEUE, 1);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestHcommChannelConfig, SetStr_When_Called_Return_E_NOT_SUPPORT)
{
    void *config = nullptr;
    ASSERT_EQ(HcommChannelConfigCreate(&config), HCCL_SUCCESS);
    HcommResult ret = HcommChannelConfigSetStr(config, 0, "test");
    EXPECT_EQ(ret, HCCL_E_NOT_SUPPORT);
    (void)HcommChannelConfigDestroy(config);
}

TEST_F(TestHcommChannelConfig, SetStr_When_NullConfig_Return_E_PTR)
{
    HcommResult ret = HcommChannelConfigSetStr(nullptr, 0, "test");
    EXPECT_EQ(ret, HCCL_E_PTR);
}

class TestHcommChannelCreateWithConfig : public testing::Test {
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

TEST_F(TestHcommChannelCreateWithConfig, When_DescsNull_Return_E_PTR)
{
    void *config = nullptr;
    ASSERT_EQ(HcommChannelConfigCreate(&config), HCCL_SUCCESS);
    ChannelHandle channels[1] = {0};
    HcommResult ret = HcommChannelCreateWithConfig(nullptr, COMM_ENGINE_AICPU, nullptr, 1, config, channels);
    EXPECT_EQ(ret, HCCL_E_PTR);
    (void)HcommChannelConfigDestroy(config);
}

TEST_F(TestHcommChannelCreateWithConfig, When_ChannelsNull_Return_E_PTR)
{
    void *config = nullptr;
    ASSERT_EQ(HcommChannelConfigCreate(&config), HCCL_SUCCESS);
    HcommChannelDesc desc;
    (void)HcommChannelDescInit(&desc, 1);
    HcommResult ret = HcommChannelCreateWithConfig(nullptr, COMM_ENGINE_AICPU, &desc, 1, config, nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
    (void)HcommChannelConfigDestroy(config);
}

TEST_F(TestHcommChannelCreateWithConfig, When_NumZero_Return_E_PARA)
{
    void *config = nullptr;
    ASSERT_EQ(HcommChannelConfigCreate(&config), HCCL_SUCCESS);
    HcommChannelDesc desc;
    (void)HcommChannelDescInit(&desc, 1);
    ChannelHandle channels[1] = {0};
    HcommResult ret = HcommChannelCreateWithConfig(nullptr, COMM_ENGINE_AICPU, &desc, 0, config, channels);
    EXPECT_EQ(ret, HCCL_E_PARA);
    (void)HcommChannelConfigDestroy(config);
}

TEST_F(TestHcommChannelCreateWithConfig, When_SharedQueueNonUbProtocol_Return_E_NOT_SUPPORT)
{
    EndpointHandle endpointHandle = reinterpret_cast<EndpointHandle>(0x12345);
    void *config = nullptr;
    ASSERT_EQ(HcommChannelConfigCreate(&config), HCCL_SUCCESS);
    ASSERT_EQ(HcommChannelConfigSetInt(config, HCOMM_CHANNEL_CONFIG_IS_SHARED_QUEUE, 1), HCCL_SUCCESS);
    HcommChannelDesc desc;
    (void)HcommChannelDescInit(&desc, 1);
    desc.remoteEndpoint.protocol = COMM_PROTOCOL_ROCE;
    ChannelHandle channels[1] = {0};
    HcommResult ret = HcommChannelCreateWithConfig(endpointHandle, COMM_ENGINE_AICPU, &desc, 1, config, channels);
    EXPECT_EQ(ret, HCCL_E_NOT_SUPPORT);
    (void)HcommChannelConfigDestroy(config);
}

class TestSharedJettyMgr : public testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override { GlobalMockObject::verify(); }
};

TEST_F(TestSharedJettyMgr, RegisterAndUnregister_Success)
{
    EndpointHandle ep = reinterpret_cast<EndpointHandle>(0x20000);
    ChannelHandle ch1 = 0x1001;
    ChannelHandle ch2 = 0x1002;
    HcclResult ret = SharedJettyMgr::GetInstance().RegisterChannels(ep, 64, &ch1, 1);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = SharedJettyMgr::GetInstance().RegisterChannels(ep, 128, &ch2, 1);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    uint32_t sqDepth = 0;
    ret = SharedJettyMgr::GetInstance().GetSqDepth(ep, sqDepth);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(sqDepth, 64U);
    ret = SharedJettyMgr::GetInstance().CheckEndpointDestroy(ep);
    EXPECT_NE(ret, HCCL_SUCCESS);
    ret = SharedJettyMgr::GetInstance().UnregisterChannels(&ch1, 1);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = SharedJettyMgr::GetInstance().UnregisterChannels(&ch2, 1);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = SharedJettyMgr::GetInstance().CheckEndpointDestroy(ep);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(TestSharedJettyMgr, CheckEndpointDestroy_When_NoContext_Return_Success)
{
    EndpointHandle ep = reinterpret_cast<EndpointHandle>(0x30000);
    HcclResult ret = SharedJettyMgr::GetInstance().CheckEndpointDestroy(ep);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(TestSharedJettyMgr, Register_When_NullParams_Return_E_PARA)
{
    ChannelHandle ch = 0x1001;
    HcclResult ret = SharedJettyMgr::GetInstance().RegisterChannels(nullptr, 64, &ch, 1);
    EXPECT_EQ(ret, HCCL_E_PARA);
    ret = SharedJettyMgr::GetInstance().RegisterChannels(
        reinterpret_cast<EndpointHandle>(0x40000), 64, nullptr, 1);
    EXPECT_EQ(ret, HCCL_E_PARA);
    ret = SharedJettyMgr::GetInstance().RegisterChannels(
        reinterpret_cast<EndpointHandle>(0x40000), 64, &ch, 0);
    EXPECT_EQ(ret, HCCL_E_PARA);
}
