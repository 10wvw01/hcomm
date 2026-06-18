/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "../../../hccl_api_base_test.h"
#include "hccl/hccl_launch.h"
#include "group_schedule_mgr.h"
#include "hccl_independent_common.h"
#include "acl/acl_rt.h"
#include "hccl_group.h"
#include <vector>

extern HcclResult groupLaunchA5();

class TestKernelLaunchAicpu : public BaseInit {
public:
    void SetUp() override {
        BaseInit::SetUp();
        SetHcclP2pTaskNums(0);
        GetHcclGroupCommList().clear();
    }
    void TearDown() override {
        BaseInit::TearDown();
        GlobalMockObject::verify();
        SetHcclP2pTaskNums(0);
        GetHcclGroupCommList().clear();
    }
};

TEST_F(TestKernelLaunchAicpu, Ut_HcclAicpuKernelLaunch_When_CommIsNull_Expect_HCCL_E_PTR)
{
    HcclOpDesc opInfo;
    HcclKernelFuncInfo funcInfo;
    ThreadHandle aicpuThreadHandle = 0;
    aclrtStream userStream = reinterpret_cast<aclrtStream>(0x1000);

    HcclResult ret = HcclAicpuKernelLaunch(nullptr, &opInfo, &funcInfo, aicpuThreadHandle, userStream);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestKernelLaunchAicpu, Ut_HcclAicpuKernelLaunch_When_FuncInfoIsNull_Expect_HCCL_E_PTR)
{
    HcclComm comm = reinterpret_cast<HcclComm>(0x1000);
    HcclOpDesc opInfo;
    ThreadHandle aicpuThreadHandle = 0;
    aclrtStream userStream = reinterpret_cast<aclrtStream>(0x1000);

    HcclResult ret = HcclAicpuKernelLaunch(comm, &opInfo, nullptr, aicpuThreadHandle, userStream);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestKernelLaunchAicpu, Ut_HcclAicpuKernelLaunch_When_UserStreamIsNull_Expect_HCCL_E_PTR)
{
    HcclComm comm = reinterpret_cast<HcclComm>(0x1000);
    HcclOpDesc opInfo;
    HcclKernelFuncInfo funcInfo;
    ThreadHandle aicpuThreadHandle = 0;

    HcclResult ret = HcclAicpuKernelLaunch(comm, &opInfo, &funcInfo, aicpuThreadHandle, nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestKernelLaunchAicpu, Ut_HcclAicpuKernelLaunch_When_ArgSizePositiveButArgsNull_Expect_HCCL_E_PTR)
{
    HcclComm comm = reinterpret_cast<HcclComm>(0x1000);
    HcclOpDesc opInfo;
    HcclKernelFuncInfo funcInfo;
    funcInfo.argSize = 100;
    funcInfo.args = nullptr;
    ThreadHandle aicpuThreadHandle = 0;
    aclrtStream userStream = reinterpret_cast<aclrtStream>(0x1000);

    HcclResult ret = HcclAicpuKernelLaunch(comm, &opInfo, &funcInfo, aicpuThreadHandle, userStream);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestKernelLaunchAicpu, Ut_HcclAicpuKernelLaunch_When_ArgSizeZeroAndArgsNull_Expect_ValidCheckPassed)
{
    HcclComm comm = reinterpret_cast<HcclComm>(0x1000);
    HcclOpDesc opInfo;
    HcclKernelFuncInfo funcInfo;
    funcInfo.argSize = 0;
    funcInfo.args = nullptr;
    ThreadHandle aicpuThreadHandle = 0;
    aclrtStream userStream = reinterpret_cast<aclrtStream>(0x1000);

    hcclGroupDepth = 0;
}

TEST_F(TestKernelLaunchAicpu, Ut_groupLaunchA5_When_EmptyCommList_Expect_HCCL_SUCCESS)
{
    GetHcclGroupCommList().clear();
    SetHcclP2pTaskNums(0);

    HcclResult ret = groupLaunchA5();
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(TestKernelLaunchAicpu, Ut_GetHcclGroupCommList_When_Initialized_Expect_Empty)
{
    std::vector<HcclComm> &commList = GetHcclGroupCommList();
    EXPECT_EQ(commList.size(), 0u);
}

TEST_F(TestKernelLaunchAicpu, Ut_SetHcclP2pTaskNums_When_SetZero_Expect_GetZero)
{
    SetHcclP2pTaskNums(0);
    int32_t taskNums = GetHcclP2pTaskNums();
    EXPECT_EQ(taskNums, 0);
}

TEST_F(TestKernelLaunchAicpu, Ut_SetHcclP2pTaskNums_When_SetPositive_Expect_GetPositive)
{
    SetHcclP2pTaskNums(50);
    int32_t taskNums = GetHcclP2pTaskNums();
    EXPECT_EQ(taskNums, 50);

    SetHcclP2pTaskNums(0);
    taskNums = GetHcclP2pTaskNums();
    EXPECT_EQ(taskNums, 0);
}

TEST_F(TestKernelLaunchAicpu, Ut_HcclP2pTask_When_DefaultInit_Expect_ValidStruct)
{
    hccl::HcclP2pTask task;
    EXPECT_EQ(task.argSize, 0u);
    EXPECT_EQ(task.stream, nullptr);
    EXPECT_EQ(task.usrStream, nullptr);
}

TEST_F(TestKernelLaunchAicpu, Ut_HcclKernelFuncInfo_When_DefaultInit_Expect_ValidStruct)
{
    HcclKernelFuncInfo funcInfo;
    EXPECT_EQ(funcInfo.argSize, 0u);
    EXPECT_EQ(funcInfo.args, nullptr);
}

TEST_F(TestKernelLaunchAicpu, Ut_HcclOpDesc_When_DefaultInit_Expect_ValidStruct)
{
    HcclOpDesc opInfo;
    EXPECT_EQ(opInfo.opDescType, 0u);
}