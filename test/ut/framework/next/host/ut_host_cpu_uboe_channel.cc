#include "gtest/gtest.h"
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>
#include <vector>
#include <iostream>

#define private public

#include "cpu_uboe_endpoint.h"
#include "host_cpu_uboe_channel.h"
#include "host_cpu_uboe_connection.h"
#include "local_ub_rma_buffer.h"
#include "ip_address.h"
#include "rdma_handle_manager.h"
#include "hcomm_res.h"
#include "hcomm_c_adpt.h"
#include "socket.h"
#include "urma_api.h"
#include "dlurma_function.h"
#include "dlurma_function.h"
#include "adapter_rts_common.h"
#include "server_socket_manager.h"
#include "hccp_peer_manager.h"
#include "hccp.h"
#include "hcomm_adapter_urma.h"

using namespace hcomm;

namespace {
void SetupIpv4EndpointDesc(EndpointDesc &endpointDesc)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_IP_V4;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_HOST;
    struct in_addr addr4;
    addr4.s_addr = htonl(INADDR_LOOPBACK);
    endpointDesc.commAddr.addr = addr4;
}
}

class HostCpuUboeChannelTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "HostCpuUboeChannelTest tests set up." << std::endl;
    }

    static void TearDownTestCase()
    {
        std::cout << "HostCpuUboeChannelTest tests tear down." << std::endl;
    }

    virtual void SetUp()
    {
        std::cout << "A Test case in HostCpuUboeChannelTest SetUP" << std::endl;
        Hccl::IpAddress localIp("1.0.0.0");
        Hccl::IpAddress remoteIp("2.0.0.0");

        MOCKER(hrtGetDevice).stubs().will(returnValue(HCCL_SUCCESS));
        MOCKER(hrtGetDevicePhyIdByIndex).stubs().with(any(), any()).will(returnValue(HCCL_SUCCESS));

        RdmaHandle rdmaHandle = (void*)0x1000000;
        MOCKER(&Hccl::RdmaHandleManager::GetByAddr).stubs().will(returnValue(rdmaHandle));
        MOCKER(RaSocketSetWhiteListStatus).stubs().will(returnValue(0));
        MOCKER(&Hccl::HccpPeerManager::Init).stubs().will(returnValue(HCCL_SUCCESS));
        MOCKER(&Hccl::RdmaHandleManager::GetEidByHostIpAddr).stubs().will(returnValue(HCCL_SUCCESS));

        SetupIpv4EndpointDesc(epDesc);
        endpoint = std::make_unique<CpuUboeEndpoint>(epDesc);
        endpoint->Init();
        endpointHandle = static_cast<EndpointHandle>(endpoint.get());

        channelDesc.remoteEndpoint = epDesc;
        channelDesc.exchangeAllMems = true;
        channelDesc.port = 60001;

        fakeSocket = new Hccl::Socket(nullptr, localIp, 60001, remoteIp, "_0_1_",
                                      Hccl::SocketRole::SERVER, Hccl::NicType::HOST_NIC_TYPE);
        channelDesc.socket = static_cast<void*>(fakeSocket);

        rdmaHandle_ = rdmaHandle;
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        std::cout << "A Test case in HostCpuUboeChannelTest TearDown" << std::endl;
        delete fakeSocket;
    }

    std::unique_ptr<CpuUboeEndpoint> endpoint;
    EndpointHandle endpointHandle{};
    HcommChannelDesc channelDesc{};
    Hccl::Socket* fakeSocket;
    RdmaHandle rdmaHandle_{nullptr};
    EndpointDesc epDesc{};
};

TEST_F(HostCpuUboeChannelTest, Ut_When_ParseInputParam_NullEndpoint_Expect_HCCL_E_PTR)
{
    channelDesc.socket = nullptr;
    auto impl = std::make_unique<HostCpuUboeChannel>(nullptr, channelDesc);
    EXPECT_EQ(impl->Init(), HCCL_E_PTR);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_StartListen_Fail_Expect_Error)
{
    channelDesc.role = HCOMM_SOCKET_ROLE_SERVER;
    MOCKER(HcommEndpointStartListen).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));
    MOCKER_CPP(&hcomm::SocketMgr::PutSocket).stubs().will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_NE(impl->Init(), HCCL_SUCCESS);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_BuildBuffer_ExchangeAllMemsFalse_Expect_HCCL_E_NOT_SUPPORT)
{
    channelDesc.exchangeAllMems = false;
    MOCKER_CPP(&HostCpuUboeConnection::Init).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&hcomm::SocketMgr::PutSocket).stubs().will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->Init(), HCCL_E_NOT_SUPPORT);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Clean_Expect_HCCL_E_NOT_SUPPORT)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->Clean(), HCCL_E_NOT_SUPPORT);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Resume_Expect_HCCL_E_NOT_SUPPORT)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->Resume(), HCCL_E_NOT_SUPPORT);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_NotifyRecord_Expect_HCCL_E_NOT_SUPPORT)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->NotifyRecord(0), HCCL_E_NOT_SUPPORT);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_NotifyWait_Expect_HCCL_E_NOT_SUPPORT)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->NotifyWait(0, 1000), HCCL_E_NOT_SUPPORT);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_WriteWithNotify_Expect_HCCL_E_NOT_SUPPORT)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    void *dst = reinterpret_cast<void*>(0x2000);
    void *src = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->WriteWithNotify(dst, src, 64, 0), HCCL_E_NOT_SUPPORT);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetNotifyNum_Expect_HCCL_SUCCESS)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    uint32_t notifyNum = 0;
    EXPECT_EQ(impl->GetNotifyNum(&notifyNum), HCCL_SUCCESS);
    EXPECT_EQ(notifyNum, 0);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetNotifyNum_NullPtr_Expect_HCCL_E_PTR)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->GetNotifyNum(nullptr), HCCL_E_PTR);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetRemoteMems_Expect_HCCL_E_NOT_SUPPORT)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    uint32_t memNum = 0;
    CommMem *remoteMem = nullptr;
    char **memInfos = nullptr;
    EXPECT_EQ(impl->GetRemoteMems(&memNum, &remoteMem, &memInfos), HCCL_E_NOT_SUPPORT);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetSplitNum_ZeroLen_Expect_HCCL_E_PARA)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    uint64_t splitNum = 0;
    uint64_t maxJettyWrDataLen = 256 * 1024 * 1024;
    EXPECT_EQ(impl->GetSplitNum(0, maxJettyWrDataLen, splitNum), HCCL_E_PARA);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetSplitNum_ZeroMaxLen_Expect_HCCL_E_PARA)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    uint64_t splitNum = 0;
    EXPECT_EQ(impl->GetSplitNum(1024, 0, splitNum), HCCL_E_PARA);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetSplitNum_ValidLen_Expect_Success)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    uint64_t splitNum = 0;
    uint64_t maxJettyWrDataLen = 256 * 1024 * 1024;
    EXPECT_EQ(impl->GetSplitNum(256 * 1024 * 1024, maxJettyWrDataLen, splitNum), HCCL_SUCCESS);
    EXPECT_EQ(splitNum, 1);

    EXPECT_EQ(impl->GetSplitNum(512 * 1024 * 1024, maxJettyWrDataLen, splitNum), HCCL_SUCCESS);
    EXPECT_EQ(splitNum, 2);

    EXPECT_EQ(impl->GetSplitNum(300 * 1024 * 1024, maxJettyWrDataLen, splitNum), HCCL_SUCCESS);
    EXPECT_EQ(splitNum, 2);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetSplitNum_ExactDivide_Expect_CorrectSplitNum)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    uint64_t splitNum = 0;
    uint64_t maxLen = 1024;
    EXPECT_EQ(impl->GetSplitNum(4096, maxLen, splitNum), HCCL_SUCCESS);
    EXPECT_EQ(splitNum, 4);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetSplitNum_NotExactDivide_Expect_CeilingSplitNum)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    uint64_t splitNum = 0;
    uint64_t maxLen = 1024;
    EXPECT_EQ(impl->GetSplitNum(4000, maxLen, splitNum), HCCL_SUCCESS);
    EXPECT_EQ(splitNum, 4);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetSplitNum_SingleSplit_Expect_1)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    uint64_t splitNum = 0;
    uint64_t maxLen = 1024;
    EXPECT_EQ(impl->GetSplitNum(512, maxLen, splitNum), HCCL_SUCCESS);
    EXPECT_EQ(splitNum, 1);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetSplitNum_LenEqualsMaxLen_Expect_1)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    uint64_t splitNum = 0;
    uint64_t maxLen = 1024;
    EXPECT_EQ(impl->GetSplitNum(1024, maxLen, splitNum), HCCL_SUCCESS);
    EXPECT_EQ(splitNum, 1);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetLocSeg_EmptyBuffers_Expect_HCCL_E_INTERNAL)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    u64 segs = 0;
    void* addr = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->GetLocSeg(addr, 1024, segs), HCCL_E_INTERNAL);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetRemoteSeg_EmptyBuffers_Expect_HCCL_E_INTERNAL)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    u64 segs = 0;
    void* addr = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->GetRemoteSeg(addr, 1024, segs), HCCL_E_INTERNAL);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_SocketTimeout_Expect_FAILED)
{
    MOCKER_CPP(&Hccl::Socket::GetStatus).stubs().will(returnValue((Hccl::SocketStatus)Hccl::SocketStatus::TIMEOUT));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->socket_ = fakeSocket;
    ChannelStatus status = impl->GetStatus();
    EXPECT_EQ(status, ChannelStatus::FAILED);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_CheckSocketStatus_NullSocket_Expect_HCCL_E_PTR)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->socket_ = nullptr;
    EXPECT_EQ(impl->CheckSocketStatus(), HCCL_E_PTR);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_CheckSocketStatus_SocketOK_Expect_SocketOkState)
{
    MOCKER_CPP(&Hccl::Socket::GetStatus).stubs().will(returnValue((Hccl::SocketStatus)Hccl::SocketStatus::OK));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->socket_ = fakeSocket;
    EXPECT_EQ(impl->CheckSocketStatus(), HCCL_SUCCESS);
    EXPECT_EQ(impl->rdmaStatus_, HostCpuUboeChannel::RdmaStatus::SOCKET_OK);
    EXPECT_EQ(impl->channelStatus_, ChannelStatus::SOCKET_OK);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_CheckSocketStatus_SocketTimeout_Expect_SocketTimeoutState)
{
    MOCKER_CPP(&Hccl::Socket::GetStatus).stubs().will(returnValue((Hccl::SocketStatus)Hccl::SocketStatus::TIMEOUT));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->socket_ = fakeSocket;
    EXPECT_EQ(impl->CheckSocketStatus(), HCCL_SUCCESS);
    EXPECT_EQ(impl->channelStatus_, ChannelStatus::SOCKET_TIMEOUT);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Describe_Expect_NoThrow)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_NO_THROW(impl->Describe());
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Describe_NullSocket_Expect_NoThrow)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->socket_ = nullptr;
    EXPECT_NO_THROW(impl->Describe());
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Describe_NullConnection_Expect_NoThrow)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->connection_ = nullptr;
    EXPECT_NO_THROW(impl->Describe());
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Describe_NullBuffer_Expect_NoThrow)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->localRmaBuffers_.resize(1);
    impl->localRmaBuffers_[0] = nullptr;
    EXPECT_NO_THROW(impl->Describe());
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Init_WithDefaultPort_Expect_Success)
{
    channelDesc.port = 0;
    MOCKER(HcommEndpointStartListen).stubs().will(returnValue(static_cast<HcommResult>(HCCL_SUCCESS)));
    MOCKER(&Hccl::RdmaHandleManager::GetByAddr).stubs().will(returnValue(rdmaHandle_));
    MOCKER(RaSocketSetWhiteListStatus).stubs().will(returnValue(0));
    MOCKER_CPP(&DlUrmaFunction::DlUrmaFunctionInit).stubs().will(returnValue(HCCL_SUCCESS));

    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_NO_THROW(impl->Init());
}

TEST_F(HostCpuUboeChannelTest, Ut_When_ParseInputParam_NullSocket_Expect_NoThrow)
{
    channelDesc.socket = nullptr;
    MOCKER(HcommEndpointStartListen).stubs().will(returnValue(static_cast<HcommResult>(HCCL_SUCCESS)));
    MOCKER(&Hccl::RdmaHandleManager::GetByAddr).stubs().will(returnValue(rdmaHandle_));
    MOCKER(RaSocketSetWhiteListStatus).stubs().will(returnValue(0));
    MOCKER_CPP(&hcomm::SocketMgr::GetSocket).stubs().with(any(), outBound(fakeSocket)).will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&DlUrmaFunction::DlUrmaFunctionInit).stubs().will(returnValue(HCCL_SUCCESS));

    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_NO_THROW(impl->Init());
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Init_WithExchangeAllMems_Expect_NoThrow)
{
    channelDesc.exchangeAllMems = true;
    MOCKER(HcommEndpointStartListen).stubs().will(returnValue(static_cast<HcommResult>(HCCL_SUCCESS)));
    MOCKER(&Hccl::RdmaHandleManager::GetByAddr).stubs().will(returnValue(rdmaHandle_));
    MOCKER(RaSocketSetWhiteListStatus).stubs().will(returnValue(0));
    MOCKER(HcommMemGetAllMemHandles).stubs().will(returnValue(static_cast<HcommResult>(HCCL_SUCCESS)));
    MOCKER_CPP(&DlUrmaFunction::DlUrmaFunctionInit).stubs().will(returnValue(HCCL_SUCCESS));

    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_NO_THROW(impl->Init());
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Init_ExchangeAllMemsFalse_SkipsStartListen_Expect_E_NOT_SUPPORT)
{
    channelDesc.exchangeAllMems = false;
    MOCKER(HcommEndpointStartListen).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));
    MOCKER_CPP(&HostCpuUboeConnection::Init).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&hcomm::SocketMgr::PutSocket).stubs().will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->Init(), HCCL_E_NOT_SUPPORT);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetStatus_SocketOK_Expect_SOCKET_OK)
{
    MOCKER_CPP(&Hccl::Socket::GetStatus).stubs().will(returnValue((Hccl::SocketStatus)Hccl::SocketStatus::OK));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->socket_ = fakeSocket;
    ChannelStatus status = impl->GetStatus();
    EXPECT_EQ(status, ChannelStatus::SOCKET_OK);
    EXPECT_EQ(impl->rdmaStatus_, HostCpuUboeChannel::RdmaStatus::SOCKET_OK);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetStatus_SocketTimeout_Expect_E_NETWORK)
{
    MOCKER_CPP(&Hccl::Socket::GetStatus).stubs().will(returnValue((Hccl::SocketStatus)Hccl::SocketStatus::TIMEOUT));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->socket_ = fakeSocket;
    ChannelStatus innerStatus;
    HcclResult ret = impl->GetStatus(innerStatus);
    EXPECT_EQ(ret, HCCL_E_NETWORK);
    EXPECT_EQ(innerStatus, ChannelStatus::SOCKET_TIMEOUT);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetStatus_InitState_NullSocket_Expect_FAILED)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->socket_ = nullptr;
    impl->rdmaStatus_ = HostCpuUboeChannel::RdmaStatus::INIT;
    ChannelStatus status = impl->GetStatus();
    EXPECT_EQ(status, ChannelStatus::FAILED);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetStatus_InitState_SocketInit_Expect_E_AGAIN)
{
    MOCKER_CPP(&Hccl::Socket::GetStatus).stubs().will(returnValue((Hccl::SocketStatus)Hccl::SocketStatus::INIT));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->socket_ = fakeSocket;
    impl->rdmaStatus_ = HostCpuUboeChannel::RdmaStatus::INIT;
    ChannelStatus innerStatus;
    HcclResult ret = impl->GetStatus(innerStatus);
    EXPECT_EQ(ret, HCCL_E_AGAIN);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetStatus_SocketOkState_Expect_E_AGAIN)
{
    MOCKER_CPP(&HostCpuUboeConnection::CreateJetty).stubs().will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->connection_ = std::make_unique<HostCpuUboeConnection>(fakeSocket, rdmaHandle_);
    impl->rdmaStatus_ = HostCpuUboeChannel::RdmaStatus::SOCKET_OK;
    ChannelStatus innerStatus;
    HcclResult ret = impl->GetStatus(innerStatus);
    EXPECT_EQ(ret, HCCL_E_AGAIN);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetStatus_ConnOk_Expect_READY)
{
    MOCKER_CPP(&hcomm::SocketMgr::PutSocket).stubs().will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaStatus_ = HostCpuUboeChannel::RdmaStatus::CONN_OK;
    impl->channelStatus_ = ChannelStatus::READY;
    ChannelStatus innerStatus;
    HcclResult ret = impl->GetStatus(innerStatus);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(innerStatus, ChannelStatus::READY);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetStatus_DataExchangeFallThrough_Expect_ReadyAfterImport)
{
    MOCKER_CPP(&hcomm::SocketMgr::PutSocket).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HostCpuUboeConnection::ImportJetty).stubs().with(any()).will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaStatus_ = HostCpuUboeChannel::RdmaStatus::DATA_EXCHANGE;
    impl->connection_ = std::make_unique<HostCpuUboeConnection>(fakeSocket, rdmaHandle_);
    ChannelStatus status = impl->GetStatus();
    EXPECT_EQ(status, ChannelStatus::READY);
    EXPECT_EQ(impl->rdmaStatus_, HostCpuUboeChannel::RdmaStatus::CONN_OK);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetStatus_JettyImportedFallThrough_Expect_READY)
{
    MOCKER_CPP(&hcomm::SocketMgr::PutSocket).stubs().will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaStatus_ = HostCpuUboeChannel::RdmaStatus::JETTY_IMPORTED;
    ChannelStatus innerStatus;
    HcclResult ret = impl->GetStatus(innerStatus);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(innerStatus, ChannelStatus::READY);
    EXPECT_EQ(impl->rdmaStatus_, HostCpuUboeChannel::RdmaStatus::CONN_OK);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_CreateJetty_NullConnection_Expect_HCCL_E_PTR)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->connection_ = nullptr;
    EXPECT_EQ(impl->CreateJetty(), HCCL_E_PTR);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_ImportJetty_Fail_Expect_Error)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->connection_ = std::make_unique<HostCpuUboeConnection>(fakeSocket, rdmaHandle_);
    MOCKER_CPP(&HostCpuUboeConnection::ImportJetty).stubs().with(any()).will(returnValue(HCCL_E_INTERNAL));
    EXPECT_EQ(impl->ImportJetty(), HCCL_E_INTERNAL);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_ConnVecPack_NullConnection_Expect_HCCL_E_PTR)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->connection_ = nullptr;
    Hccl::BinaryStream binaryStream;
    EXPECT_EQ(impl->ConnVecPack(binaryStream), HCCL_E_PTR);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetLocalAndRemoteSeg_WriteEmptyBuffers_Expect_HCCL_E_INTERNAL)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    u64 localSeg = 0, remoteSeg = 0;
    void *dst = reinterpret_cast<void*>(0x2000);
    void *src = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->GetLocalAndRemoteSeg(URMA_OPC_WRITE, dst, src, 64, localSeg, remoteSeg), HCCL_E_INTERNAL);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetLocalAndRemoteSeg_ReadEmptyBuffers_Expect_HCCL_E_INTERNAL)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    u64 localSeg = 0, remoteSeg = 0;
    void *dst = reinterpret_cast<void*>(0x2000);
    void *src = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->GetLocalAndRemoteSeg(URMA_OPC_READ, dst, src, 64, localSeg, remoteSeg), HCCL_E_INTERNAL);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_GetLocalAndRemoteSeg_InvalidOpcode_Expect_HCCL_E_INTERNAL)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    u64 localSeg = 0, remoteSeg = 0;
    void *dst = reinterpret_cast<void*>(0x2000);
    void *src = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->GetLocalAndRemoteSeg(URMA_OPC_SEND, dst, src, 64, localSeg, remoteSeg), HCCL_E_INTERNAL);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Read_Expect_HCCL_SUCCESS)
{
    MOCKER(HrtUrmaPostJettySendWr).stubs().will(returnValue(HCCL_SUCCESS));
    u64 localSeg = 0x1000;
    u64 remoteSeg = 0x3000;
    MOCKER_CPP(&HostCpuUboeChannel::GetLocSeg).stubs().with(any(), any(), outBound(localSeg)).will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HostCpuUboeChannel::GetRemoteSeg).stubs().with(any(), any(), outBound(remoteSeg)).will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaHandle_ = rdmaHandle_;
    impl->connection_ = std::make_unique<HostCpuUboeConnection>(fakeSocket, rdmaHandle_);
    impl->rdmaStatus_ = HostCpuUboeChannel::RdmaStatus::CONN_OK;
    impl->channelStatus_ = ChannelStatus::READY;
    void *dst = reinterpret_cast<void*>(0x2000);
    void *src = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->Read(dst, src, 64), HCCL_SUCCESS);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Write_Expect_HCCL_SUCCESS)
{
    MOCKER(HrtUrmaPostJettySendWr).stubs().will(returnValue(HCCL_SUCCESS));
    u64 localSeg = 0x1000;
    u64 remoteSeg = 0x3000;
    MOCKER_CPP(&HostCpuUboeChannel::GetLocSeg).stubs().with(any(), any(), outBound(localSeg)).will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HostCpuUboeChannel::GetRemoteSeg).stubs().with(any(), any(), outBound(remoteSeg)).will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaHandle_ = rdmaHandle_;
    impl->connection_ = std::make_unique<HostCpuUboeConnection>(fakeSocket, rdmaHandle_);
    impl->rdmaStatus_ = HostCpuUboeChannel::RdmaStatus::CONN_OK;
    impl->channelStatus_ = ChannelStatus::READY;
    void *dst = reinterpret_cast<void*>(0x2000);
    void *src = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->Write(dst, src, 64), HCCL_SUCCESS);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_ChannelFence_NoWqe_Expect_HCCL_SUCCESS)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaHandle_ = rdmaHandle_;
    impl->connection_ = std::make_unique<HostCpuUboeConnection>(fakeSocket, rdmaHandle_);
    impl->wqeNum_.store(0);
    EXPECT_EQ(impl->ChannelFence(), HCCL_SUCCESS);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_ChannelFence_WithWqe_Expect_HCCL_SUCCESS)
{
    MOCKER(HrtUrmaPollJfc).stubs().will(returnValue(1));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaHandle_ = rdmaHandle_;
    impl->connection_ = std::make_unique<HostCpuUboeConnection>(fakeSocket, rdmaHandle_);
    impl->wqeNum_.store(1);
    EXPECT_EQ(impl->ChannelFence(), HCCL_SUCCESS);
    EXPECT_EQ(impl->wqeNum_.load(), 0);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_ChannelFence_PollFail_Expect_HCCL_E_NETWORK)
{
    MOCKER(HrtUrmaPollJfc).stubs().will(returnValue(-1));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaHandle_ = rdmaHandle_;
    impl->connection_ = std::make_unique<HostCpuUboeConnection>(fakeSocket, rdmaHandle_);
    impl->wqeNum_.store(1);
    EXPECT_EQ(impl->ChannelFence(), HCCL_E_NETWORK);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Read_Then_ChannelFence_Expect_HCCL_SUCCESS)
{
    MOCKER(HrtUrmaPostJettySendWr).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HrtUrmaPollJfc).stubs().will(returnValue(1));
    u64 localSeg = 0x1000;
    u64 remoteSeg = 0x3000;
    MOCKER_CPP(&HostCpuUboeChannel::GetLocSeg).stubs().with(any(), any(), outBound(localSeg)).will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HostCpuUboeChannel::GetRemoteSeg).stubs().with(any(), any(), outBound(remoteSeg)).will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaHandle_ = rdmaHandle_;
    impl->connection_ = std::make_unique<HostCpuUboeConnection>(fakeSocket, rdmaHandle_);
    impl->rdmaStatus_ = HostCpuUboeChannel::RdmaStatus::CONN_OK;
    impl->channelStatus_ = ChannelStatus::READY;
    void *dst = reinterpret_cast<void*>(0x2000);
    void *src = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->Read(dst, src, 64), HCCL_SUCCESS);
    EXPECT_EQ(impl->ChannelFence(), HCCL_SUCCESS);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Write_Then_ChannelFence_Expect_HCCL_SUCCESS)
{
    MOCKER(HrtUrmaPostJettySendWr).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HrtUrmaPollJfc).stubs().will(returnValue(1));
    u64 localSeg = 0x1000;
    u64 remoteSeg = 0x3000;
    MOCKER_CPP(&HostCpuUboeChannel::GetLocSeg).stubs().with(any(), any(), outBound(localSeg)).will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HostCpuUboeChannel::GetRemoteSeg).stubs().with(any(), any(), outBound(remoteSeg)).will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaHandle_ = rdmaHandle_;
    impl->connection_ = std::make_unique<HostCpuUboeConnection>(fakeSocket, rdmaHandle_);
    impl->rdmaStatus_ = HostCpuUboeChannel::RdmaStatus::CONN_OK;
    impl->channelStatus_ = ChannelStatus::READY;
    void *dst = reinterpret_cast<void*>(0x2000);
    void *src = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->Write(dst, src, 64), HCCL_SUCCESS);
    EXPECT_EQ(impl->ChannelFence(), HCCL_SUCCESS);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_UrmaPostJettySendWr_EmptyBuffers_Expect_HCCL_E_INTERNAL)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaHandle_ = rdmaHandle_;
    void *dst = reinterpret_cast<void*>(0x2000);
    void *src = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->UrmaPostJettySendWr(URMA_OPC_WRITE, dst, src, 64), HCCL_E_INTERNAL);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_UrmaPostJettySendWr_ZeroLen_Expect_HCCL_E_PARA)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaHandle_ = rdmaHandle_;
    void *dst = reinterpret_cast<void*>(0x2000);
    void *src = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->UrmaPostJettySendWr(URMA_OPC_WRITE, dst, src, 0), HCCL_E_PARA);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Write_WithEmptyBuffers_Expect_HCCL_E_INTERNAL)
{
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->rdmaHandle_ = rdmaHandle_;
    void *dst = reinterpret_cast<void*>(0x2000);
    void *src = reinterpret_cast<void*>(0x1000);
    EXPECT_EQ(impl->Write(dst, src, 64), HCCL_E_INTERNAL);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_BuildSocket_SocketAlreadyExists_Expect_HCCL_SUCCESS)
{
    MOCKER_CPP(&hcomm::SocketMgr::PutSocket).stubs().will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    impl->socket_ = fakeSocket;
    EXPECT_EQ(impl->BuildSocket(), HCCL_SUCCESS);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_StartListen_PortZero_Expect_UsesDefaultPort)
{
    channelDesc.port = 0;
    MOCKER(HcommEndpointStartListen).stubs().will(returnValue(static_cast<HcommResult>(HCCL_SUCCESS)));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->StartListen(), HCCL_SUCCESS);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_StartListen_ExplicitPort_Expect_Success)
{
    channelDesc.port = 60001;
    MOCKER(HcommEndpointStartListen).stubs().will(returnValue(static_cast<HcommResult>(HCCL_SUCCESS)));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->StartListen(), HCCL_SUCCESS);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_StartListen_Fail_Expect_ErrorPropagation)
{
    channelDesc.port = 60001;
    MOCKER(HcommEndpointStartListen).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_NETWORK)));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->StartListen(), HCCL_E_NETWORK);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_ParseInputParam_ValidEndpoint_Expect_RdmaHandleSet)
{
    MOCKER_CPP(&hcomm::SocketMgr::PutSocket).stubs().will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->ParseInputParam(), HCCL_SUCCESS);
    EXPECT_NE(impl->rdmaHandle_, nullptr);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_ParseInputParam_ExtractsSocket_Expect_SocketSet)
{
    MOCKER_CPP(&hcomm::SocketMgr::PutSocket).stubs().will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->ParseInputParam(), HCCL_SUCCESS);
    EXPECT_EQ(impl->socket_, reinterpret_cast<Hccl::Socket*>(channelDesc.socket));
}

TEST_F(HostCpuUboeChannelTest, Ut_When_ParseInputParam_ExtractsRemoteEp_Expect_RemoteEpSet)
{
    MOCKER_CPP(&hcomm::SocketMgr::PutSocket).stubs().will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_EQ(impl->ParseInputParam(), HCCL_SUCCESS);
    EXPECT_EQ(impl->remoteEpDesc_.protocol, channelDesc.remoteEndpoint.protocol);
}

TEST_F(HostCpuUboeChannelTest, Ut_When_Init_ClientRole_SkipsStartListen_Expect_NoListen)
{
    channelDesc.role = HCOMM_SOCKET_ROLE_CLIENT;
    MOCKER_CPP(&HostCpuUboeConnection::Init).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&hcomm::SocketMgr::PutSocket).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcommMemGetAllMemHandles).stubs().will(returnValue(static_cast<HcommResult>(HCCL_SUCCESS)));
    MOCKER_CPP(&DlUrmaFunction::DlUrmaFunctionInit).stubs().will(returnValue(HCCL_SUCCESS));
    auto impl = std::make_unique<HostCpuUboeChannel>(endpointHandle, channelDesc);
    EXPECT_NO_THROW(impl->Init());
}
