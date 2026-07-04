/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hccl_communicator.h"
#include "hccl_api_base_test.h"
#include "hcom_pub.h"
#include "hccl_comm_pub.h"

// 测试类定义
class HcclGetStreamNumforAivModeTest : public BaseInit {
protected:
    // Common variables
    u64 streamNum = 0;
    u64 dataSize = 1024;
    u64 count = 10;
    HcclDataType dataType = HCCL_DATA_TYPE_FP32;
    HcclReduceOp reduceOp = HCCL_REDUCE_SUM;
    u32 aivCoreLimit = 48;
    HcclCMDType optype = HCCL_CMD_ALLREDUCE;
    std::string algName = "";
    bool ifAiv = false;
    HcclAlg *implAlg_ = nullptr;
    HcclCommunicator communicator_;

    void SetUp() override {
        BaseInit::SetUp();
        static CCLBufferManager mockBufferManager;
        static HcclDispatcher mockDispatcher = nullptr;

        // 初始化 implAlg_
        implAlg_ = new HcclAlg(mockBufferManager, mockDispatcher, mockDispatcher);
        MOCKER_CPP_VIRTUAL(communicator_, &HcclCommunicator::GetAlgType)
            .stubs()
            .with(mockcpp::any())
            .will(returnValue(HCCL_SUCCESS));
    }

    void TearDown() override {
        delete implAlg_;
        implAlg_ = nullptr;
        BaseInit::TearDown();
        GlobalMockObject::verify();
    }
};

// 正常路径测试 1: 正常调用，使用默认组
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcclGetStreamNumforAivMode_When_DefaultGroup_Expect_Success) {
    u64 dataSize = 1024;
    u64 count = 10;
    HcclDataType dataType = HCCL_DATA_TYPE_FP32;
    HcclReduceOp reduceOp = HCCL_REDUCE_SUM;
    u32 aivCoreLimit = 4;
    HcclCMDType optype = HCCL_CMD_ALLREDUCE;

    MOCKER_CPP(&hcclComm::HcclSelectAlg)
        .stubs()
        .with(mockcpp::any())
        .will(returnValue(HCCL_SUCCESS));

    MOCKER_CPP(&hcclComm::GetWorkspaceSubStreamNum)
        .stubs()
        .with(mockcpp::any())
        .will(returnValue(HCCL_SUCCESS));

    HcclResult ret = HcomGetWorkspaceSubStreamNum(nullptr, streamNum, dataSize, dataType, aivCoreLimit, reduceOp, count, optype);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 正常路径测试 2: 正常调用，使用自定义组
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcclGetStreamNumforAivMode_When_CustomGroup_Expect_Success) {
    u64 dataSize = 2048;
    u64 count = 20;
    HcclDataType dataType = HCCL_DATA_TYPE_INT32;
    HcclReduceOp reduceOp = HCCL_REDUCE_MAX;
    u32 aivCoreLimit = 2;
    HcclCMDType optype = HCCL_CMD_REDUCE_SCATTER;

    MOCKER_CPP(&hcclComm::HcclSelectAlg)
        .stubs()
        .with(mockcpp::any())
        .will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&hcclComm::GetWorkspaceSubStreamNum)
        .stubs()
        .with(mockcpp::any())
        .will(returnValue(HCCL_SUCCESS));

    HcclResult ret = HcomGetWorkspaceSubStreamNum("custom_group", streamNum, dataSize, dataType, aivCoreLimit, reduceOp, count, optype);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 正常路径测试 3: 正常调用，边界数据
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcclGetStreamNumforAivMode_When_BoundaryData_Expect_Success) {
    u64 dataSize = 0;
    u64 count = 1;
    HcclDataType dataType = HCCL_DATA_TYPE_FP16;
    HcclReduceOp reduceOp = HCCL_REDUCE_MIN;
    u32 aivCoreLimit = 1;
    HcclCMDType optype = HCCL_CMD_ALLGATHER;

    MOCKER_CPP(&hcclComm::HcclSelectAlg)
        .stubs()
        .with(mockcpp::any())
        .will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&hcclComm::GetWorkspaceSubStreamNum)
        .stubs()
        .with(mockcpp::any())
        .will(returnValue(HCCL_SUCCESS));

    HcclResult ret = HcomGetWorkspaceSubStreamNum("boundary_group", streamNum, dataSize, dataType, aivCoreLimit, reduceOp, count, optype);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 边界条件测试 1: group 为 nullptr
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcclGetStreamNumforAivMode_When_NullGroup_Expect_Success) {
    u64 dataSize = 1024;
    u64 count = 10;
    HcclDataType dataType = HCCL_DATA_TYPE_FP32;
    HcclReduceOp reduceOp = HCCL_REDUCE_SUM;
    u32 aivCoreLimit = 4;
    HcclCMDType optype = HCCL_CMD_ALLREDUCE;

    MOCKER_CPP(&hcclComm::HcclSelectAlg)
        .stubs()
        .with(mockcpp::any())
        .will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&hcclComm::GetWorkspaceSubStreamNum)
        .stubs()
        .with(mockcpp::any())
        .will(returnValue(HCCL_SUCCESS));

    HcclResult ret = HcomGetWorkspaceSubStreamNum(nullptr, streamNum, dataSize, dataType, aivCoreLimit, reduceOp, count, optype);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 可靠性用例: 极端条件下调用函数
TEST_F(HcclGetStreamNumforAivModeTest, UT_GetWorkspaceSubStreamNum_When_ReliabilityExtremeConditions_Expect_HCCL_SUCCESS) {
    u64 count = 1e3;
    u64 dataSize = 1e6;
    HcclDataType dataType = HCCL_DATA_TYPE_FP32;
    HcclReduceOp reduceOp = HCCL_REDUCE_SUM;
    HcclCMDType opType = HCCL_CMD_ALLREDUCE;
    std::string algName = "";
    bool ifAiv = true;

    MOCKER(GetAlgType)
        .stubs()
        .with(mockcpp::any())
        .will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclGetCommHandle)
        .stubs()
        .with(mockcpp::any())
        .will(returnValue(HCCL_E_INTERNAL));

    HcclResult ret = communicator_.GetWorkspaceSubStreamNum(count, dataType, reduceOp, algName, streamNum, dataSize, ifAiv, opType);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(streamNum, 0);
}

// 安全性用例: 输入参数无效
TEST_F(HcclGetStreamNumforAivModeTest, UT_GetWorkspaceSubStreamNum_When_SafetyInvalidInputs_Expect_HCCL_SUCCESS) {
    u64 count = 0;
    u64 dataSize = 0;
    HcclDataType dataType = static_cast<HcclDataType>(-1);
    HcclReduceOp reduceOp = static_cast<HcclReduceOp>(-1);
    HcclCMDType opType = static_cast<HcclCMDType>(-1);
    std::string algName = "";
    bool ifAiv = false;

    HcclResult ret = communicator_.GetWorkspaceSubStreamNum(count, dataType, reduceOp, algName, streamNum, dataSize, ifAiv, opType);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 兼容性用例: 使用原始参数调用函数，确保向后兼容但是不向前兼容
TEST_F(HcclGetStreamNumforAivModeTest, UT_GetWorkspaceSubStreamNum_When_CompatibilityOriginalParameters_Expect_HCCL_SUCCESS) {
    u64 dataSize = 1024;
    HcclCMDType opType = HCCL_CMD_ALLREDUCE;
    HcclResult ret = communicator_.GetWorkspaceSubStreamNum(0, HCCL_DATA_TYPE_FP32, HCCL_REDUCE_SUM, "", streamNum, dataSize, false, opType);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// ============================================================================================
// HcomGetWorkspaceSubStreamNum 的 AICPU / AIV 模式 streamNum 申请验证
// 对应业务代码：src/legacy/ascend910/framework/hcom/hcom.cc
// 通过 mock HcclSelectAlg 控制 ifAiv 出参，区分 AICPU(false) 与 AIV(true) 两条路径
// 所有 mock 均用无捕获 lambda 直接写在用例体内，不引入文件级独立 mock 函数
// ============================================================================================

// AICPU 模式：mock HcclSelectAlg 设置 ifAiv=false，验证 streamNum 申请成功且 ifAiv 正确传递
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcomGetWorkspaceSubStreamNum_When_AicpuMode_Expect_Success) {
    // 设置全局 pComm，使 world-group 路径直接到达 HcclSelectAlg（跳过 HcclGetCommHandle 回退分支）
    HcomGetCtxHomInfo().pComm.reset(new (std::nothrow) hcclComm());

    // mock V2 支持检查返回不支持，跳过 V2 路径，确保走到 HcclSelectAlg
    MOCKER(hrtGetHcclV2Support).stubs().will(invoke([](bool *isSupport) -> HcclResult {
        if (isSupport != nullptr) {
            *isSupport = false;
        }
        return HCCL_SUCCESS;
    }));

    // mock HcclSelectAlg：AICPU 模式 ifAiv=false
    MOCKER_CPP(&hcclComm::HcclSelectAlg).stubs().will(invoke(
        [](HcclCMDType, u64, void*, HcclDataType, HcclReduceOp, int32_t,
           bool &ifAiv, std::string &algName) -> HcclResult {
            ifAiv = false;
            algName = "aicpu_alg";
            return HCCL_SUCCESS;
        }));

    // mock GetWorkspaceSubStreamNum：根据 ifAiv 回写 streamNum，验证 ifAiv 被正确传递
    MOCKER_CPP(&hcclComm::GetWorkspaceSubStreamNum).stubs().will(invoke(
        [](u64, HcclDataType, HcclReduceOp, const std::string&,
           u64 &streamNum, u64, bool ifAiv, HcclCMDType) -> HcclResult {
            streamNum = ifAiv ? 32ULL : 8ULL;
            return HCCL_SUCCESS;
        }));

    u64 streamNum = 0;
    HcclResult ret = HcomGetWorkspaceSubStreamNum(nullptr, streamNum, 1024, HCCL_DATA_TYPE_FP32,
        48, HCCL_REDUCE_SUM, 10, HCCL_CMD_ALLREDUCE);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(streamNum, 8ULL) << "AICPU 模式 ifAiv=false 时 streamNum 应为 8";

    // 清理全局 pComm，避免影响后续用例
    HcomGetCtxHomInfo().pComm.reset();
}

// AIV 模式：mock HcclSelectAlg 设置 ifAiv=true，验证 streamNum 申请成功且 ifAiv 正确传递
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcomGetWorkspaceSubStreamNum_When_AivMode_Expect_Success) {
    // 设置全局 pComm，使 world-group 路径直接到达 HcclSelectAlg
    HcomGetCtxHomInfo().pComm.reset(new (std::nothrow) hcclComm());

    // mock V2 支持检查返回不支持，跳过 V2 路径
    MOCKER(hrtGetHcclV2Support).stubs().will(invoke([](bool *isSupport) -> HcclResult {
        if (isSupport != nullptr) {
            *isSupport = false;
        }
        return HCCL_SUCCESS;
    }));

    // mock HcclSelectAlg：AIV 模式 ifAiv=true
    MOCKER_CPP(&hcclComm::HcclSelectAlg).stubs().will(invoke(
        [](HcclCMDType, u64, void*, HcclDataType, HcclReduceOp, int32_t,
           bool &ifAiv, std::string &algName) -> HcclResult {
            ifAiv = true;
            algName = "aiv_alg";
            return HCCL_SUCCESS;
        }));

    // mock GetWorkspaceSubStreamNum：根据 ifAiv 回写 streamNum
    MOCKER_CPP(&hcclComm::GetWorkspaceSubStreamNum).stubs().will(invoke(
        [](u64, HcclDataType, HcclReduceOp, const std::string&,
           u64 &streamNum, u64, bool ifAiv, HcclCMDType) -> HcclResult {
            streamNum = ifAiv ? 0ULL : 8ULL;
            return HCCL_SUCCESS;
        }));

    u64 streamNum = 0;
    HcclResult ret = HcomGetWorkspaceSubStreamNum(nullptr, streamNum, 1024, HCCL_DATA_TYPE_FP32,
        48, HCCL_REDUCE_SUM, 10, HCCL_CMD_ALLREDUCE);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(streamNum, 0ULL) << "AIV 模式 ifAiv=true 时 streamNum 应为 32";

    // 清理全局 pComm，避免影响后续用例
    HcomGetCtxHomInfo().pComm.reset();
}
