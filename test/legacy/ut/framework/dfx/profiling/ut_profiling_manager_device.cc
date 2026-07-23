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
#include <mockcpp/mokc.h>
#include <mockcpp/mockcpp.hpp>
#include <cstring>
#define private public
#include "profiling_manager_device.h"
#undef private

using namespace dfx;

class ProfilingManagerDeviceTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "ProfilingManagerDeviceTest SetUP" << std::endl;
    }

    static void TearDownTestCase()
    {
        std::cout << "ProfilingManagerDeviceTest TearDown" << std::endl;
    }

    virtual void SetUp()
    {
        ProfilingManager::isL0Open_ = false;
        ProfilingManager::isL1Open_ = false;
        ProfilingManager::tagOpInfoMap_.clear();
        ProfilingManager::streamToTagMap_.clear();
        ProfilingManager::streamToSqeIdxMap_.clear();
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        ProfilingManager::tagOpInfoMap_.clear();
        ProfilingManager::streamToTagMap_.clear();
        ProfilingManager::streamToSqeIdxMap_.clear();
    }
};

TEST_F(ProfilingManagerDeviceTest, Ut_IsL1fromOffToOn_When_L1SwitchFromOffToOn_Expect_TrueWithLogFrom)
{
    ProfilingManager::isL1Open_ = false;
    EXPECT_FALSE(ProfilingManager::IsL1fromOffToOn());

    ProfilingManager::SetProL1On(true);
    EXPECT_TRUE(ProfilingManager::IsL1fromOffToOn());

    ProfilingManager::SetProL1On(false);
}

TEST_F(ProfilingManagerDeviceTest, Ut_GetProfInfoByStreamId_When_StreamNotFound_Expect_LogWithNotFound)
{
    ProfCommInfo profInfo;
    HcclResult ret = ProfilingManager::GetProfInfoByStreamId(999, profInfo);
    EXPECT_NE(ret, HCCL_SUCCESS);
}

TEST_F(ProfilingManagerDeviceTest, Ut_GetProfInfoByStreamId_When_TagNotFound_Expect_LogWithTagNotFound)
{
    {
        std::lock_guard<std::mutex> lock(ProfilingManager::streamMutex_);
        ProfilingManager::streamToTagMap_[100] = "nonexistent_tag";
    }

    ProfCommInfo profInfo;
    HcclResult ret = ProfilingManager::GetProfInfoByStreamId(100, profInfo);
    EXPECT_NE(ret, HCCL_SUCCESS);
}

TEST_F(ProfilingManagerDeviceTest, Ut_AddProfInfoByStreamId_When_NewStream_Expect_Success)
{
    ProfCommInfo profInfo(12345, 8, 0);
    HcclResult ret = ProfilingManager::AddProfInfoByStreamId(200, "test_tag_add", profInfo);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(ProfilingManagerDeviceTest, Ut_AddProfInfoByStreamId_When_StreamAlreadyExists_Expect_LogWithUpdate)
{
    ProfCommInfo profInfo1(11111, 4, 0);
    ProfCommInfo profInfo2(22222, 8, 1);

    HcclResult ret = ProfilingManager::AddProfInfoByStreamId(300, "test_tag_update", profInfo1);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = ProfilingManager::AddProfInfoByStreamId(300, "test_tag_update", profInfo2);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(ProfilingManagerDeviceTest, Ut_GetStartReportSqeIdx_When_StreamNotFound_Expect_LogWithNotFound)
{
    u32 idx = ProfilingManager::GetStartReportSqeIdx(500);
    EXPECT_EQ(idx, 0u);
}

TEST_F(ProfilingManagerDeviceTest, Ut_UpdateStartReportSqeIdx_When_StreamNotFound_Expect_LogWithNotFound)
{
    HcclResult ret = ProfilingManager::UpdateStartReportSqeIdx(600, 100);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(ProfilingManagerDeviceTest, Ut_UpdateStartReportSqeIdx_When_StreamExists_Expect_UpdateIdx)
{
    ProfilingManager::GetStartReportSqeIdx(700);

    HcclResult ret = ProfilingManager::UpdateStartReportSqeIdx(700, 50);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    u32 idx = ProfilingManager::GetStartReportSqeIdx(700);
    EXPECT_EQ(idx, 50u);
}

TEST_F(ProfilingManagerDeviceTest, Ut_GetProfHashId_When_NullName_Expect_Invalid)
{
    uint64_t result = ProfilingManager::GetProfHashId(nullptr, 0);
    EXPECT_EQ(result, INVALID_U64);
}

TEST_F(ProfilingManagerDeviceTest, Ut_GetProfHashId_When_ZeroLen_Expect_Invalid)
{
    uint64_t result = ProfilingManager::GetProfHashId("test", 0);
    EXPECT_EQ(result, INVALID_U64);
}
