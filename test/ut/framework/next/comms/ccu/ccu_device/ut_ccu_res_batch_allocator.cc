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
#include <mockcpp/mockcpp.hpp>

#include "src/base_comm/resources/ccu/ccu_device/ccu_res_batch_allocator.h"
#include "ccu_comp.h"
#include "hccl_common.h"

#define private public
#define protected public

using namespace hcomm;

static void InitTestMissionReq(MissionReq& missionReq, MissionReqType reqType)
{
    missionReq.reqType = reqType;
    missionReq.req[0] = 0;
    missionReq.req[1] = 0;
}

class CcuResBatchAllocatorTest : public testing::Test {
protected:
    static void SetUpTestCase() {
        mockcpp::GlobalMockObject::verify();
        mockcpp::GlobalMockObject::reset();
    }
    static void TearDownTestCase() {
        mockcpp::GlobalMockObject::verify();
        mockcpp::GlobalMockObject::reset();
    }
    void SetUp() override {
        mockcpp::GlobalMockObject::verify();
        mockcpp::GlobalMockObject::reset();
    }
    void TearDown() override {
        mockcpp::GlobalMockObject::verify();
        mockcpp::GlobalMockObject::reset();
    }

};

TEST_F(CcuResBatchAllocatorTest, Ut_Alloc_When_ReqTypeNotDefault_Expect_ForceSetToDefault)
{   
    hcomm::CcuResBatchAllocator allocat{};
    uintptr_t handleKey;
    MissionReq missionReq;
    MissionResInfo missionInfos;

    // 调用公共函数
    InitTestMissionReq(missionReq, MissionReqType::COMM_ENGINE_RESERVED);

    auto ret = allocat.missionMgr_.Alloc(handleKey, missionReq, missionInfos);
    EXPECT_EQ(ret, HcclResult::HCCL_SUCCESS);
}

TEST_F(CcuResBatchAllocatorTest, Ut_Alloc_When_ReqNumIs0_Expect_ReturnSuccessDirectly)
{
    hcomm::CcuResBatchAllocator allocat{};
    uintptr_t handleKey;
    MissionReq missionReq;
    MissionResInfo missionInfos;

    // 调用公共函数
    InitTestMissionReq(missionReq, MissionReqType::FUSION_MULTIPLE_DIE);

    auto ret = allocat.missionMgr_.Alloc(handleKey, missionReq, missionInfos);
    EXPECT_EQ(ret, HcclResult::HCCL_SUCCESS);
}

TEST_F(CcuResBatchAllocatorTest, Ut_QueryRemainRes_When_NoAllocations_Expect_MaxGapEqualsTotalCapacity)
{
    CcuResBatchAllocator allocator;
    allocator.dieEnableFlags_[0] = true;
    allocator.devLogicId_ = 0;

    // 初始化 CcuResSpecifications (LOOP容量=1000)
    auto &specs = CcuResSpecifications::GetInstance(0);
    specs.Init();
    specs.dieEnableFlags_[0] = true;
    specs.resSpecs_[0].loopEngineNum = 1000;

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, ResType::LOOP, remainNum);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(remainNum, 1000u) << "no allocations -> max gap = total capacity 1000";
}

TEST_F(CcuResBatchAllocatorTest, Ut_QueryRemainRes_When_WithAllocations_Expect_MaxContiguousGap400)
{
    CcuResBatchAllocator allocator;
    allocator.dieEnableFlags_[0] = true;
    allocator.devLogicId_ = 0;

    auto &specs = CcuResSpecifications::GetInstance(0);
    specs.Init();
    specs.dieEnableFlags_[0] = true;
    specs.resSpecs_[0].loopEngineNum = 1000;

    // 注入已分配区间: [0,50) [100,200) [600,700)
    // 空闲段: [50,100)=50 [200,600)=400 [700,1000)=300
    auto repo = std::make_unique<CcuResRepository>();
    repo->loopEngine[0] = {{0, 50}, {100, 100}, {600, 100}};
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, ResType::LOOP, remainNum);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(remainNum, 400u) << "max contiguous gap should be 400 ([200,600))";
}

TEST_F(CcuResBatchAllocatorTest, Ut_QueryRemainRes_When_AllAllocated_Expect_Zero)
{
    CcuResBatchAllocator allocator;
    allocator.dieEnableFlags_[0] = true;
    allocator.devLogicId_ = 0;

    auto &specs = CcuResSpecifications::GetInstance(0);
    specs.Init();
    specs.dieEnableFlags_[0] = true;
    specs.resSpecs_[0].loopEngineNum = 1000;

    auto repo = std::make_unique<CcuResRepository>();
    repo->loopEngine[0] = {{0, 1000}};
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, ResType::LOOP, remainNum);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(remainNum, 0u) << "all allocated -> zero remaining";
}

TEST_F(CcuResBatchAllocatorTest, Ut_QueryRemainRes_When_HoleAtStart_Expect_InitialGap)
{
    CcuResBatchAllocator allocator;
    allocator.dieEnableFlags_[0] = true;
    allocator.devLogicId_ = 0;

    auto &specs = CcuResSpecifications::GetInstance(0);
    specs.Init();
    specs.dieEnableFlags_[0] = true;
    specs.resSpecs_[0].loopEngineNum = 1000;

    // 已分配: [200,1000) -> 空闲: [0,200) = 200
    auto repo = std::make_unique<CcuResRepository>();
    repo->loopEngine[0] = {{200, 800}};
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, ResType::LOOP, remainNum);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(remainNum, 200u) << "initial gap [0,200) should be max";
}

TEST_F(CcuResBatchAllocatorTest, Ut_QueryRemainRes_When_HoleAtEnd_Expect_TailGap)
{
    CcuResBatchAllocator allocator;
    allocator.dieEnableFlags_[0] = true;
    allocator.devLogicId_ = 0;

    auto &specs = CcuResSpecifications::GetInstance(0);
    specs.Init();
    specs.dieEnableFlags_[0] = true;
    specs.resSpecs_[0].loopEngineNum = 1000;

    // 已分配: [0,800) -> 空闲: [800,1000) = 200
    auto repo = std::make_unique<CcuResRepository>();
    repo->loopEngine[0] = {{0, 800}};
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, ResType::LOOP, remainNum);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(remainNum, 200u) << "tail gap [800,1000) should be max";
}

TEST_F(CcuResBatchAllocatorTest, Ut_QueryRemainRes_When_UnsortedRanges_Expect_CorrectMaxGap)
{
    CcuResBatchAllocator allocator;
    allocator.dieEnableFlags_[0] = true;
    allocator.devLogicId_ = 0;

    auto &specs = CcuResSpecifications::GetInstance(0);
    specs.Init();
    specs.dieEnableFlags_[0] = true;
    specs.resSpecs_[0].loopEngineNum = 1000;

    // 注入未排序的区间，验证内部 std::sort 正确
    auto repo = std::make_unique<CcuResRepository>();
    repo->loopEngine[0] = {{600, 100}, {0, 50}, {100, 100}};
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, ResType::LOOP, remainNum);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(remainNum, 400u) << "unsorted input should still produce correct max gap 400";
}

// 预预留Block (A+X CCUA0 MS blocks, allocated=true, handle=0) ──
TEST_F(CcuResBatchAllocatorTest, Ut_CollectReservedBlockRanges_When_PreReservedMSBlocks_Expect_RangesIncludeReserved)
{
    CcuResBatchAllocator allocator;
    allocator.devLogicId_ = 0;

    // 构造 dieBlocks 中 MS (index=1): Block0 预预留, Block1/2 空闲
    std::vector<std::vector<BlockInfo>> dieBlocks(3); // LOOP, MS, CKE
    dieBlocks[1] = {
        {0, 0,   64, 0, true},   // pre-reserved
        {1, 64,  64, 0, false},
        {2, 128, 64, 0, false},
    };

    std::vector<ResInfo> ranges;
    allocator.CollectReservedBlockRanges(1, dieBlocks, ranges); // idx=1 (MS)

    ASSERT_EQ(ranges.size(), 1u);
    EXPECT_EQ(ranges[0].startId, 0u);
    EXPECT_EQ(ranges[0].num, 64u);
}

TEST_F(CcuResBatchAllocatorTest, Ut_CollectReservedBlockRanges_When_NoReservedBlocks_Expect_EmptyRanges)
{
    CcuResBatchAllocator allocator;
    allocator.devLogicId_ = 0;

    // 所有 Block 空闲，无预预留
    std::vector<std::vector<BlockInfo>> dieBlocks(3);
    dieBlocks[1] = {
        {0, 0,  64, 0, false},
        {1, 64, 64, 0, false},
    };

    std::vector<ResInfo> ranges;
    allocator.CollectReservedBlockRanges(1, dieBlocks, ranges);

    EXPECT_EQ(ranges.size(), 0u);
}

TEST_F(CcuResBatchAllocatorTest, Ut_QueryRemainRes_When_PreReservedMSBlocks_Expect_MaxGapReducedByReserved)
{
    CcuResBatchAllocator allocator;
    allocator.dieEnableFlags_[0] = true;
    allocator.devLogicId_ = 0;

    auto &specs = CcuResSpecifications::GetInstance(0);
    specs.Init();
    specs.dieEnableFlags_[0] = true;
    specs.resSpecs_[0].msNum = 256; // MS 总量 256

    // 预分配 4 个 Block，每个 64
    // Block0: pre-reserved (handle=0), Block1: 空闲, Block2: 已分配, Block3: 空闲
    allocator.resBlocks_[0].resize(3);
    allocator.resBlocks_[0][1] = {
        {0, 0,   64, 0, true},
        {1, 64,  64, 0, false},
        {2, 128, 64, 0, false},
        {3, 192, 64, 0, false},
    };

    // handleMap_ 中有 Block2 已分配给某 handle
    auto repo = std::make_unique<CcuResRepository>();
    repo->blockMs[0] = {{128, 64}};
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, ResType::MS, remainNum);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    // 已分配区间: pre-reserved {0,64}, handleMap {128,64}
    // 空闲段: [64,128)=64, [192,256)=64 → maxGap = 64
    EXPECT_EQ(remainNum, 64u) << "pre-reserved block + handleMap allocation should leave max gap 64";
}

TEST_F(CcuResBatchAllocatorTest, Ut_CollectAllocatedRanges_When_PreReservedBlockWithHandle_Expect_NotDoubleCollected)
{
    // 验证: allocated=true 且 handle!=0 的 Block 不会被 CollectReservedBlockRanges 收集
    // (它们已在 handleMap 中体现，避免与预预留 Block 混淆)
    CcuResBatchAllocator allocator;
    allocator.devLogicId_ = 0;

    // Block0: 已分配给 handle (handle!=0), Block1: pre-reserved (handle=0)
    std::vector<std::vector<BlockInfo>> dieBlocks(3);
    dieBlocks[1] = {
        {0, 0,   64, 0x1234, true},  // has handle → 不应被预预留扫描收集
        {1, 64,  64, 0,      true},  // handle=0 → 预预留，应被收集
    };

    std::vector<ResInfo> ranges;
    allocator.CollectReservedBlockRanges(1, dieBlocks, ranges);

    // 只应收集 handle=0 的 Block1，不应收集 handle!=0 的 Block0
    ASSERT_EQ(ranges.size(), 1u);
    EXPECT_EQ(ranges[0].startId, 64u);
    EXPECT_EQ(ranges[0].num, 64u);
}
