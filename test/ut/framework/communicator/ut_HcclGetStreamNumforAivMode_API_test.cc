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
#include "workflow_pub.h"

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

    void SetUp() override
    {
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

    void TearDown() override
    {
        delete implAlg_;
        implAlg_ = nullptr;
        BaseInit::TearDown();
        GlobalMockObject::verify();
    }
    static void TestConstructParam(HcclCommParams &params, RankTable_t &rankTable)
    {
        string commId = "comm ";
        memcpy_s(params.id.internal, HCCL_ROOT_INFO_BYTES, commId.c_str(), commId.length() + 1);
        params.rank = 0;
        params.totalRanks = 2;
        params.isHeterogComm = false;
        params.logicDevId = 0;
        params.commWorkMode = WorkMode::HCCL_MODE_NORMAL;
        params.deviceType = DevType::DEV_TYPE_910_93;

        rankTable.collectiveId = "192.168.0.101-8000-8001";
        vector<RankInfo_t> rankVec(2);
        rankVec[0].rankId = 0;
        rankVec[0].deviceInfo.devicePhyId = 0;
        HcclIpAddress ipAddr1(1694542016);
        rankVec[0].deviceInfo.deviceIp.push_back(ipAddr1); // 101.0.168.192
        rankVec[0].serverIdx = 0;
        rankVec[0].serverId = "192.168.0.101";
        rankVec[1].rankId = 1;
        rankVec[1].deviceInfo.devicePhyId = 1;
        HcclIpAddress ipAddr2(1711319232);
        rankVec[1].deviceInfo.deviceIp.push_back(ipAddr2); // 101.0.168.192
        rankVec[1].serverIdx = 0;
        rankVec[1].serverId = "192.168.0.101";
        rankTable.rankList.assign(rankVec.begin(), rankVec.end());
        rankTable.deviceNum = 2;
        rankTable.serverNum = 1;
    }
};

// 正常路径测试 1: 正常调用，使用默认组
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcclGetStreamNumforAivMode_When_DefaultGroup_Expect_Success)
{
    u64 dataSize = 1024;
    u64 count = 10;
    HcclDataType dataType = HCCL_DATA_TYPE_FP32;
    HcclReduceOp reduceOp = HCCL_REDUCE_SUM;
    u32 aivCoreLimit = 4;
    HcclCMDType optype = HCCL_CMD_ALLREDUCE;

    MOCKER_CPP(&hcclComm::HcclSelectAlg).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));

    MOCKER_CPP(&hcclComm::GetWorkspaceSubStreamNum).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));

    HcclResult ret
        = HcomGetWorkspaceSubStreamNum(nullptr, streamNum, dataSize, dataType, aivCoreLimit, reduceOp, count, optype);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 正常路径测试 2: 正常调用，使用自定义组
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcclGetStreamNumforAivMode_When_CustomGroup_Expect_Success)
{
    u64 dataSize = 2048;
    u64 count = 20;
    HcclDataType dataType = HCCL_DATA_TYPE_INT32;
    HcclReduceOp reduceOp = HCCL_REDUCE_MAX;
    u32 aivCoreLimit = 2;
    HcclCMDType optype = HCCL_CMD_REDUCE_SCATTER;

    MOCKER_CPP(&hcclComm::HcclSelectAlg).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&hcclComm::GetWorkspaceSubStreamNum).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));

    HcclResult ret = HcomGetWorkspaceSubStreamNum(
        "custom_group", streamNum, dataSize, dataType, aivCoreLimit, reduceOp, count, optype);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 正常路径测试 3: 正常调用，边界数据
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcclGetStreamNumforAivMode_When_BoundaryData_Expect_Success)
{
    u64 dataSize = 0;
    u64 count = 1;
    HcclDataType dataType = HCCL_DATA_TYPE_FP16;
    HcclReduceOp reduceOp = HCCL_REDUCE_MIN;
    u32 aivCoreLimit = 1;
    HcclCMDType optype = HCCL_CMD_ALLGATHER;

    MOCKER_CPP(&hcclComm::HcclSelectAlg).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&hcclComm::GetWorkspaceSubStreamNum).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));

    HcclResult ret = HcomGetWorkspaceSubStreamNum(
        "boundary_group", streamNum, dataSize, dataType, aivCoreLimit, reduceOp, count, optype);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 边界条件测试 1: group 为 nullptr
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcclGetStreamNumforAivMode_When_NullGroup_Expect_Success)
{
    u64 dataSize = 1024;
    u64 count = 10;
    HcclDataType dataType = HCCL_DATA_TYPE_FP32;
    HcclReduceOp reduceOp = HCCL_REDUCE_SUM;
    u32 aivCoreLimit = 4;
    HcclCMDType optype = HCCL_CMD_ALLREDUCE;

    MOCKER_CPP(&hcclComm::HcclSelectAlg).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&hcclComm::GetWorkspaceSubStreamNum).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));

    HcclResult ret
        = HcomGetWorkspaceSubStreamNum(nullptr, streamNum, dataSize, dataType, aivCoreLimit, reduceOp, count, optype);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 可靠性用例: 极端条件下调用函数
TEST_F(
    HcclGetStreamNumforAivModeTest, UT_GetWorkspaceSubStreamNum_When_ReliabilityExtremeConditions_Expect_HCCL_SUCCESS)
{
    u64 count = 1e3;
    u64 dataSize = 1e6;
    HcclDataType dataType = HCCL_DATA_TYPE_FP32;
    HcclReduceOp reduceOp = HCCL_REDUCE_SUM;
    HcclCMDType opType = HCCL_CMD_ALLREDUCE;
    std::string algName = "";
    bool ifAiv = true;

    MOCKER(GetAlgType).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclGetCommHandle).stubs().with(mockcpp::any()).will(returnValue(HCCL_E_INTERNAL));

    HcclResult ret = communicator_.GetWorkspaceSubStreamNum(
        count, dataType, reduceOp, algName, streamNum, dataSize, ifAiv, opType);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(streamNum, 0);
}

// 安全性用例: 输入参数无效
TEST_F(HcclGetStreamNumforAivModeTest, UT_GetWorkspaceSubStreamNum_When_SafetyInvalidInputs_Expect_HCCL_SUCCESS)
{
    u64 count = 0;
    u64 dataSize = 0;
    HcclDataType dataType = static_cast<HcclDataType>(-1);
    HcclReduceOp reduceOp = static_cast<HcclReduceOp>(-1);
    HcclCMDType opType = static_cast<HcclCMDType>(-1);
    std::string algName = "";
    bool ifAiv = false;

    HcclResult ret = communicator_.GetWorkspaceSubStreamNum(
        count, dataType, reduceOp, algName, streamNum, dataSize, ifAiv, opType);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 兼容性用例: 使用原始参数调用函数，确保向后兼容但是不向前兼容
TEST_F(HcclGetStreamNumforAivModeTest,
    UT_GetWorkspaceSubStreamNum_When_CompatibilityOriginalParameters_Expect_HCCL_SUCCESS)
{
    u64 dataSize = 1024;
    HcclCMDType opType = HCCL_CMD_ALLREDUCE;
    HcclResult ret = communicator_.GetWorkspaceSubStreamNum(
        0, HCCL_DATA_TYPE_FP32, HCCL_REDUCE_SUM, "", streamNum, dataSize, false, opType);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}
// ============================================================================================
// HcomGetWorkspaceSubStreamNum 的 AICPU / AIV 模式 streamNum 申请验证
// 对应业务代码：src/legacy/ascend910/framework/hcom/hcom.cc
// 通过 mock HcclSelectAlg 控制 ifAiv 出参，区分 AICPU(false) 与 AIV(true) 两条路径
// ============================================================================================

// AICPU 模式：mock HcclSelectAlg 设置 ifAiv=false，验证 streamNum 申请成功且 ifAiv 正确传递
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcomGetWorkspaceSubStreamNum_When_AicpuMode_Expect_Success)
{
    // 设置全局 pComm，使 world-group 路径直达 HcclSelectAlg，跳过 HcclGetCommHandle 回退分支，
    // 否则 pComm 为空时 hcclComm 取空、CHK_PRT_RET(hcclComm==nullptr) 会提前返回 HCCL_E_PTR
    HcomGetCtxHomInfo().pComm.reset(new (std::nothrow) hccl::hcclComm());

    // mock HcclSelectAlg：AICPU 模式设置 ifAiv=false。MOCKER_CPP 经 API hook 拦截成员函数，
    // invoke 的 stub 第0参为 this(hcclComm*)，其后依次为方法的显式参数
    MOCKER_CPP(&hcclComm::HcclSelectAlg)
        .stubs()
        .will(invoke(+[](hcclComm *, HcclCMDType, u64, void *, HcclDataType, HcclReduceOp, int32_t, bool &ifAiv,
                          std::string &algName) -> HcclResult {
            ifAiv = false;
            algName = "aicpu_alg";
            return HCCL_SUCCESS;
        }));

    // 不 mock GetWorkspaceSubStreamNum，走真实实现。需给 hcclComm 注入一个可用的
    // communicator_（默认构造为 nullptr）。利用 UT 编译期 -fno-access-control 直接访问
    // private 成员，构造一个"已初始化"的 communicator：设置 deviceType_ 等关键成员变量，
    // 模拟完整 init() 后的通信域状态，但不跑真实设备/rankTable 初始化流程。
    // 真实 GetWorkspaceSubStreamNum 首行虚调 GetAlgType，mock 掉该虚函数返回 SUCCESS，
    hcclComm *rawComm = HcomGetCtxHomInfo().pComm.get();
    HcclCommunicator *comm = new (std::nothrow) HcclCommunicator(CommConfig("hccl_world_group"));
    comm->deviceType_ = DevType::DEV_TYPE_910_93;
    comm->userRankSize_ = 8;
    comm->serverNum_ = 1;
    comm->moduleNum_ = 1;
    comm->deviceNumPerAggregation_ = 8;
    comm->deviceNumPerServer_ = 8;
    rawComm->communicator_.reset(comm);
    MOCKER_CPP_VIRTUAL(*(rawComm->communicator_), &HcclCommunicator::GetAlgType)
        .stubs()
        .with(mockcpp::any(), mockcpp::any())
        .will(returnValue(HCCL_SUCCESS));

    HcclResult ret
        = HcomGetWorkspaceSubStreamNum(nullptr, streamNum, dataSize, dataType, aivCoreLimit, reduceOp, count, optype);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    // 910_93 单机小数据分支: streamNum = deviceNumPerAggregation_ - HCCL_SUB_STREAM_NP_MESH = 8 - 2 = 6
    EXPECT_EQ(streamNum, 6ULL) << "AICPU 910_93 单机小数据分支 streamNum=devNumPerAgg(8)-2=6";

    // 清理全局 pComm，避免影响后续用例
    HcomGetCtxHomInfo().pComm.reset();
}

// AIV 模式：mock HcclSelectAlg 设置 ifAiv=true，验证 streamNum 申请成功且 ifAiv 正确传递
// AIV(Hcom图模式)展开走单流、不需额外从流，streamNum 事实上为 0
TEST_F(HcclGetStreamNumforAivModeTest, UT_HcomGetWorkspaceSubStreamNum_When_AivMode_Expect_Success)
{
    /// 设置全局 pComm，使 world-group 路径直达 HcclSelectAlg，跳过 HcclGetCommHandle 回退分支，
    // 否则 pComm 为空时 hcclComm 取空、CHK_PRT_RET(hcclComm==nullptr) 会提前返回 HCCL_E_PTR
    HcomGetCtxHomInfo().pComm.reset(new (std::nothrow) hccl::hcclComm());

    // mock HcclSelectAlg：Aiv 模式设置 ifAiv=true。MOCKER_CPP 经 API hook 拦截成员函数，
    // invoke 的 stub 第0参为 this(hcclComm*)，其后依次为方法的显式参数
    MOCKER_CPP(&hcclComm::HcclSelectAlg)
        .stubs()
        .will(invoke(+[](hcclComm *, HcclCMDType, u64, void *, HcclDataType, HcclReduceOp, int32_t, bool &ifAiv,
                          std::string &algName) -> HcclResult {
            ifAiv = true;
            algName = "AllReduceMeshAivFor91093Executor";
            return HCCL_SUCCESS;
        }));

    // 通过 Init(params, rankTable) 走真实初始化链路，使 implAlg_ 经 InitPara() → InitAlgResource()
    // 被创建并 Init，从而拥有可用的 algConfigurator_ 和 topoMatcher_。仅 mock 设备相关前置：
    // InitPreResource（SetUp 已 mock）、InitRaResource（此处 mock）。
    HcclCommParams params;
    RankTable_t rankTable;
    TestConstructParam(params, rankTable);
    params.deviceType = DevType::DEV_TYPE_910_93;

    MOCKER_CPP(&HcclCommunicator::InitRaResource).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));

    std::unique_ptr<HcclCommunicator> commPtr(new (std::nothrow) HcclCommunicator());
    HcclResult ret = commPtr->Init(params, rankTable);
    ASSERT_EQ(ret, HCCL_SUCCESS);

    // AIV 分支图模式 (ifHcomWithAiv = ifAiv && workflowMode == OPS_KERNEL_INFO_LIB)
    HcclWorkflowMode oldFlowMode = GetWorkflowMode();
    SetWorkflowMode(HcclWorkflowMode::HCCL_WORKFLOW_MODE_OPS_KERNEL_INFO_LIB);

    hcclComm *rawComm = HcomGetCtxHomInfo().pComm.get();
    rawComm->communicator_.reset(commPtr.release());
    MOCKER_CPP_VIRTUAL(*(rawComm->communicator_), &HcclCommunicator::GetAlgType)
        .stubs()
        .with(mockcpp::any(), mockcpp::any())
        .will(returnValue(HCCL_SUCCESS));

    ret = HcomGetWorkspaceSubStreamNum(nullptr, streamNum, dataSize, dataType, aivCoreLimit, reduceOp, count, optype);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(streamNum, 0ULL) << "Hcom图模式+AIV 展开走单流，streamNum 应为 0";

    // 恢复 workflow mode，避免影响后续用例
    SetWorkflowMode(oldFlowMode);

    // 清理全局 pComm，避免影响后续用例
    HcomGetCtxHomInfo().pComm.reset();
}
