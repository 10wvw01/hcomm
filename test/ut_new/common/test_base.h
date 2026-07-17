/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef UT_COMMON_TEST_BASE_H
#define UT_COMMON_TEST_BASE_H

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

using ::testing::_;
using ::testing::Return;

class HcommTestBase : public ::testing::Test {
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

private:
};

#endif  // UT_COMMON_TEST_BASE_H
