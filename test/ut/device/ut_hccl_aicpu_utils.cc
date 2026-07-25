/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <gtest/gtest.h>
#include <mockcpp/mockcpp.hpp>

#ifndef private
#define private public
#define protected public
#endif
#include "hccl_aicpu_utils.h"
#undef private
#undef protected

using namespace std;
using namespace hccl;

class UT_Hccl_Aicpu_Utils : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "UT_Hccl_Aicpu_Utils SetUP" << std::endl;
    }
    static void TearDownTestCase()
    {
        std::cout << "UT_Hccl_Aicpu_Utils TearDown" << std::endl;
    }
    // Some expensive resource shared by all tests.
    virtual void SetUp()
    {
        std::cout << "A Test SetUP" << std::endl;
    }
    virtual void TearDown()
    {
        GlobalMockObject::verify();
        std::cout << "A Test TearDown" << std::endl;
    }
};

TEST_F(UT_Hccl_Aicpu_Utils, ut_PrintHcclOpResParam_When_resParamNull_Expect_NoCore)
{
    HcclAicpuUtils::PrintHcclOpResParam(nullptr);
}

TEST_F(UT_Hccl_Aicpu_Utils, ut_Getkey_When_userAddrNull_Expect_HCCL_E_PTR)
{
    AicpuComContext ctx;
    u32 remoteRankId;
    void *userAddr = nullptr;
    u64 length;
    u32 outKey;
    int32_t keyType;

    HcclResult ret = HcclAicpuUtils::Getkey(ctx, remoteRankId, userAddr, length, outKey, keyType);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(UT_Hccl_Aicpu_Utils, ut_PrintHcclCombinOpParam_When_NullWorkSpace_Expect_NoCore)
{
    HccCommResParamTask commParam = {};
    commParam.mc2WorkSpace.workSpace = 0;
    commParam.mc2WorkSpace.workSpaceSize = 0;
    commParam.rankId = 0;
    commParam.rankNum = 1;
    commParam.winSize = 0;

    HcclAicpuUtils::PrintHcclCombinOpParam(commParam);
}

TEST_F(UT_Hccl_Aicpu_Utils, ut_PostSend_When_RemoteBufSizeMismatch_Expect_HCCL_E_PARA)
{
    AicpuComContext ctx;
    u32 remoteRankId = 0;
    std::vector<hccl::Transport::Buffer> remoteBuf;
    std::vector<hccl::Transport::Buffer> localBuf;

    hccl::Transport::Buffer remoteItem = {};
    remoteItem.addr = reinterpret_cast<void *>(0x1000);
    remoteItem.size = 1024;
    remoteBuf.push_back(remoteItem);

    hccl::Transport::Buffer localItem1 = {};
    localItem1.addr = reinterpret_cast<void *>(0x2000);
    localItem1.size = 1024;
    localBuf.push_back(localItem1);

    hccl::Transport::Buffer localItem2 = {};
    localItem2.addr = reinterpret_cast<void *>(0x3000);
    localItem2.size = 2048;
    localBuf.push_back(localItem2);

    HcclResult ret = HcclAicpuUtils::PostSend(ctx, remoteRankId, remoteBuf, localBuf, true);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(UT_Hccl_Aicpu_Utils, ut_PostSend_When_RemoteRankIdExceedsRankNum_Expect_HCCL_E_PARA)
{
    AicpuComContext ctx;
    ctx.rankNum = 2;
    u32 remoteRankId = 5;
    std::vector<hccl::Transport::Buffer> remoteBuf;
    std::vector<hccl::Transport::Buffer> localBuf;

    hccl::Transport::Buffer buf = {};
    buf.addr = reinterpret_cast<void *>(0x1000);
    buf.size = 1024;
    remoteBuf.push_back(buf);
    localBuf.push_back(buf);

    HcclResult ret = HcclAicpuUtils::PostSend(ctx, remoteRankId, remoteBuf, localBuf, true);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(UT_Hccl_Aicpu_Utils, ut_PostSend_When_BufferCountExceedsMax_Expect_HCCL_E_PARA)
{
    AicpuComContext ctx;
    ctx.rankNum = 1;
    u32 remoteRankId = 0;
    std::vector<hccl::Transport::Buffer> remoteBuf;
    std::vector<hccl::Transport::Buffer> localBuf;

    for (int i = 0; i < 10; i++) {
        hccl::Transport::Buffer buf = {};
        buf.addr = reinterpret_cast<void *>(0x1000 + i * 1024);
        buf.size = 1024;
        remoteBuf.push_back(buf);
        localBuf.push_back(buf);
    }

    HcclResult ret = HcclAicpuUtils::PostSend(ctx, remoteRankId, remoteBuf, localBuf, true);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(UT_Hccl_Aicpu_Utils, ut_GetBlockNum_When_Default_Expect_DefaultVal)
{
    u32 ret = HcclAicpuUtils::GetBlockNum(8);
    EXPECT_TRUE(ret > 0);
}

TEST_F(UT_Hccl_Aicpu_Utils, ut_GetBlockIdx_When_Default_Expect_ValidIdx)
{
    u32 ret = HcclAicpuUtils::GetBlockIdx();
    EXPECT_TRUE(ret >= 0);
}