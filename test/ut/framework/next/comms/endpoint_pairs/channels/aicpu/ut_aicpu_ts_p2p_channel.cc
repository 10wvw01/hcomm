#include "gtest/gtest.h"
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>

#define private public
#define protected public
#include "aicpu/aicpu_ts_p2p_channel.h"
#include "endpoint.h"
#include "buffer/local_ub_rma_buffer.h"
#include "makebufs_helper.h"
#undef private
#undef protected
using namespace hcomm;

namespace {
class StubEndpointForP2pChannel : public Endpoint {
public:
    StubEndpointForP2pChannel()
        : Endpoint(MakeDesc())
    {
    }

    HcclResult Init() override { return HCCL_SUCCESS; }
    HcclResult ServerSocketListen(const uint32_t) override { return HCCL_SUCCESS; }
    HcclResult RegisterMemory(HcommMem, const char *, void **) override { return HCCL_SUCCESS; }
    HcclResult UnregisterMemory(void *) override { return HCCL_SUCCESS; }
    HcclResult MemoryExport(void *, void **, uint32_t *) override { return HCCL_SUCCESS; }
    HcclResult MemoryImport(const void *, uint32_t, HcommMem *) override { return HCCL_SUCCESS; }
    HcclResult MemoryUnimport(const void *, uint32_t) override { return HCCL_SUCCESS; }
    HcclResult GetAllMemHandles(void **, uint32_t *) override { return HCCL_SUCCESS; }

private:
    static EndpointDesc MakeDesc()
    {
        EndpointDesc desc{};
        desc.protocol = COMM_PROTOCOL_PCIE;
        desc.loc.locType = ENDPOINT_LOC_TYPE_DEVICE;
        desc.loc.device.devPhyId = 3;
        return desc;
    }
};

class NullBufRmaBuffer : public Hccl::LocalRmaBuffer {
public:
    NullBufRmaBuffer() : Hccl::LocalRmaBuffer(nullptr, Hccl::RmaType::IPC) {}
    std::string Describe() const override { return "NullBufRmaBuffer"; }
};

std::shared_ptr<Hccl::LocalUbRmaBuffer> MakeLocalRmaBuffer(uintptr_t addr, u64 size, const char *tag)
{
    auto buffer = std::make_shared<Hccl::Buffer>(addr, size, HCCL_MEM_TYPE_DEVICE, tag);
    return std::make_shared<Hccl::LocalUbRmaBuffer>(buffer);
}
} // namespace

class AicpuTsP2pChannelTest : public testing::Test {
protected:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() override {}
    void TearDown() override { GlobalMockObject::verify(); }
};

TEST_F(AicpuTsP2pChannelTest, Ut_MakeRmaBufferVecFromMemHandles_When_NullHandle_Expect_Error)
{
    HcommMemHandle memHandles[1] = { nullptr };
    std::vector<Hccl::LocalRmaBuffer *> bufferVec;

    EXPECT_NE(MakeRmaBufferVecFromMemHandles(memHandles, 1, bufferVec, "AicpuTsP2pChannel"), HCCL_SUCCESS);
    EXPECT_TRUE(bufferVec.empty());
}

TEST_F(AicpuTsP2pChannelTest, Ut_MakeRmaBufferVecFromMemHandles_When_ZeroHandles_Expect_EmptyBufferVec)
{
    std::vector<Hccl::LocalRmaBuffer *> bufferVec{reinterpret_cast<Hccl::LocalRmaBuffer *>(0x1)};

    ASSERT_EQ(MakeRmaBufferVecFromMemHandles(nullptr, 0, bufferVec, "AicpuTsP2pChannel"), HCCL_SUCCESS);
    EXPECT_TRUE(bufferVec.empty());
}

TEST_F(AicpuTsP2pChannelTest, Ut_MakeRmaBufferVecFromMemHandles_When_ValidHandle_Expect_FillBufferVec)
{
    auto localRmaBuffer = MakeLocalRmaBuffer(0x1000U, 0x2000U, "p2p_ut");
    HcommMemHandle memHandles[1] = { reinterpret_cast<HcommMemHandle>(localRmaBuffer.get()) };
    std::vector<Hccl::LocalRmaBuffer *> bufferVec;

    ASSERT_EQ(MakeRmaBufferVecFromMemHandles(memHandles, 1, bufferVec, "AicpuTsP2pChannel"), HCCL_SUCCESS);
    ASSERT_EQ(bufferVec.size(), 1U);
    EXPECT_EQ(bufferVec[0], localRmaBuffer.get());
}

TEST_F(AicpuTsP2pChannelTest, Ut_MakeRmaBufferVecFromMemHandles_When_GetBufNull_Expect_Error)
{
    NullBufRmaBuffer nullBuf;
    HcommMemHandle memHandles[1] = { reinterpret_cast<HcommMemHandle>(&nullBuf) };
    std::vector<Hccl::LocalRmaBuffer *> bufferVec;

    EXPECT_NE(MakeRmaBufferVecFromMemHandles(memHandles, 1, bufferVec, "AicpuTsP2pChannel"), HCCL_SUCCESS);
    EXPECT_TRUE(bufferVec.empty());
}

TEST_F(AicpuTsP2pChannelTest, Ut_ParseInputParam_WhenExchangeAllMemsFalse_Expect_FillCommonRes)
{
    StubEndpointForP2pChannel endpoint;
    auto localRmaBuffer = MakeLocalRmaBuffer(0x3000U, 0x1000U, "p2p_parse");
    HcommMemHandle memHandles[1] = { reinterpret_cast<HcommMemHandle>(localRmaBuffer.get()) };
    HcommChannelDesc desc{};
    desc.exchangeAllMems = false;
    desc.memHandles = memHandles;
    desc.memHandleNum = 1;

    AicpuTsP2pChannel ch(reinterpret_cast<EndpointHandle>(&endpoint), desc);

    ASSERT_EQ(ch.ParseInputParam(), HCCL_SUCCESS);
    ASSERT_EQ(ch.commonRes_.bufferVec.size(), 1U);
    EXPECT_EQ(ch.commonRes_.bufferVec[0], localRmaBuffer.get());
}
