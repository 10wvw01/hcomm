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
#include "hccl/hccl_res.h"
#include "independent_op_context_manager.h"
#include "log.h"
#include "hccl_comm_pub.h"
#include "coll_comm.h"
#include "my_rank.h"
#include "independent_op.h"
#include "llt_hccl_stub_rank_graph.h"
#include <string>
#include <utility>
#include <vector>
#include "mockcpp/mockcpp.hpp"

#define private public

using namespace hccl;

class HcclEngineCtxCopyV2Test : public BaseInit {
public:
    void SetUp() override
    {
        BaseInit::SetUp();
        const char *fakeA5SocName = "Ascend950PR_958b";
        MOCKER(aclrtGetSocName).stubs().will(returnValue(fakeA5SocName));
    }
    void TearDown() override
    {
        BaseInit::TearDown();
        GlobalMockObject::verify();
    }
protected: 
    void SetUpCommAndGraph(std::shared_ptr < hccl::hcclComm > &hcclCommPtr, 
        std::shared_ptr < Hccl::RankGraph > &rankGraphV2, void* &comm, HcclResult &ret) 
    {
        MOCKER(hrtGetDeviceType).stubs().with(outBound(DevType::DEV_TYPE_950)).will(returnValue(HCCL_SUCCESS));

        bool isDeviceSide {
            false
        };
        MOCKER(GetRunSideIsDevice).stubs().with(outBound(isDeviceSide)).will(returnValue(HCCL_SUCCESS));
        MOCKER(IsSupportHCCLV2).stubs().will(returnValue(true));
        setenv("HCCL_INDEPENDENT_OP", "1", 1);
        RankGraphStub rankGraphStub;
        rankGraphV2 = rankGraphStub.Create2PGraph();
        void* commV2 = (void*)0x2000;
        uint32_t rank = 1;
        HcclMem cclBuffer;
        cclBuffer.size = 1;
        cclBuffer.type = HcclMemType::HCCL_MEM_TYPE_HOST;
        cclBuffer.addr = (void*)0x1000;
        char commName[ROOTINFO_INDENTIFIER_MAX_LENGTH] = {};
        hcclCommPtr = std::make_shared<hccl::hcclComm>(1, 1, commName);
        HcclCommConfig config;
        UtInitHcclCommConfig(config);
        config.hcclOpExpansionMode = 1; // 非CCU模式，避免拉起CCU平台层
        config.hcclRdmaTrafficClass = 0xFFFFFFFF; // 不配置RDMA Traffic Class
        config.hcclRdmaServiceLevel = 0xFFFFFFFF; // 不配置RDMA Service Level
        unsetenv("HCCL_DFS_CONFIG");
        ret = hcclCommPtr->InitCollComm(commV2, rankGraphV2.get(), rank, cclBuffer, commName, &config);
        CollComm* collComm = hcclCommPtr->GetCollComm();
        comm = static_cast<HcclComm>(hcclCommPtr.get());
    }
};

TEST_F(HcclEngineCtxCopyV2Test, Ut_HcclEngineCtxCopyV2_When_Overflow_Expect_Return_EPARA)
{
    unsetenv("HCCL_DFS_CONFIG");
    std::shared_ptr<hccl::hcclComm>hcclCommPtr;
    std::shared_ptr<Hccl::RankGraph>rankGraphV2;
    void* comm;
    HcclResult ret;
    SetUpCommAndGraph(hcclCommPtr, rankGraphV2, comm, ret);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    const char *ctxTag = "host_tag";
    void * ctx;
    uint64_t size = 256;
    
    HcclResult createResult = HcclEngineCtxCreate(comm, ctxTag, COMM_ENGINE_CPU, size, &ctx);
    EXPECT_EQ(createResult, HCCL_SUCCESS);

    size_t srcSize = 200;
    auto srcBuffer = std::make_unique<uint8_t[]>(srcSize);

    HcclResult copyResult = HcclEngineCtxCopy(comm, COMM_ENGINE_CPU, ctxTag, srcBuffer.get(), srcSize, 100);
    EXPECT_EQ(copyResult, HCCL_E_PARA);

    HcclResult destroyResult = HcclEngineCtxDestroy(comm, ctxTag, COMM_ENGINE_CPU);
    EXPECT_EQ(destroyResult, HCCL_SUCCESS);
}

// 通过 HcclConfigGetInfo 端到端验证 OpExpansionModeValueToModeEnum 的映射：
// 直接改 myRank->opExpansionMode_（#define private public 已开），断言返回值与对外枚举一致
TEST_F(HcclEngineCtxCopyV2Test, Ut_HcclConfigGetInfo_When_OpExpansionModeValid_Expect_ReturnMatchedEnum)
{
    unsetenv("HCCL_DFS_CONFIG");
    std::shared_ptr<hccl::hcclComm> hcclCommPtr;
    std::shared_ptr<Hccl::RankGraph> rankGraphV2;
    void *comm;
    HcclResult ret;
    SetUpCommAndGraph(hcclCommPtr, rankGraphV2, comm, ret);
    ASSERT_EQ(ret, HCCL_SUCCESS);

    auto *collComm = hcclCommPtr->GetCollComm();
    ASSERT_NE(collComm, nullptr);
    auto *myRank = collComm->GetMyRank();
    ASSERT_NE(myRank, nullptr);

    // 合法取值 0..6 原样返回对应对外枚举
    const std::vector<std::pair<uint32_t, HcclOpExpansionMode>> validCases = {
        {0, HcclOpExpansionMode::HCCL_OP_EXPANSION_MODE_AI_CPU},
        {1, HcclOpExpansionMode::HCCL_OP_EXPANSION_MODE_AIV},
        {2, HcclOpExpansionMode::HCCL_OP_EXPANSION_MODE_HOST},
        {3, HcclOpExpansionMode::HCCL_OP_EXPANSION_MODE_HOST_TS},
        {4, HcclOpExpansionMode::HCCL_OP_EXPANSION_MODE_CCU_MS},
        {5, HcclOpExpansionMode::HCCL_OP_EXPANSION_MODE_CCU_SCHED},
        {6, HcclOpExpansionMode::HCCL_OP_EXPANSION_AIV_ONLY},
    };
    for (const auto &c : validCases) {
        myRank->opExpansionMode_ = c.first;
        HcclOpExpansionMode mode = HcclOpExpansionMode::HCCL_OP_EXPANSION_MODE_INVALID;
        HcclResult getInfoRet = HcclConfigGetInfo(comm, HcclConfigType::HCCL_CONFIG_TYPE_OP_EXPANSION_MODE,
            sizeof(HcclOpExpansionMode), &mode);
        EXPECT_EQ(getInfoRet, HCCL_SUCCESS) << "value=" << c.first;
        EXPECT_EQ(mode, c.second) << "value=" << c.first;
    }
}

TEST_F(HcclEngineCtxCopyV2Test, Ut_HcclConfigGetInfo_When_OpExpansionModeInvalid_Expect_ReturnIsHCCL_E_INTERNAL)
{
    unsetenv("HCCL_DFS_CONFIG");
    std::shared_ptr<hccl::hcclComm> hcclCommPtr;
    std::shared_ptr<Hccl::RankGraph> rankGraphV2;
    void *comm;
    HcclResult ret;
    SetUpCommAndGraph(hcclCommPtr, rankGraphV2, comm, ret);
    ASSERT_EQ(ret, HCCL_SUCCESS);

    auto *collComm = hcclCommPtr->GetCollComm();
    ASSERT_NE(collComm, nullptr);
    auto *myRank = collComm->GetMyRank();
    ASSERT_NE(myRank, nullptr);

    // 非法取值（含原 HcclAccelerator::AICPU=7）函数返回 INVALID，HcclConfigGetInfo 报 HCCL_E_INTERNAL
    // 注意：返回 E_INTERNAL 时不会写 info，故只断言返回码
    const std::vector<uint32_t> invalidCases = {7, 8, 100};
    for (uint32_t v : invalidCases) {
        myRank->opExpansionMode_ = v;
        HcclOpExpansionMode mode = HcclOpExpansionMode::HCCL_OP_EXPANSION_MODE_AI_CPU;
        HcclResult getInfoRet = HcclConfigGetInfo(comm, HcclConfigType::HCCL_CONFIG_TYPE_OP_EXPANSION_MODE,
            sizeof(HcclOpExpansionMode), &mode);
        EXPECT_EQ(getInfoRet, HCCL_E_INTERNAL) << "value=" << v;
    }
}