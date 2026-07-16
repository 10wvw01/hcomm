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
#include "gmock/gmock.h"
#include "acl_rt/mock_acl_rt.h"
// #include "mock_c_sec.h"
// #include "mock_metadef.h"
// #include "mock_runtime.h"
// #include "mock_hal.h"
// #include "mock_dlog.h"
// #include "mock_sal.h"
// #include "mock_msprof.h"
// #include "mock_mmpa.h"

#include "threads/thread.h"

using ::testing::_;
using ::testing::Return;

class CommEngineResTest : public ::testing::Test {
protected:
    MockAclRt mockAclRt;
    // MockCSec mockCSec;
    // MockMetadef mockMetadef;
    // MockRuntime mockRuntime;
    // MockHal mockHal;
    // MockDlog mockDlog;
    // MockSal mockSal;
    // MockMsprof mockMsprof;
    // MockMmpa mockMmpa;

    void SetUp() override {
        g_mockAclRt = &mockAclRt;
        // g_mockCSec = &mockCSec;
        // g_mockMetadef = &mockMetadef;
        // g_mockRuntime = &mockRuntime;
        // g_mockHal = &mockHal;
        // g_mockDlog = &mockDlog;
        // g_mockSal = &mockSal;
        // g_mockMsprof = &mockMsprof;
        // g_mockMmpa = &mockMmpa;

        ON_CALL(mockAclRt, aclrtSetDevice(_)).WillByDefault(Return(ACL_SUCCESS));
        // ON_CALL(mockRuntime, hrtGetDevice(_)).WillByDefault(Return(HCCL_SUCCESS));
        // ON_CALL(mockRuntime, hrtGetDeviceType(_)).WillByDefault(Return(HCCL_SUCCESS));
        // ON_CALL(mockRuntime, hrtGetDevicePhyIdByIndex(_, _)).WillByDefault(Return(HCCL_SUCCESS));
        // ON_CALL(mockRuntime, hrtGetTaskIdAndStreamID(_, _)).WillByDefault(Return(HCCL_SUCCESS));
        // ON_CALL(mockHal, GetRunSideIsDevice(_)).WillByDefault(Return(HCCL_SUCCESS));
        // ON_CALL(mockDlog, CheckLogLevel(_, _)).WillByDefault(Return(0));
    }

    void TearDown() override {
        g_mockAclRt = nullptr;
        // g_mockCSec = nullptr;
        // g_mockMetadef = nullptr;
        // g_mockRuntime = nullptr;
        // g_mockHal = nullptr;
        // g_mockDlog = nullptr;
        // g_mockSal = nullptr;
        // g_mockMsprof = nullptr;
        // g_mockMmpa = nullptr;
    }
};

TEST_F(CommEngineResTest, CommEngineToNotifyLoadType_CpuEngine_ReturnsHostNotify)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::CommEngineToNotifyLoadType(COMM_ENGINE_CPU, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::NotifyLoadType::HOST_NOTIFY);
}

TEST_F(CommEngineResTest, CommEngineToNotifyLoadType_CpuTsEngine_ReturnsHostNotify)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::CommEngineToNotifyLoadType(COMM_ENGINE_CPU_TS, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::NotifyLoadType::HOST_NOTIFY);
}

TEST_F(CommEngineResTest, CommEngineToNotifyLoadType_AicpuEngine_ReturnsDeviceNotify)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::CommEngineToNotifyLoadType(COMM_ENGINE_AICPU, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::NotifyLoadType::DEVICE_NOTIFY);
}

TEST_F(CommEngineResTest, CommEngineToNotifyLoadType_AicpuTsEngine_ReturnsDeviceNotify)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::CommEngineToNotifyLoadType(COMM_ENGINE_AICPU_TS, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::NotifyLoadType::DEVICE_NOTIFY);
}

TEST_F(CommEngineResTest, CommEngineToNotifyLoadType_CcuEngine_ReturnsHostNotify)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::CommEngineToNotifyLoadType(COMM_ENGINE_CCU, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::NotifyLoadType::HOST_NOTIFY);
}

TEST_F(CommEngineResTest, CommEngineToNotifyLoadType_ReservedEngine_ReturnsError)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::CommEngineToNotifyLoadType(COMM_ENGINE_RESERVED, type), HCCL_E_PARA);
}

TEST_F(CommEngineResTest, CommHostEngineToNotifyLoadType_CpuEngine_ReturnsHostNotify)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::CommHostEngineToNotifyLoadType(COMM_ENGINE_CPU, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::NotifyLoadType::HOST_NOTIFY);
}

TEST_F(CommEngineResTest, CommHostEngineToNotifyLoadType_CcuEngine_ReturnsHostNotify)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::CommHostEngineToNotifyLoadType(COMM_ENGINE_CCU, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::NotifyLoadType::HOST_NOTIFY);
}

TEST_F(CommEngineResTest, CommHostEngineToNotifyLoadType_AicpuEngine_ReturnsError)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::CommHostEngineToNotifyLoadType(COMM_ENGINE_AICPU, type), HCCL_E_PARA);
}

TEST_F(CommEngineResTest, CommEngineToStreamType_CpuEngine_ReturnsOnline)
{
    hccl::StreamType type;
    EXPECT_EQ(hccl::CommEngineToStreamType(COMM_ENGINE_CPU, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::StreamType::STREAM_TYPE_ONLINE);
}

TEST_F(CommEngineResTest, CommEngineToStreamType_AicpuEngine_ReturnsDevice)
{
    hccl::StreamType type;
    EXPECT_EQ(hccl::CommEngineToStreamType(COMM_ENGINE_AICPU, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::StreamType::STREAM_TYPE_DEVICE);
}

TEST_F(CommEngineResTest, CommEngineToStreamType_AivEngine_ReturnsError)
{
    hccl::StreamType type;
    EXPECT_EQ(hccl::CommEngineToStreamType(COMM_ENGINE_AIV, type), HCCL_E_PARA);
}

TEST_F(CommEngineResTest, ValidateThreadParams_ValidParams_ReturnsSuccess)
{
    EXPECT_EQ(hccl::ValidateThreadParams(1, 0), HCCL_SUCCESS);
    EXPECT_EQ(hccl::ValidateThreadParams(1, 64), HCCL_SUCCESS);
    EXPECT_EQ(hccl::ValidateThreadParams(999, 32), HCCL_SUCCESS);
}

TEST_F(CommEngineResTest, ValidateThreadParams_ZeroThreadNum_ReturnsError)
{
    EXPECT_NE(hccl::ValidateThreadParams(0, 0), HCCL_SUCCESS);
}

TEST_F(CommEngineResTest, ValidateThreadParams_TooManyThreads_ReturnsError)
{
    EXPECT_NE(hccl::ValidateThreadParams(1001, 0), HCCL_SUCCESS);
}

TEST_F(CommEngineResTest, ValidateThreadParams_TooManyNotifies_ReturnsError)
{
    EXPECT_NE(hccl::ValidateThreadParams(1, 65), HCCL_SUCCESS);
}

TEST_F(CommEngineResTest, GetNotifyLoadType_CpuTs_ReturnsHostNotify)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::GetNotifyLoadType(COMM_ENGINE_CPU, THREAD_TYPE_TS, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::NotifyLoadType::HOST_NOTIFY);
}

TEST_F(CommEngineResTest, GetNotifyLoadType_AicpuTs_ReturnsDeviceNotify)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::GetNotifyLoadType(COMM_ENGINE_AICPU, THREAD_TYPE_TS, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::NotifyLoadType::DEVICE_NOTIFY);
}

TEST_F(CommEngineResTest, GetStreamType_CpuTs_ReturnsOnline)
{
    hccl::StreamType type;
    EXPECT_EQ(hccl::GetStreamType(COMM_ENGINE_CPU, THREAD_TYPE_TS, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::StreamType::STREAM_TYPE_ONLINE);
}

TEST_F(CommEngineResTest, GetStreamType_AicpuTs_ReturnsDevice)
{
    hccl::StreamType type;
    EXPECT_EQ(hccl::GetStreamType(COMM_ENGINE_AICPU, THREAD_TYPE_TS, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::StreamType::STREAM_TYPE_DEVICE);
}

TEST_F(CommEngineResTest, GetNotifyLoadType_AivTs_ReturnsHostNotify)
{
    hccl::NotifyLoadType type;
    EXPECT_EQ(hccl::GetNotifyLoadType(COMM_ENGINE_AIV, THREAD_TYPE_TS, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::NotifyLoadType::HOST_NOTIFY);
}

TEST_F(CommEngineResTest, GetStreamType_AivTs_ReturnsOnline)
{
    hccl::StreamType type;
    EXPECT_EQ(hccl::GetStreamType(COMM_ENGINE_AIV, THREAD_TYPE_TS, type), HCCL_SUCCESS);
    EXPECT_EQ(type, hccl::StreamType::STREAM_TYPE_ONLINE);
}
