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

#include "test_base.h"
#include "aicpu_launch_manager.h"

using ::testing::_;
using ::testing::Return;
using namespace hccl;

class LaunchManagerTest : public HcommTestBase {
protected:
    void SetUp() override {
        HcommTestBase::SetUp();
    }

    void TearDown() override {
        HcommTestBase::TearDown();
    }
};

// ============================================================================
// ThreadKernelLaunchImpl 参数校验测试
// ============================================================================

TEST_F(LaunchManagerTest, Test_ThreadKernelLaunchImpl_When_ThreadCountExceedsMax_Expect_ReturnsParaError)
{
    // Arrange
    std::vector<std::shared_ptr<Thread>> threads(SIGNAL_DEV_STREAM_MAX_NUM + 1);
    std::unique_ptr<ThreadHandle[]> handles;
    ThreadKernelLaunchConfig config("", nullptr, "test", false, 0, false, false);

    // Act
    HcclResult ret = AicpuLaunchMgr::ThreadKernelLaunchImpl(threads, handles, config);

    // Assert
    EXPECT_EQ(ret, HCCL_E_PARA);
}

// ============================================================================
// KernelLaunchAicpuCustom 测试
// ============================================================================

TEST_F(LaunchManagerTest, Test_KernelLaunchAicpuCustom_When_Called_Expect_ReturnsSuccess)
{
    // Arrange
    uint64_t context = 0;

    // Act
    HcclResult ret = AicpuLaunchMgr::KernelLaunchAicpuCustom(context, "testKernel", nullptr, nullptr);

    // Assert
    EXPECT_EQ(ret, HCCL_SUCCESS);
}
