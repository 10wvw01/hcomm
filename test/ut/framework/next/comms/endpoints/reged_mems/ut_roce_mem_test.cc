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
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>
#include "endpoint.h"
#include "endpoint_pair.h"
#include "hcomm_res.h"
#include "hcomm_c_adpt.h"
#include "invalid_params_exception.h"
#include "null_ptr_exception.h"

#define private public
#define protected public

#include "roce_mem.h"

#undef protected
#undef private

using namespace hcomm;

class RoceRegedMemMgrTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "RoceRegedMemMgrTest tests set up." << std::endl;
    }

    static void TearDownTestCase()
    {
        std::cout << "RoceRegedMemMgrTest tests tear down." << std::endl;
    }

    virtual void SetUp()
    {
        std::cout << "A Test case in RoceRegedMemMgrTest SetUP" << std::endl;
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        std::cout << "A Test case in RoceRegedMemMgrTest TearDown" << std::endl;
    }
};

template <typename Mgr, typename Key>
static uint64_t GetRef(Mgr& mgr, const Key& key)
{
    for (auto it = mgr.Begin(); it != mgr.End(); ++it) {
        if (it->first == key) {
            return it->second.ref;
        }
    }
    return 0;
}

TEST_F(RoceRegedMemMgrTest, Ut_GetParamsFromMemDesc_When_DescLenTooSmall_Expect_Return_Error)
{
    std::shared_ptr<RoceRegedMemMgr> roceRegedMemMgrPtr = std::make_shared<RoceRegedMemMgr>();
    EndpointDesc endpointDesc;
    Hccl::ExchangeRdmaBufferDto dto;

    char buffer[10];
    uint32_t descLen = 10;

    HcclResult ret = roceRegedMemMgrPtr->GetParamsFromMemDesc(buffer, descLen, endpointDesc, dto);
    EXPECT_EQ(HCCL_E_INTERNAL, ret);
}

TEST_F(RoceRegedMemMgrTest, ut_RoceRegedMemMgr_When_ChildRangeRegistered_Expect_ReturnInternal)
{
    RoceRegedMemMgr roceRegedMemMgr{};
    HcommMem parent{};
    parent.type = CommMemType::COMM_MEM_TYPE_DEVICE;
    parent.addr = reinterpret_cast<void *>(0x1000ULL);
    parent.size = 4096;
    void *parentHandle = nullptr;
    ASSERT_EQ(roceRegedMemMgr.RegisterMemory(parent, "parent", &parentHandle), HCCL_SUCCESS);

    auto *parentBuf = static_cast<Hccl::LocalRdmaRmaBuffer *>(parentHandle);
    hccl::BufferKey<uintptr_t, u64> parentKey(parentBuf->GetAddr(),
        static_cast<uint64_t>(parentBuf->GetSize()));
    EXPECT_TRUE(roceRegedMemMgr.localRdmaRmaBufferMgr_->Find(parentKey).first);
    EXPECT_EQ(GetRef(*roceRegedMemMgr.localRdmaRmaBufferMgr_, parentKey), 1u);

    HcommMem child{};
    child.type = CommMemType::COMM_MEM_TYPE_DEVICE;
    child.addr = reinterpret_cast<void *>(0x1000ULL);
    child.size = 1024;
    void *childHandle = nullptr;
    EXPECT_EQ(roceRegedMemMgr.RegisterMemory(child, "child", &childHandle), HCCL_E_INTERNAL);
    EXPECT_EQ(childHandle, nullptr);
    EXPECT_EQ(GetRef(*roceRegedMemMgr.localRdmaRmaBufferMgr_, parentKey), 1u);

    EXPECT_EQ(roceRegedMemMgr.UnregisterMemory(parentHandle), HCCL_SUCCESS);
    EXPECT_FALSE(roceRegedMemMgr.localRdmaRmaBufferMgr_->Find(parentKey).first);
}

TEST_F(RoceRegedMemMgrTest, ut_RoceRegedMemMgr_When_OverlapRangeRegistered_Expect_ReturnInternal)
{
    RoceRegedMemMgr roceRegedMemMgr{};
    HcommMem first{};
    first.type = CommMemType::COMM_MEM_TYPE_DEVICE;
    first.addr = reinterpret_cast<void *>(0x5000ULL);
    first.size = 4096;
    void *firstHandle = nullptr;
    ASSERT_EQ(roceRegedMemMgr.RegisterMemory(first, "first", &firstHandle), HCCL_SUCCESS);

    auto *firstBuf = static_cast<Hccl::LocalRdmaRmaBuffer *>(firstHandle);
    hccl::BufferKey<uintptr_t, u64> firstKey(firstBuf->GetAddr(),
        static_cast<uint64_t>(firstBuf->GetSize()));

    HcommMem overlap{};
    overlap.type = CommMemType::COMM_MEM_TYPE_DEVICE;
    overlap.addr = reinterpret_cast<void *>(0x5800ULL);
    overlap.size = 4096;
    void *overlapHandle = nullptr;
    EXPECT_EQ(roceRegedMemMgr.RegisterMemory(overlap, "overlap", &overlapHandle), HCCL_E_INTERNAL);
    EXPECT_EQ(overlapHandle, nullptr);
    EXPECT_EQ(GetRef(*roceRegedMemMgr.localRdmaRmaBufferMgr_, firstKey), 1u);

    EXPECT_EQ(roceRegedMemMgr.UnregisterMemory(firstHandle), HCCL_SUCCESS);
}

// 多次注册同一范围，各自解注册
TEST_F(RoceRegedMemMgrTest, ut_RoceRegedMemMgr_When_MultipleSameRange_Expect_AllSuccess)
{
    RoceRegedMemMgr roceRegedMemMgr{};
    HcommMem mem;
    mem.type = CommMemType::COMM_MEM_TYPE_DEVICE;
    mem.addr = (void*)0x5000;
    mem.size = 2048;

    void *h1 = nullptr, *h2 = nullptr, *h3 = nullptr;
    EXPECT_EQ(roceRegedMemMgr.RegisterMemory(mem, "t1", &h1), HCCL_SUCCESS);
    auto* parentBuf = static_cast<Hccl::LocalRdmaRmaBuffer*>(h1);
    hccl::BufferKey<uintptr_t, u64> parentKey(parentBuf->GetAddr(),
        static_cast<uint64_t>(parentBuf->GetSize()));
    EXPECT_EQ(GetRef(*roceRegedMemMgr.localRdmaRmaBufferMgr_, parentKey), 1u);

    EXPECT_EQ(roceRegedMemMgr.RegisterMemory(mem, "t2", &h2), HCCL_SUCCESS);
    EXPECT_EQ(h2, h1);
    EXPECT_EQ(GetRef(*roceRegedMemMgr.localRdmaRmaBufferMgr_, parentKey), 2u);

    EXPECT_EQ(roceRegedMemMgr.RegisterMemory(mem, "t3", &h3), HCCL_SUCCESS);
    EXPECT_EQ(h3, h1);
    EXPECT_EQ(GetRef(*roceRegedMemMgr.localRdmaRmaBufferMgr_, parentKey), 3u);

    // ref 3→2
    EXPECT_EQ(roceRegedMemMgr.UnregisterMemory(h3), HCCL_SUCCESS);
    EXPECT_EQ(GetRef(*roceRegedMemMgr.localRdmaRmaBufferMgr_, parentKey), 2u);
    // ref 2→1
    EXPECT_EQ(roceRegedMemMgr.UnregisterMemory(h2), HCCL_SUCCESS);
    EXPECT_EQ(GetRef(*roceRegedMemMgr.localRdmaRmaBufferMgr_, parentKey), 1u);
    // ref 1→0
    EXPECT_EQ(roceRegedMemMgr.UnregisterMemory(h1), HCCL_SUCCESS);
    EXPECT_EQ(GetRef(*roceRegedMemMgr.localRdmaRmaBufferMgr_, parentKey), 0u);
}

TEST_F(RoceRegedMemMgrTest, Ut_GetParamsFromMemDesc_When_DescLenEqualSize_Expect_Return_Success)
{
    std::shared_ptr<RoceRegedMemMgr> roceRegedMemMgrPtr = std::make_shared<RoceRegedMemMgr>();
    EndpointDesc endpointDesc;
    Hccl::ExchangeRdmaBufferDto dto;

    char buffer[sizeof(EndpointDesc)];
    uint32_t descLen = sizeof(EndpointDesc);

    MOCKER_CPP_VIRTUAL(dto,&Hccl::ExchangeRdmaBufferDto::Deserialize)
        .stubs();

    HcclResult ret = roceRegedMemMgrPtr->GetParamsFromMemDesc(buffer, descLen, endpointDesc, dto);
    EXPECT_EQ(HCCL_SUCCESS, ret);
}
