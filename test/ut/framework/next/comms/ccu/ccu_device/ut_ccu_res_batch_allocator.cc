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

    // 初始化 CcuResSpecifications (XN容量=1000)
    auto &specs = CcuResSpecifications::GetInstance(0);
    specs.Init();
    specs.dieEnableFlags_[0] = true;
    specs.resSpecs_[0].xnNum = 1000;

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, Hccl::ResType::XN, remainNum);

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
    specs.resSpecs_[0].xnNum = 1000;

    // 注入已分配区间: [0,50) [100,200) [600,700)
    // 空闲段: [50,100)=50 [200,600)=400 [700,1000)=300
    auto repo = std::make_unique<CcuResRepository>();
    repo->continuousXn[0] = {{0, 50}, {100, 100}, {600, 100}};
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, Hccl::ResType::XN, remainNum);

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
    specs.resSpecs_[0].xnNum = 1000;

    auto repo = std::make_unique<CcuResRepository>();
    repo->continuousXn[0] = {{0, 1000}};
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, Hccl::ResType::XN, remainNum);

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
    specs.resSpecs_[0].xnNum = 1000;

    // 已分配: [200,1000) -> 空闲: [0,200) = 200
    auto repo = std::make_unique<CcuResRepository>();
    repo->continuousXn[0] = {{200, 800}};
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, Hccl::ResType::XN, remainNum);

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
    specs.resSpecs_[0].xnNum = 1000;

    // 已分配: [0,800) -> 空闲: [800,1000) = 200
    auto repo = std::make_unique<CcuResRepository>();
    repo->continuousXn[0] = {{0, 800}};
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, Hccl::ResType::XN, remainNum);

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
    specs.resSpecs_[0].xnNum = 1000;

    // 注入未排序的区间，验证内部 std::sort 正确
    auto repo = std::make_unique<CcuResRepository>();
    repo->continuousXn[0] = {{600, 100}, {0, 50}, {100, 100}};
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, Hccl::ResType::XN, remainNum);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(remainNum, 400u) << "unsorted input should still produce correct max gap 400";
}

TEST_F(CcuResBatchAllocatorTest, Ut_QueryRemainRes_When_BlockPoolFragmented_Expect_MaxContinuousBlocks)
{
    CcuResBatchAllocator allocator;
    allocator.dieEnableFlags_[0] = true;
    allocator.devLogicId_ = 0;

    auto &loopBlocks = allocator.resBlocks_[0].emplace_back();
    constexpr uint32_t blockSize = 16;
    constexpr uint32_t blockNum = 12;
    for (uint32_t i = 0; i < blockNum; i++) {
        loopBlocks.emplace_back(BlockInfo{i, i * blockSize, blockSize, 0, false});
    }
    loopBlocks[4].allocated = true;

    uint32_t remainNum = 0;
    HcclResult ret = allocator.QueryRemainRes(0, Hccl::ResType::LOOP, remainNum);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(remainNum, 7 * blockSize);
}
