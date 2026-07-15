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
#include "orion_adapter_rts.h"
#include "comm_mems/comm_mems.h"

using namespace hccl;
using Hccl::HrtMemset;

class TestHcclBufferMemset : public testing::Test {
protected:
    void SetUp() override
    {
        commMems_ = std::make_unique<CommMems>(4096);
    }
    void TearDown() override
    {
        commMems_.reset();
        GlobalMockObject::verify();
    }
    std::unique_ptr<CommMems> commMems_;
};

// clearFlag 为 false：跳过清零，直接返回 SUCCESS，不调用 HrtMemset
TEST_F(TestHcclBufferMemset, Ut_HcclBufferMemset_When_ClearFlagFalse_Return_HCCL_Success)
{
    void *addr = (void *)0x1000;
    uint64_t destMax = 1024;
    uint64_t count = 1024;

    HcclResult ret = commMems_->HcclBufferMemset(addr, destMax, count, false);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 正常清零：addr 非空、count>0、destMax>=count，mock HrtMemset 成功，返回 SUCCESS
TEST_F(TestHcclBufferMemset, Ut_HcclBufferMemset_When_NormalBuffer_Return_HCCL_Success)
{
    void *addr = (void *)0x1000;
    uint64_t destMax = 1024;
    uint64_t count = 1024;

    MOCKER(HrtMemset)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), mockcpp::any())
        .will(ignoreReturnValue());

    HcclResult ret = commMems_->HcclBufferMemset(addr, destMax, count, true);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// addr 为空且 clearFlag=true：命中 ERROR 分支，返回 HCCL_E_PARA
TEST_F(TestHcclBufferMemset, Ut_HcclBufferMemset_When_AddrNullptr_Return_HCCL_E_PARA)
{
    void *addr = nullptr;
    uint64_t destMax = 1024;
    uint64_t count = 1024;

    HcclResult ret = commMems_->HcclBufferMemset(addr, destMax, count, true);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

// count 为 0 且 clearFlag=true：命中 ERROR 分支，返回 HCCL_E_PARA
TEST_F(TestHcclBufferMemset, Ut_HcclBufferMemset_When_CountZero_Return_HCCL_E_PARA)
{
    void *addr = (void *)0x1000;
    uint64_t destMax = 1024;
    uint64_t count = 0;

    HcclResult ret = commMems_->HcclBufferMemset(addr, destMax, count, true);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

// count 超过 destMax 且 clearFlag=true：命中 ERROR 分支，返回 HCCL_E_PARA
TEST_F(TestHcclBufferMemset, Ut_HcclBufferMemset_When_CountExceedDestMax_Return_HCCL_E_PARA)
{
    void *addr = (void *)0x1000;
    uint64_t destMax = 512;
    uint64_t count = 1024;

    HcclResult ret = commMems_->HcclBufferMemset(addr, destMax, count, true);
    EXPECT_EQ(ret, HCCL_E_PARA);
}
