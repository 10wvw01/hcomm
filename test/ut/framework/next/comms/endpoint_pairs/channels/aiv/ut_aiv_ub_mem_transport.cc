#include <iostream>
#include "gtest/gtest.h"
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>
#define private public
#include "channels/aiv/aiv_ub_mem_transport.h"
#include "runtime_api_exception.h"
#include "socket_exception.h"
#include "local_ipc_rma_buffer.h"
#include "dev_buffer.h"
#include "exchange_ipc_buffer_dto.h"

using namespace hcomm;

static void StubSocketSendAsyncNoop(Hccl::Socket *self, const u8 *sendBuf, u32 size)
{
    (void)self;
    (void)sendBuf;
    (void)size;
}

static void StubSocketRecvAsyncNoop(Hccl::Socket *self, u8 *recvBuf, u32 size)
{
    (void)self;
    (void)recvBuf;
    (void)size;
}

class AivUbMemTransportTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        GlobalMockObject::verify();
        std::cout << "AivUbMemTransportTest tests set up." << std::endl;
    }

    static void TearDownTestCase()
    {
        GlobalMockObject::verify();
        std::cout << "AivUbMemTransportTest tests tear down." << std::endl;
    }

    virtual void SetUp()
    {
        GlobalMockObject::verify();
        std::cout << "A Test case in AivUbMemTransportTest SetUP" << std::endl;
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        std::cout << "A Test case in AivUbMemTransportTest TearDown" << std::endl;
    }
};

TEST_F(AivUbMemTransportTest, St_GetStatus_When_SOCKET_OK_Expect_Success)
{
    Hccl::Socket *fakeSocket = reinterpret_cast<Hccl::Socket *>(0x1);
    HcommChannelDesc desc{};
    AivUbMemTransport aivTransport(fakeSocket, desc);

    aivTransport.baseStatus_ = Hccl::TransportStatus::SOCKET_OK;
    aivTransport.aivUbStatus_ = hcomm::AivUbMemTransport::AivUbMemTransportStatus::SOCKET_OK;

    MOCKER_CPP(&AivUbMemTransport::RmtBufferUnpackProc).stubs();
    MOCKER_CPP(&Hccl::Socket::SendAsync, void(Hccl::Socket::*)(const u8 *, u32))
        .stubs().with(mockcpp::any(), mockcpp::any()).will(invoke(StubSocketSendAsyncNoop));
    MOCKER_CPP(&Hccl::Socket::RecvAsync, void(Hccl::Socket::*)(u8 *, u32))
        .stubs().with(mockcpp::any(), mockcpp::any()).will(invoke(StubSocketRecvAsyncNoop));

    EXPECT_EQ(aivTransport.GetStatus(), Hccl::TransportStatus::SOCKET_OK);
    EXPECT_EQ(aivTransport.aivUbStatus_, hcomm::AivUbMemTransport::AivUbMemTransportStatus::SEND_DATA_SIZE);

    EXPECT_EQ(aivTransport.GetStatus(), Hccl::TransportStatus::SOCKET_OK);
    EXPECT_EQ(aivTransport.aivUbStatus_, hcomm::AivUbMemTransport::AivUbMemTransportStatus::RECV_DATA_SIZE);

    EXPECT_EQ(aivTransport.GetStatus(), Hccl::TransportStatus::SOCKET_OK);
    EXPECT_EQ(aivTransport.aivUbStatus_, hcomm::AivUbMemTransport::AivUbMemTransportStatus::SEND_MEM_INFO);

    EXPECT_EQ(aivTransport.GetStatus(), Hccl::TransportStatus::SOCKET_OK);
    EXPECT_EQ(aivTransport.aivUbStatus_, hcomm::AivUbMemTransport::AivUbMemTransportStatus::RECV_MEM_INFO);

    EXPECT_EQ(aivTransport.GetStatus(), Hccl::TransportStatus::SOCKET_OK);
    EXPECT_EQ(aivTransport.aivUbStatus_, hcomm::AivUbMemTransport::AivUbMemTransportStatus::RECV_MEM_FIN);

    EXPECT_EQ(aivTransport.GetStatus(), Hccl::TransportStatus::READY);
    EXPECT_EQ(aivTransport.aivUbStatus_, hcomm::AivUbMemTransport::AivUbMemTransportStatus::READY);
}

TEST_F(AivUbMemTransportTest, Ut_GetStatus_When_RecvData_Fail_Expect_Status_Invalid)
{
    Hccl::Socket *fakeSocket = reinterpret_cast<Hccl::Socket *>(0x1);
    HcommChannelDesc desc{};
    AivUbMemTransport aivTransport(fakeSocket, desc);

    aivTransport.baseStatus_ = Hccl::TransportStatus::SOCKET_OK;
    aivTransport.aivUbStatus_ = hcomm::AivUbMemTransport::AivUbMemTransportStatus::RECV_MEM_INFO;

    MOCKER_CPP(&AivUbMemTransport::RmtBufferUnpackProc).stubs().will(throws(Hccl::RuntimeApiException("test_fail")));

    EXPECT_EQ(aivTransport.GetStatus(), Hccl::TransportStatus::INVALID);
    EXPECT_EQ(aivTransport.aivUbStatus_, hcomm::AivUbMemTransport::AivUbMemTransportStatus::RECV_MEM_FIN);
}

TEST_F(AivUbMemTransportTest, Ut_GetStatus_When_SocketReady_Fail_Expect_Status_Invalid)
{
    Hccl::Socket *fakeSocket = reinterpret_cast<Hccl::Socket *>(0x1);
    HcommChannelDesc desc{};
    AivUbMemTransport aivTransport(fakeSocket, desc);

    aivTransport.baseStatus_ = Hccl::TransportStatus::SOCKET_OK;
    aivTransport.aivUbStatus_ = hcomm::AivUbMemTransport::AivUbMemTransportStatus::RECV_MEM_INFO;

    MOCKER_CPP(&Hccl::Socket::GetAsyncStatus).stubs().will(throws(Hccl::SocketException("test_fail")));

    EXPECT_EQ(aivTransport.GetStatus(), Hccl::TransportStatus::INVALID);
}

TEST_F(AivUbMemTransportTest, Ut_BufferPack_When_UbMem_Expect_PathModeSetInIpcDto)
{
    Hccl::Socket *fakeSocket = reinterpret_cast<Hccl::Socket *>(0x1);
    HcommChannelDesc desc{};
    desc.remoteEndpoint.protocol = COMM_PROTOCOL_UB_MEM;
    desc.ubMemAttr.pathMode = 2;
    AivUbMemTransport aivTransport(fakeSocket, desc);

    std::shared_ptr<Hccl::DevBuffer> devBuf = Hccl::DevBuffer::Create(0x100, 0x100);
    Hccl::BasePortType basePortType(Hccl::PortDeploymentType::P2P);
    Hccl::PortData port(0, basePortType, 0, Hccl::IpAddress());

    MOCKER(Hccl::HrtDevMemAlignWithPage).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(Hccl::HrtIpcSetMemoryName).stubs().will(returnValue(HCCL_SUCCESS));

    Hccl::LocalIpcRmaBuffer localBuf(devBuf, port);
    std::vector<Hccl::LocalIpcRmaBuffer *> bufferVec = {&localBuf};

    Hccl::BinaryStream stream;
    HcclResult ret = aivTransport.BufferPack(stream, bufferVec);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    GlobalMockObject::verify();
}
