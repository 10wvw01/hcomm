/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <gtest/gtest.h>
#include <mockcpp/mockcpp.hpp>

#ifndef private
#define private public
#define protected public
#endif
#include "hccl_aiv.h"
#include "coll_all_to_all_executor.h"
#include "hccl_comm_pub.h"
#include "plugin_runner.h"
#include "hccl_alg.h"
#undef private
#undef protected

#include "hccl/base.h"
#include <hccl/hccl_types.h>

using namespace std;
using namespace hccl;

namespace {
// count value larger than UINT32_MAX: proves the u64 widening is effective (a u32 param would truncate to 0).
constexpr u64 U64_COUNT_EXCEED_U32 = 0x100000000ULL;
} // namespace

// ============================================================================================
// HcclAlg::GetAllReduceScratchSize (src/legacy/ascend910/algorithm/impl/hccl_alg.cc)
//   HcclResult HcclAlg::GetAllReduceScratchSize(const u64 count, const HcclDataType dataType, u64 &scratchSize);
//   Builds an AllReduceOperator and returns operation.GetAllReduceScratchSize(count, dataType, scratchSize), which
//   always returns HCCL_SUCCESS and computes scratchSize from count. The u32->u64 change is validated by feeding a
//   count > UINT32_MAX and asserting the computed scratch grows relative to count == 0 (a u32 truncation to 0 would
//   make both produce the same value).
//   Note: this delegate has no error/branch path of its own, so the error and branch categories are exercised at the
//   delegate boundary (count boundary + data-type validation) rather than via synthetic failures.
// ============================================================================================
class HcclAlgGetAllReduceScratchSizeTest : public testing::Test {
protected:
    void SetUp() override
    {
        cclBufferManager_ = new (std::nothrow) CCLBufferManager();
        ASSERT_NE(cclBufferManager_, nullptr) << "CCLBufferManager allocation failed";
        alg_ = new (std::nothrow) HcclAlg(*cclBufferManager_, nullptr, nullptr);
        ASSERT_NE(alg_, nullptr) << "HcclAlg allocation failed";

        HcclAlgoAttr algoAttr;
        HcclTopoAttr topoAttr;
        // Init builds algConfigurator_ / topoMatcher_ required by GetAllReduceScratchSize. Built with OPEN_HCCL_TEST
        // (device target) so device-only allocation is skipped.
        HcclResult initRet = alg_->Init(algoAttr, topoAttr, true);
        ASSERT_EQ(initRet, HCCL_SUCCESS) << "HcclAlg::Init must succeed for scratch-size tests";
    }

    void TearDown() override
    {
        delete alg_;
        alg_ = nullptr;
        delete cclBufferManager_;
        cclBufferManager_ = nullptr;
        GlobalMockObject::verify();
    }

    CCLBufferManager *cclBufferManager_ = nullptr;
    HcclAlg *alg_ = nullptr;
};

// Normal path: a normal count computes a non-zero scratch size and returns success.
TEST_F(HcclAlgGetAllReduceScratchSizeTest, Ut_GetAllReduceScratchSize_When_NormalCount_Expect_SuccessNonZero)
{
    u64 scratchSize = 0;
    HcclResult ret = alg_->GetAllReduceScratchSize(100, HCCL_DATA_TYPE_FP32, scratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "normal count must return success";
    EXPECT_GT(scratchSize, 0ULL) << "normal count must produce a non-zero scratch size";
}

// Boundary: count == 0 must still succeed.
TEST_F(HcclAlgGetAllReduceScratchSizeTest, Ut_GetAllReduceScratchSize_When_CountZero_Expect_Success)
{
    u64 scratchSize = 0;
    HcclResult ret = alg_->GetAllReduceScratchSize(0, HCCL_DATA_TYPE_FP32, scratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "zero count must return success";
}

// Boundary (the u32->u64 fix): count > UINT32_MAX must flow through as a full u64. Compare the scratch size for the
// large u64 count against the scratch size for count == 0; a u32 truncation to 0 would make them equal.
TEST_F(HcclAlgGetAllReduceScratchSizeTest, Ut_GetAllReduceScratchSize_When_CountExceedsU32Max_Expect_FullU64Propagated)
{
    u64 scratchZero = 0;
    ASSERT_EQ(alg_->GetAllReduceScratchSize(0, HCCL_DATA_TYPE_FP32, scratchZero), HCCL_SUCCESS);

    u64 scratchLarge = 0;
    HcclResult ret = alg_->GetAllReduceScratchSize(U64_COUNT_EXCEED_U32, HCCL_DATA_TYPE_FP32, scratchLarge);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "u64 count larger than UINT32_MAX must not break scratch-size computation";
    EXPECT_GT(scratchLarge, scratchZero) << "large u64 count must yield a larger scratch than count==0 (no truncation)";
}

// Parameter validation: a different data type must also succeed.
TEST_F(HcclAlgGetAllReduceScratchSizeTest, Ut_GetAllReduceScratchSize_When_DifferentDataType_Expect_Success)
{
    u64 scratchSize = 0;
    HcclResult ret = alg_->GetAllReduceScratchSize(50, HCCL_DATA_TYPE_INT8, scratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "different data type must return success";
}

// Boundary: count == UINT32_MAX (max u32) must succeed, guarding the u32/u64 boundary edge.
TEST_F(HcclAlgGetAllReduceScratchSizeTest, Ut_GetAllReduceScratchSize_When_CountIsUint32Max_Expect_Success)
{
    u64 scratchSize = 0;
    HcclResult ret = alg_->GetAllReduceScratchSize(0xFFFFFFFFULL, HCCL_DATA_TYPE_FP32, scratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "UINT32_MAX count must return success";
}
