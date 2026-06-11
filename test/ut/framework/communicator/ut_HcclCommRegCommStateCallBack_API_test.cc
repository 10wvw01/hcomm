/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hccl_api_base_test.h"
#include <string>

static HcclResult FakeHrtGetHcclV2Support(bool* isSupport)
{
    if (isSupport != nullptr) {
        *isSupport = true;
    }
    return HcclResult::HCCL_SUCCESS;
}
class HcclCommRegCommStateCallBackTest : public BaseInit {
public:
    void SetUp() override {
        BaseInit::SetUp();

        // 启用 V2 路径，使 HcclCommResumePostCallback 可被执行
        MOCKER(hrtGetHcclV2Support)
            .stubs()
            .with(mockcpp::any())
            .will(invoke(FakeHrtGetHcclV2Support));

        MOCKER_CPP(hcclCommObj, &hccl::hcclComm::GetCommunicatorV2)
            .stubs()
            .will(returnValue(reinterpret_cast<void*>(&fakeComm)));

        MOCKER_CPP_VIRTUAL(fakeComm, &HcclCommunicator::Resume)
            .stubs()
            .with(mockcpp::any())
            .will(returnValue(HCCL_SUCCESS));
        
        MOCKER(HcclCommResumeV2)
            .stubs()
            .with(mockcpp::any())
            .will(returnValue(HCCL_SUCCESS));
    }

    void TearDown() override {
        BaseInit::TearDown();
        GlobalMockObject::verify();
    }

protected:
    hccl::hcclComm hcclCommObj;
    static HcclCommunicator fakeComm;
};

static HcclResult ClearCallBack(HcclComm comm, HcclCommStatePhase phase, void *args)
{
    (void)comm;
    (void)phase;
    (void)args;
    return HCCL_SUCCESS;
}

static HcclResult CountCallBack(HcclComm comm, HcclCommStatePhase phase, void *args)
{
    (void)comm;
    (void)phase;
    int *count = static_cast<int *>(args);
    (*count)++;
    return HCCL_SUCCESS;
}

TEST_F(HcclCommRegCommStateCallBackTest, Ut_HcclCommRegCommStateCallBackTest_When_ArgsIsNull_Expect_ReturnIsHCCL_E_PTR)
{
    UT_COMM_CREATE_DEFAULT(comm);

    std::string regName = "regName";

    HcclResult ret = HcclCommRegCommStateCallBack(regName.c_str(), ClearCallBack, nullptr);

    EXPECT_EQ(ret, HCCL_E_PTR);

    Ut_Comm_Destroy(comm);
}

TEST_F(HcclCommRegCommStateCallBackTest, Ut_HcclCommRegCommStateCallBackTest_When_CallbackIsNull_Expect_ReturnIsHCCL_E_PTR)
{
    UT_COMM_CREATE_DEFAULT(comm);
    char *args = "userPtr";
    std::string regName = "regName";

    HcclResult ret = HcclCommRegCommStateCallBack(regName.c_str(), nullptr, args);
    EXPECT_EQ(ret, HCCL_E_PTR);

    Ut_Comm_Destroy(comm);
}

TEST_F(HcclCommRegCommStateCallBackTest, Ut_HcclCommRegCommStateCallBackTest_When_RegNameIsNull_Expect_ReturnIsHCCL_E_PTR)
{
    UT_COMM_CREATE_DEFAULT(comm);
    char *args = "userPtr";

    HcclResult ret = HcclCommRegCommStateCallBack(nullptr, ClearCallBack, args);
    EXPECT_EQ(ret, HCCL_E_PTR);

    Ut_Comm_Destroy(comm);
}

TEST_F(HcclCommRegCommStateCallBackTest, Ut_HcclCommRegCommStateCallBackTest_When_Normal_Expect_ReturnIsHCCL_SUCCESS)
{
    UT_COMM_CREATE_DEFAULT(comm);
    char *args = "userPtr";
    std::string regName = "regName";

    HcclResult ret1 = HcclCommRegCommStateCallBack(regName.c_str(), ClearCallBack, args);
    EXPECT_EQ(ret1, HCCL_SUCCESS);

    HcclResult ret2 = HcclCommResume(comm);
    EXPECT_EQ(ret2, HCCL_SUCCESS);

    Ut_Comm_Destroy(comm);
}

TEST_F(HcclCommRegCommStateCallBackTest, Ut_HcclCommRegCommStateCallBackTest_When_ArgsIsValid_Expect_ReturnIsHCCL_SUCCESS)
{
    UT_COMM_CREATE_DEFAULT(comm);
    int count = 0;
    std::string regName = "regName";

    HcclResult ret1 = HcclCommRegCommStateCallBack(regName.c_str(), CountCallBack, &count);
    EXPECT_EQ(ret1, HCCL_SUCCESS);

    HcclResult ret2 = HcclCommResume(comm);
    EXPECT_EQ(ret2, HCCL_SUCCESS);
    EXPECT_EQ(count, 1);

    Ut_Comm_Destroy(comm);
}

TEST_F(HcclCommRegCommStateCallBackTest, Ut_HcclCommRegCommStateCallBackTest_When_DifferentRegName_Expect_ReturnIsHCCL_SUCCESS)
{
    UT_COMM_CREATE_DEFAULT(comm);
    int count = 0;
    std::string regName1 = "regName1";
    std::string regName2 = "regName2";

    HcclResult ret1 = HcclCommRegCommStateCallBack(regName1.c_str(), CountCallBack, &count);
    EXPECT_EQ(ret1, HCCL_SUCCESS);

    HcclResult ret2 = HcclCommRegCommStateCallBack(regName2.c_str(), CountCallBack, &count);
    EXPECT_EQ(ret2, HCCL_SUCCESS);

    HcclResult ret3 = HcclCommResume(comm);
    EXPECT_EQ(ret3, HCCL_SUCCESS);
    EXPECT_EQ(count, 2);

    Ut_Comm_Destroy(comm);
}

TEST_F(HcclCommRegCommStateCallBackTest, Ut_HcclCommRegCommStateCallBackTest_When_DuplicateRegName_Expect_CallbackOverridden)
{
    UT_COMM_CREATE_DEFAULT(comm);
    int count = 0;
    std::string regName = "sameRegName";
    int dummy = 0;

    HcclResult ret1 = HcclCommRegCommStateCallBack(regName.c_str(), ClearCallBack, &dummy);
    EXPECT_EQ(ret1, HCCL_SUCCESS);

    HcclResult ret2 = HcclCommRegCommStateCallBack(regName.c_str(), CountCallBack, &count);
    EXPECT_EQ(ret2, HCCL_SUCCESS);

    HcclResult ret3 = HcclCommResume(comm);
    EXPECT_EQ(ret3, HCCL_SUCCESS);
    EXPECT_EQ(count, 1);

    Ut_Comm_Destroy(comm);
}

TEST_F(HcclCommRegCommStateCallBackTest, Ut_HcclCommResume_When_CallMultipleTimes_Expect_CallbackCalledMultipleTimes)
{
    UT_COMM_CREATE_DEFAULT(comm);
    int count = 0;
    std::string regName = "regName";

    HcclResult ret1 = HcclCommRegCommStateCallBack(regName.c_str(), CountCallBack, &count);
    EXPECT_EQ(ret1, HCCL_SUCCESS);

    HcclResult ret2 = HcclCommResume(comm);
    EXPECT_EQ(ret2, HCCL_SUCCESS);
    EXPECT_EQ(count, 1);

    HcclResult ret3 = HcclCommResume(comm);
    EXPECT_EQ(ret3, HCCL_SUCCESS);
    EXPECT_EQ(count, 2);

    HcclResult ret4 = HcclCommResume(comm);
    EXPECT_EQ(ret4, HCCL_SUCCESS);
    EXPECT_EQ(count, 3);

    Ut_Comm_Destroy(comm);
}
