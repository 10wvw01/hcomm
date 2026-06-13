/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "ut_aicpu_ts_base.h"
#include "ub_transport_lite_impl.h"

using namespace hccl;

class UtAicpuTsHcommReadOnThread : public UtAicpuTsBase
{
protected:
    static void SetUpTestCase()
    {
        std::cout << "UtAicpuTsHcommReadOnThread tests set up." << std::endl;
    }

    static void TearDownTestCase()
    {
        std::cout << "UtAicpuTsHcommReadOnThread tests tear down." << std::endl;
    }

    virtual void SetUp() override
    {
        std::cout << "A Test case in UtAicpuTsHcommReadOnThread SetUp" << std::endl;
        UtAicpuTsBase::SetUp();
    }

    virtual void TearDown() override
    {
        UtAicpuTsBase::TearDown();
        std::cout << "A Test case in UtAicpuTsHcommReadOnThread TearDown" << std::endl;
    }

    uint64_t tempDst[6] = {0};
    uint64_t tempSrc[6] = {1, 1, 4, 5, 1, 4};
    void *dst = reinterpret_cast<void *>(tempDst);
    void *src = reinterpret_cast<void *>(tempSrc);
    uint64_t len = sizeof(tempDst);
    std::vector<char> uniqueId;
    Hccl::UbTransportLiteImpl transportDev{uniqueId};
    ChannelHandle devHandle = reinterpret_cast<ChannelHandle>(&transportDev);
    int32_t res{HCCL_E_RESERVED};
};

namespace {
class RecordingReadTransportLiteImpl : public Hccl::UbTransportLiteImpl {
public:
    explicit RecordingReadTransportLiteImpl(std::vector<char> &uniqueId) : Hccl::UbTransportLiteImpl(uniqueId)
    {
    }

    HcclResult BuildLocRmaBufferLite(const uintptr_t addr, const size_t size,
        Hccl::RmaBufferLite &rmaBufferLite) override
    {
        buildCalled = true;
        buildAddr = addr;
        buildSize = size;
        rmaBufferLite = Hccl::RmaBufferLite(addr, size, tokenId, tokenValue);
        return HCCL_SUCCESS;
    }

    void Read(const Hccl::RmaBufferLite &loc, const Hccl::Buffer &rmt, const Hccl::StreamLite &stream) override
    {
        (void)stream;
        readCalled = true;
        locAddr = loc.GetAddr();
        locSize = loc.GetSize();
        rmtAddr = rmt.GetAddr();
        rmtSize = rmt.GetSize();
        locTokenId = loc.GetTokenId();
        locTokenValue = loc.GetTokenValue();
    }

    bool buildCalled{false};
    bool readCalled{false};
    uintptr_t buildAddr{0};
    size_t buildSize{0};
    u64 locAddr{0};
    u64 locSize{0};
    uintptr_t rmtAddr{0};
    size_t rmtSize{0};
    u32 locTokenId{0};
    u32 locTokenValue{0};
    const u32 tokenId{0x1234U};
    const u32 tokenValue{0x5678U};
};
} // namespace

TEST_F(UtAicpuTsHcommReadOnThread, Ut_HcommReadOnThread_When_Normal_Expect_ReturnIsHCCL_SUCCESS)
{
    res = HcommReadOnThread(thread, devHandle, dst, src, len);
    EXPECT_EQ(res, HCCL_SUCCESS);
}

TEST_F(UtAicpuTsHcommReadOnThread, Ut_HcommReadOnThread_When_Thread_IsNull_Expect_ReturnIsHCCL_E_PTR)
{
    res = HcommReadOnThread(0, devHandle, dst, src, len);
    EXPECT_EQ(res, HCCL_E_PTR);
}

TEST_F(UtAicpuTsHcommReadOnThread, Ut_HcommReadOnThread_When_BuildLocRmaBufferLite_Fail_Expect_ReturnIsHCCL_E_INTERNAL)
{
    GlobalMockObject::verify();
    auto *const transportLitePtr = reinterpret_cast<Hccl::UbTransportLiteImpl *>(devHandle);
 	MOCKER_CPP_VIRTUAL(transportLitePtr, &Hccl::UbTransportLiteImpl::BuildLocRmaBufferLite)
        .stubs()
        .with(any(), any(), any())
        .will(returnValue(HCCL_E_INTERNAL));

    res = HcommReadOnThread(thread, devHandle, dst, src, len);
    EXPECT_EQ(res, HCCL_E_INTERNAL);
}

TEST_F(UtAicpuTsHcommReadOnThread,
    Ut_HcommReadOnThread_When_ReadSingle400MHostMem_Expect_LargeLenAndAddrsPreserved)
{
    constexpr uintptr_t kLocalDeviceDst = 0x200000000ULL;
    constexpr uintptr_t kRemoteHostSrc = 0x500000000ULL;
    constexpr uint64_t kReadLen = 400ULL * 1024ULL * 1024ULL;

    std::vector<char> localUniqueId;
    RecordingReadTransportLiteImpl transport(localUniqueId);
    ChannelHandle channel = reinterpret_cast<ChannelHandle>(&transport);

    res = HcommReadOnThread(thread, channel, reinterpret_cast<void *>(kLocalDeviceDst),
        reinterpret_cast<const void *>(kRemoteHostSrc), kReadLen);
    EXPECT_EQ(res, HCCL_SUCCESS);
    EXPECT_TRUE(transport.buildCalled);
    EXPECT_TRUE(transport.readCalled);
    EXPECT_EQ(transport.buildAddr, kLocalDeviceDst);
    EXPECT_EQ(transport.buildSize, kReadLen);
    EXPECT_EQ(transport.locAddr, kLocalDeviceDst);
    EXPECT_EQ(transport.locSize, kReadLen);
    EXPECT_EQ(transport.rmtAddr, kRemoteHostSrc);
    EXPECT_EQ(transport.rmtSize, kReadLen);
    EXPECT_EQ(transport.locTokenId, transport.tokenId);
    EXPECT_EQ(transport.locTokenValue, transport.tokenValue);
}
