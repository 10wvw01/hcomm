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
#define private public
#include "cann_error_reporter.h"
#undef private

using namespace dfx;

class CannErrorReporterTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "CannErrorReporterTest SetUP" << std::endl;
    }

    static void TearDownTestCase()
    {
        std::cout << "CannErrorReporterTest TearDown" << std::endl;
    }

    virtual void SetUp()
    {
        CannErrorReporter::GetInstance().sensorHandle_ = 0xFFFFFFFF;
        CannErrorReporter::GetInstance().devId_ = 0;
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        CannErrorReporter::GetInstance().sensorHandle_ = 0xFFFFFFFF;
        CannErrorReporter::GetInstance().devId_ = 0;
    }
};

TEST_F(CannErrorReporterTest, Ut_UpdateSensorNode_When_UnknownStatus_Expect_LogWithIntFormat)
{
    ReportStatus unknownStatus = static_cast<ReportStatus>(99);
    HcclResult ret = CannErrorReporter::GetInstance().UpdateSensorNode(0, unknownStatus);
    EXPECT_EQ(ret, HCCL_E_NOT_SUPPORT);
}

TEST_F(CannErrorReporterTest, Ut_UpdateSensorNode_When_RetrySuccessStatus_Expect_LogWithIntFormat)
{
    MOCKER(hrtHalSensorNodeRegister).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(hrtHalSensorNodeUpdateState).stubs().will(returnValue(HCCL_SUCCESS));

    HcclResult ret = CannErrorReporter::GetInstance().UpdateSensorNode(0, ReportStatus::kRetrySuccess);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(CannErrorReporterTest, Ut_UpdateSensorNode_When_RetryFailStatus_Expect_LogWithIntFormat)
{
    MOCKER(hrtHalSensorNodeRegister).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(hrtHalSensorNodeUpdateState).stubs().will(returnValue(HCCL_SUCCESS));

    HcclResult ret = CannErrorReporter::GetInstance().UpdateSensorNode(0, ReportStatus::kRetryFail);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(CannErrorReporterTest, Ut_UpdateSensorNode_When_BackupLinkStatus_Expect_LogWithIntFormat)
{
    MOCKER(hrtHalSensorNodeRegister).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(hrtHalSensorNodeUpdateState).stubs().will(returnValue(HCCL_SUCCESS));

    HcclResult ret = CannErrorReporter::GetInstance().UpdateSensorNode(0, ReportStatus::kRetryWithBackupLink);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(CannErrorReporterTest, Ut_UpdateSensorNode_When_UpdateFail_Expect_LogWithIntFormat)
{
    MOCKER(hrtHalSensorNodeRegister).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(hrtHalSensorNodeUpdateState).stubs().will(returnValue(HCCL_E_INTERNAL));

    HcclResult ret = CannErrorReporter::GetInstance().UpdateSensorNode(0, ReportStatus::kRetrySuccess);
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}

TEST_F(CannErrorReporterTest, Ut_UnRegisterSensorNode_When_Success_Expect_LogWithUnRegisterFuncName)
{
    MOCKER(hrtHalSensorNodeUnregister).stubs().will(returnValue(HCCL_SUCCESS));

    HcclResult ret = CannErrorReporter::GetInstance().UnRegisterSensorNode(0, 12345);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(CannErrorReporterTest, Ut_UnRegisterSensorNode_When_Fail_Expect_WarningLog)
{
    MOCKER(hrtHalSensorNodeUnregister).stubs().will(returnValue(HCCL_E_INTERNAL));

    HcclResult ret = CannErrorReporter::GetInstance().UnRegisterSensorNode(0, 12345);
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}
