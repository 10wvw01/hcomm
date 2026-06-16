/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "gtest/gtest.h"
#include <mockcpp/mockcpp.hpp>
#include <stdio.h>
#include <memory>
#include <string>

#define private public
#define protected public
#include "hcom.h"
#include "hcom_pub.h"
#include "hcom_common.h"
#include "hccl_comm_pub.h"
#undef private
#undef protected

#include "hccl/base.h"
#include <hccl/hccl_types.h>
#include "param_check_pub.h"
#include "op_base.h"
#include "externalinput.h"
#include "config.h"
#include "llt_hccl_stub_pub.h"

namespace {
// count value larger than UINT32_MAX: proves the u64 widening is effective (a u32 param would truncate to 0).
constexpr u64 U64_COUNT_EXCEED_U32 = 0x100000000ULL;
// sentinel kept in outScratchSize when the large-count branch does not write it; detects u32 truncation-to-0.
constexpr u64 SENTINEL_SCRATCH = 7777ULL;
// arbitrary value the mocked delegate writes back to verify out-param propagation.
constexpr u64 EXPECTED_DELEGATE_OUT = 12345ULL;
// FP32 occupies 4 bytes per SIZE_TABLE; small-data scratch = unitSize * count * (DEVICE_EIGHT - 1) = 4 * count * 7.
constexpr u64 FP32_UNIT_SIZE = 4ULL;
constexpr u64 DEVICE_EIGHT_MINUS_ONE = 7ULL;

HcomInfo &GetHcomInfo()
{
    return HcomGetCtxHomInfo();
}

void ClearHcomInfo()
{
    HcomInfo &info = GetHcomInfo();
    info.pComm.reset();
    info.hcomGroupMap.clear();
}

void SetPComm()
{
    GetHcomInfo().pComm.reset(new (std::nothrow) hccl::hcclComm());
}

void SetSubGroup(const std::string &group, bool withComm)
{
    HcclGroupParams params {};
    if (withComm) {
        params.pSubComm.reset(new (std::nothrow) hccl::hcclComm());
    }
    GetHcomInfo().hcomGroupMap[group] = params;
}

void MockCheckGroupNameOk()
{
    MOCKER(HcomCheckGroupName).stubs().will(returnValue(HCCL_SUCCESS));
}

void MockCheckGroupNameFail()
{
    MOCKER(HcomCheckGroupName).stubs().will(returnValue(HCCL_E_PARA));
}

void MockGetCommHandleFail()
{
    MOCKER(HcclGetCommHandle).stubs().will(returnValue(HCCL_E_PARA));
}

// Mock hcclComm::GetAllReduceScratchSize (const member) so the delegation paths return a controlled result and write
// outVal back through the out-parameter.
void MockHcclCommScratchSize(HcclResult ret, u64 outVal)
{
    MOCKER_CPP(&hccl::hcclComm::GetAllReduceScratchSize,
               HcclResult (hccl::hcclComm::*)(const u64, const HcclDataType, u64 &) const)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), outBound(outVal))
        .will(returnValue(ret));
}
} // namespace

// ============================================================================================
// HcclCommGraphGetAllReduceScratchSize (src/legacy/ascend910/framework/hcom/hcom.cc)
//   HcclResult HcclCommGraphGetAllReduceScratchSize(s64 opBaseHcom, const u64 count,
//                                                    const HcclDataType dataType, u64 &outScratchSize);
//   - opBaseHcom == 0 -> CHK_PTR_NULL -> HCCL_E_PTR
//   - otherwise delegates to hcclComm->GetAllReduceScratchSize(count, dataType, outScratchSize)
// ============================================================================================
class HcclCommGraphGetAllReduceScratchSizeTest : public testing::Test {
protected:
    void SetUp() override
    {
        ClearHcomInfo();
    }

    void TearDown() override
    {
        ClearHcomInfo();
        GlobalMockObject::verify();
    }

    // Build a non-null opBaseHcom backed by a real default hcclComm. The delegated method is mocked, so the object
    // is never actually exercised past the null check.
    static s64 MakeOpHandle()
    {
        static hccl::hcclComm comm;
        return reinterpret_cast<s64>(&comm);
    }
};

// Param validation: null opBaseHcom must be rejected before any delegation.
TEST_F(HcclCommGraphGetAllReduceScratchSizeTest,
       Ut_HcclCommGraphGetAllReduceScratchSize_When_OpBaseHcomZero_Expect_ReturnPtrError)
{
    const u64 count = 100;
    u64 outScratchSize = 0;
    HcclResult ret = HcclCommGraphGetAllReduceScratchSize(0, count, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_E_PTR) << "null opBaseHcom must return HCCL_E_PTR via CHK_PTR_NULL";
}

// Normal path: valid handle, normal count -> delegate succeeds and out-param is propagated.
TEST_F(HcclCommGraphGetAllReduceScratchSizeTest,
       Ut_HcclCommGraphGetAllReduceScratchSize_When_ValidHandleNormalCount_Expect_DelegateSuccess)
{
    MockHcclCommScratchSize(HCCL_SUCCESS, EXPECTED_DELEGATE_OUT);
    u64 outScratchSize = 0;
    HcclResult ret = HcclCommGraphGetAllReduceScratchSize(MakeOpHandle(), 100, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "valid handle must propagate delegate success";
    EXPECT_EQ(outScratchSize, EXPECTED_DELEGATE_OUT) << "outScratchSize must be propagated from the delegate";
}

// Boundary: count exceeds UINT32_MAX must be accepted as a full u64 (the core of the u32->u64 change).
TEST_F(HcclCommGraphGetAllReduceScratchSizeTest,
       Ut_HcclCommGraphGetAllReduceScratchSize_When_CountExceedsU32Max_Expect_DelegateAcceptsFullU64)
{
    MockHcclCommScratchSize(HCCL_SUCCESS, EXPECTED_DELEGATE_OUT);
    u64 outScratchSize = 0;
    HcclResult ret =
        HcclCommGraphGetAllReduceScratchSize(MakeOpHandle(), U64_COUNT_EXCEED_U32, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "u64 count larger than UINT32_MAX must not break delegation";
    EXPECT_EQ(outScratchSize, EXPECTED_DELEGATE_OUT) << "outScratchSize must be propagated for the large u64 count";
}

// Boundary: count == 0 must still delegate successfully.
TEST_F(HcclCommGraphGetAllReduceScratchSizeTest,
       Ut_HcclCommGraphGetAllReduceScratchSize_When_CountIsZero_Expect_DelegateSuccess)
{
    MockHcclCommScratchSize(HCCL_SUCCESS, EXPECTED_DELEGATE_OUT);
    u64 outScratchSize = 0;
    HcclResult ret = HcclCommGraphGetAllReduceScratchSize(MakeOpHandle(), 0, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "zero count must propagate delegate success";
}

// Error: a delegate failure must be propagated unchanged.
TEST_F(HcclCommGraphGetAllReduceScratchSizeTest,
       Ut_HcclCommGraphGetAllReduceScratchSize_When_DelegateReturnsError_Expect_ErrorPropagated)
{
    MockHcclCommScratchSize(HCCL_E_PARA, 0);
    u64 outScratchSize = 0;
    HcclResult ret = HcclCommGraphGetAllReduceScratchSize(MakeOpHandle(), 100, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_E_PARA) << "delegate error must be propagated to the caller";
}

// ============================================================================================
// HcomGetAllReduceScratchSize (src/legacy/ascend910/framework/hcom/hcom.cc)
//   HcclResult HcomGetAllReduceScratchSize(const char *group, const u64 count,
//                                          const HcclDataType dataType, u64 &outScratchSize);
//   Branches:
//     A  pComm != nullptr
//        A1  strGroup == HCCL_WORLD_GROUP          -> delegate to hcclComm->GetAllReduceScratchSize
//        A2  sub-group
//            A2a in map
//                A2a-i  pSubComm == nullptr        -> HCCL_E_PTR (CHK_PRT_RET)
//                A2a-ii pSubComm != nullptr        -> delegate to hcclComm->GetAllReduceScratchSize
//            A2b not in map                        -> small-data calc: memSize = SIZE_TABLE[type]*count;
//                                                     if memSize <= 64KB: outScratchSize = memSize*(8-1); return SUCCESS
//     B  else if group==nullptr || HcclGetCommHandle != SUCCESS -> outScratchSize=0; return SUCCESS
//        (implicit else) HcclGetCommHandle SUCCESS  -> delegate to hcclComm->GetAllReduceScratchSize
// ============================================================================================
class HcomGetAllReduceScratchSizeTest : public testing::Test {
protected:
    void SetUp() override
    {
        ClearHcomInfo();
    }

    void TearDown() override
    {
        ClearHcomInfo();
        GlobalMockObject::verify();
    }
};

// Branch B (param): uninitialized (pComm null) and null group -> success with zero scratch, no comm lookup.
TEST_F(HcomGetAllReduceScratchSizeTest,
       Ut_HcomGetAllReduceScratchSize_When_PCommNullGroupNull_Expect_SuccessZeroOut)
{
    u64 outScratchSize = SENTINEL_SCRATCH;
    HcclResult ret = HcomGetAllReduceScratchSize(nullptr, 100, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "null group with no pComm must return success";
    EXPECT_EQ(outScratchSize, 0ULL) << "outScratchSize must be reset to 0 on the not-initialized branch";
}

// Branch B (error): pComm null, group set but HcclGetCommHandle fails -> success with zero scratch.
TEST_F(HcomGetAllReduceScratchSizeTest,
       Ut_HcomGetAllReduceScratchSize_When_PCommNullHandleFails_Expect_SuccessZeroOut)
{
    MockGetCommHandleFail();
    u64 outScratchSize = SENTINEL_SCRATCH;
    HcclResult ret = HcomGetAllReduceScratchSize("any_group", 100, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "failed comm handle lookup must fall back to success with zero scratch";
    EXPECT_EQ(outScratchSize, 0ULL) << "outScratchSize must be reset to 0 when init is not called";
}

// Branch A1 (normal): pComm set, world group (group=nullptr) -> delegate succeeds and propagates out-param.
TEST_F(HcomGetAllReduceScratchSizeTest,
       Ut_HcomGetAllReduceScratchSize_When_PCommSetWorldGroup_Expect_DelegateSuccess)
{
    SetPComm();
    MockCheckGroupNameOk();
    MockHcclCommScratchSize(HCCL_SUCCESS, EXPECTED_DELEGATE_OUT);
    u64 outScratchSize = 0;
    HcclResult ret = HcomGetAllReduceScratchSize(nullptr, 100, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "world group must delegate to hcclComm->GetAllReduceScratchSize";
    EXPECT_EQ(outScratchSize, EXPECTED_DELEGATE_OUT) << "outScratchSize must be propagated from the delegate";
}

// Branch A2a-ii (normal): pComm set, sub-group present in map with a valid sub-comm -> delegate succeeds.
TEST_F(HcomGetAllReduceScratchSizeTest,
       Ut_HcomGetAllReduceScratchSize_When_PCommSetSubGroupInMap_Expect_DelegateSuccess)
{
    SetPComm();
    SetSubGroup("sub_group", true);
    MockCheckGroupNameOk();
    MockHcclCommScratchSize(HCCL_SUCCESS, EXPECTED_DELEGATE_OUT);
    u64 outScratchSize = 0;
    HcclResult ret = HcomGetAllReduceScratchSize("sub_group", 100, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "sub-group in map must delegate via pSubComm";
    EXPECT_EQ(outScratchSize, EXPECTED_DELEGATE_OUT) << "outScratchSize must be propagated from the delegate";
}

// Branch A2a-i (error): pComm set, sub-group in map but pSubComm null -> HCCL_E_PTR.
TEST_F(HcomGetAllReduceScratchSizeTest,
       Ut_HcomGetAllReduceScratchSize_When_PCommSetSubGroupInMapNullSubComm_Expect_PtrError)
{
    SetPComm();
    SetSubGroup("sub_group", false);
    MockCheckGroupNameOk();
    u64 outScratchSize = 0;
    HcclResult ret = HcomGetAllReduceScratchSize("sub_group", 100, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_E_PTR) << "null pSubComm for a mapped sub-group must return HCCL_E_PTR";
}

// Branch A2b (normal): pComm set, sub-group not in map, small data -> computed scratch = unitSize*count*7.
TEST_F(HcomGetAllReduceScratchSizeTest,
       Ut_HcomGetAllReduceScratchSize_When_PCommSetSubGroupNotInMapSmallData_Expect_ComputedScratch)
{
    SetPComm();
    MockCheckGroupNameOk();
    const u64 count = 100;
    u64 outScratchSize = 0;
    HcclResult ret = HcomGetAllReduceScratchSize("missing_group", count, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "sub-group not in map must compute scratch and return success";
    const u64 expected = FP32_UNIT_SIZE * count * DEVICE_EIGHT_MINUS_ONE;
    EXPECT_EQ(outScratchSize, expected) << "small-data scratch must be memSize * (DEVICE_EIGHT - 1)";
}

// Branch A2b (boundary, the u32->u64 fix): count > UINT32_MAX must keep memSize large so the small-data branch is
// skipped and outScratchSize is left untouched. A u32 param would truncate count to 0, compute memSize=0, wrongly
// enter the small-data branch and overwrite outScratchSize with 0.
TEST_F(HcomGetAllReduceScratchSizeTest,
       Ut_HcomGetAllReduceScratchSize_When_PCommSetSubGroupNotInMapLargeU64Count_Expect_OutUnchanged)
{
    SetPComm();
    MockCheckGroupNameOk();
    u64 outScratchSize = SENTINEL_SCRATCH;
    HcclResult ret =
        HcomGetAllReduceScratchSize("missing_group", U64_COUNT_EXCEED_U32, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "large u64 count must not break the not-in-map branch";
    EXPECT_EQ(outScratchSize, SENTINEL_SCRATCH) << "large u64 count must skip the small-data branch (no truncation)";
}

// Branch A2b (boundary): count == 0 -> memSize 0, small-data branch -> scratch 0.
TEST_F(HcomGetAllReduceScratchSizeTest,
       Ut_HcomGetAllReduceScratchSize_When_PCommSetSubGroupNotInMapZeroCount_Expect_ZeroScratch)
{
    SetPComm();
    MockCheckGroupNameOk();
    u64 outScratchSize = SENTINEL_SCRATCH;
    HcclResult ret = HcomGetAllReduceScratchSize("missing_group", 0, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_SUCCESS) << "zero count must compute scratch and return success";
    EXPECT_EQ(outScratchSize, 0ULL) << "zero count must yield zero scratch on the small-data branch";
}

// Param validation / error: HcomCheckGroupName failure must be propagated via CHK_RET.
TEST_F(HcomGetAllReduceScratchSizeTest,
       Ut_HcomGetAllReduceScratchSize_When_CheckGroupNameFails_Expect_ErrorPropagated)
{
    SetPComm();
    MockCheckGroupNameFail();
    u64 outScratchSize = 0;
    HcclResult ret = HcomGetAllReduceScratchSize("any_group", 100, HCCL_DATA_TYPE_FP32, outScratchSize);
    EXPECT_EQ(ret, HCCL_E_PARA) << "HcomCheckGroupName failure must be propagated";
}
