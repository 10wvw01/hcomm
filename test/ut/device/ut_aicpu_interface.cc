/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED.
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <gtest/gtest.h>
#include <mockcpp/mockcpp.hpp>

#ifndef private
#define private public
#define protected public
#endif

#include "hccl_aicpu_interface.h"
#include "aicpu_communicator.h"
#include "aicpu_hccl_process.h"
#include "aicpu_sqe_context.h"
#include "aicpu_hdc_utils.h"

#undef private
#undef protected

using namespace std;
using namespace hccl;

class Test_Aicpu_Interface : public testing::Test {
protected:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    virtual void SetUp() {}
    virtual void TearDown() {
        GlobalMockObject::verify();
    }
};

TEST_F(Test_Aicpu_Interface, test_RunAicpuRpcSrvLaunchV2_When_SuspendingFlagIsSuspending_Expect_ReturnZero)
{
    // 构建 KFCTaskComm 参数
    const std::string groupName = "test_group";
    const std::string tag = "test_tag";

    // 构造 task 结构
    KFCTaskComm task;
    task.context = 0;
    std::memset(&task, 0, sizeof(task));

    // 构造 OpTilingData
    OpTilingData tilingData;
    std::memset(&tilingData, 0, sizeof(OpTilingData));
    tilingData.opType = static_cast<u32>(HcclCMDType::HCCL_CMD_ALLREDUCE);
    tilingData.workflowMode = static_cast<u32>(HcclWorkflowMode::SYSTEM);
    tilingData.isZeroCopy = 0;
    tilingData.isSymmetricMemory = 0;
    std::memcpy(tilingData.tag, tag.c_str(), tag.size());

    // 构造 HcclOpResParam
    HcclOpResParam commParam;
    std::memset(&commParam, 0, sizeof(commParam));
    commParam.hcomId = const_cast<char*>(groupName.c_str());
    commParam.tag = const_cast<char*>(tag.c_str());

    // 将 commParam 指针写入 task.context
    task.context = reinterpret_cast<u64>(&commParam);

    // 构造完整的 args 参数 (task + tilingData)
    constexpr size_t argsSize = sizeof(KFCTaskComm) + sizeof(OpTilingData);
    std::vector<char> argsBuffer(argsSize);
    std::memset(argsBuffer.data(), 0, argsSize);

    // 复制 task 到 args
    std::memcpy(argsBuffer.data(), &task, sizeof(KFCTaskComm));

    // 复制 tilingData 到 args (偏移到 sizeof(KFCTaskComm) 位置)
    std::memcpy(argsBuffer.data() + sizeof(KFCTaskComm), &tilingData, sizeof(OpTilingData));

    // Mock AicpuGetCommbyGroup 返回一个有效的 HcclCommAicpu 指针
    MOCKER(AicpuHcclProcess::AicpuGetCommbyGroup)
        .stubs()
        .will(returnValue(reinterpret_cast<HcclCommAicpu*>(0x1000)));

    // Mock GetSuspendingStatus 将 flag 设置为 isSuspending
    // 这样当 HcclCommAicpu::GetSuspendingFlag 调用此函数时，flag 会被设置为 isSuspending
    HcclComSuspendingFlag suspendingFlag = HcclComSuspendingFlag::isSuspending;
    MOCKER(AicpuHdcUtils::GetSuspendingStatus)
        .stubs()
        .will(invoke(
            [](std::shared_ptr<Hccl::HDCommunicate> h2dTransfer, HcclComSuspendingFlag &flag) -> HcclResult {
                flag = HcclComSuspendingFlag::isSuspending;
                return HCCL_SUCCESS;
            }));

    // Mock AicpuReleaseCommbyGroup 返回成功
    MOCKER(AicpuHcclProcess::AicpuReleaseCommbyGroup)
        .stubs()
        .will(returnValue(HCCL_SUCCESS));

    // 调用函数并验证返回值
    uint32_t ret = RunAicpuRpcSrvLaunchV2(argsBuffer.data());
    EXPECT_EQ(ret, 0);
}
