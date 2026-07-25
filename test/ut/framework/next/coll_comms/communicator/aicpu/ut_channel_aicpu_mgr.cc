/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "../../../ut_hcomm_base.h"
#define private public
#include "channel_aicpu_mgr.h"
#undef private

class TestChannelAicpuMgr : public TestHcommCAdptBase {
public:
    void SetUp() override
    {
        TestHcommCAdptBase::SetUp();
    }
    void TearDown() override
    {
        TestHcommCAdptBase::TearDown();
    }
};

// ===== Clean 测试 =====

TEST_F(TestChannelAicpuMgr, Ut_Clean_EmptyTransportMap_ReturnsSuccess)
{
    ChannelAicpuMgr mgr;
    HcclResult ret = mgr.Clean();
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// ===== Resume 空指针测试 =====

TEST_F(TestChannelAicpuMgr, Ut_Resume_NullParam_ReturnsEPtr)
{
    ChannelAicpuMgr mgr;
    HcclResult ret = mgr.Resume(nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

// ===== DfxCallback 设置测试 =====

TEST_F(TestChannelAicpuMgr, Ut_SetDfxCallback_DefaultNull)
{
    ChannelAicpuMgr mgr;
    EXPECT_FALSE(static_cast<bool>(mgr.dfxCallback_));
}

TEST_F(TestChannelAicpuMgr, Ut_SetDfxCallback_SetsCorrectly)
{
    ChannelAicpuMgr mgr;
    auto cb = [](u32, u32, const Hccl::TaskParam &, u64) -> HcclResult { return HCCL_SUCCESS; };
    mgr.SetDfxCallback(cb);
    EXPECT_TRUE(static_cast<bool>(mgr.dfxCallback_));
}

// ===== AddChannelRemoteRankIdCallback 测试 =====

TEST_F(TestChannelAicpuMgr, Ut_SetAddChannelRemoteRankIdCallback_DefaultNull)
{
    ChannelAicpuMgr mgr;
    EXPECT_FALSE(static_cast<bool>(mgr.addChannelRemoteRankIdCallback_));
}

TEST_F(TestChannelAicpuMgr, Ut_SetAddChannelRemoteRankIdCallback_SetsCorrectly)
{
    ChannelAicpuMgr mgr;
    mgr.SetAddChannelRemoteRankIdCallback([](u64, u32) {});
    EXPECT_TRUE(static_cast<bool>(mgr.addChannelRemoteRankIdCallback_));
}

// ===== transportMap_ 初始状态测试 =====

TEST_F(TestChannelAicpuMgr, Ut_TransportMap_DefaultEmpty)
{
    ChannelAicpuMgr mgr;
    EXPECT_TRUE(mgr.transportMap_.empty());
}
