#include "gtest/gtest.h"
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>
#include "cpu_uboe_endpoint.h"
#include "hcomm_res.h"
#include "hcomm_c_adpt.h"
#include "rdma_handle_manager.h"
#include "ip_address.h"
#include "hccp.h"
#include "buffer.h"
#include "endpoint.h"
#include "urma_mem.h"
#include "adapter_rts_common.h"
#include "server_socket_manager.h"
#include "hccp_peer_manager.h"
#include "orion_adpt_utils.h"

#define private public
using namespace hcomm;

namespace {
class FakeRegedMemMgrForEndpointUt : public RegedMemMgr {
public:
    HcclResult RegisterMemory(HcommMem, const char *, void **memHandle) override
    {
        *memHandle = reinterpret_cast<void *>(0x42ULL);
        return HCCL_SUCCESS;
    }
    HcclResult UnregisterMemory(void *) override
    {
        return HCCL_SUCCESS;
    }
    HcclResult MemoryExport(const EndpointDesc, void *, void **, uint32_t *) override
    {
        return HCCL_SUCCESS;
    }
    HcclResult MemoryImport(const void *, uint32_t, HcommMem *) override
    {
        return HCCL_SUCCESS;
    }
    HcclResult MemoryUnimport(const void *, uint32_t) override
    {
        return HCCL_SUCCESS;
    }
    HcclResult GetAllMemHandles(void **, uint32_t *) override
    {
        return HCCL_SUCCESS;
    }
};

void SetupIpv4EndpointDesc(EndpointDesc &endpointDesc)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_IP_V4;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_HOST;
    struct in_addr addr4;
    addr4.s_addr = htonl(INADDR_LOOPBACK);
    endpointDesc.commAddr.addr = addr4;
}

void SetupIpv6EndpointDesc(EndpointDesc &endpointDesc)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_IP_V6;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_HOST;
    struct in6_addr addr6 = IN6ADDR_LOOPBACK_INIT;
    endpointDesc.commAddr.addr6 = addr6;
}
} // namespace

class CpuUboeEndpointTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "CpuUboeEndpointTest tests set up." << std::endl;
    }

    static void TearDownTestCase()
    {
        std::cout << "CpuUboeEndpointTest tests tear down." << std::endl;
    }

    virtual void SetUp()
    {
        std::cout << "A Test case in CpuUboeEndpointTest SetUP" << std::endl;
        rdmaHandle = (void *)0x1000000;

        MOCKER(hrtGetDevice).defaults().will(returnValue(HCCL_SUCCESS));
        MOCKER(hrtGetDevicePhyIdByIndex).defaults().with(any(), any()).will(returnValue(HCCL_SUCCESS));
        MOCKER(&Hccl::RdmaHandleManager::GetByAddr).defaults().will(returnValue(rdmaHandle));
        MOCKER(RaSocketSetWhiteListStatus).defaults().will(returnValue(0));
        MOCKER(&Hccl::HccpPeerManager::Init).defaults().will(returnValue(HCCL_SUCCESS));
        MOCKER(&Hccl::RdmaHandleManager::GetEidByHostIpAddr).defaults().will(returnValue(HCCL_SUCCESS));
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        std::cout << "A Test case in CpuUboeEndpointTest TearDown" << std::endl;
    }

    EndpointDesc endpointDesc{};
    RdmaHandle rdmaHandle{nullptr};
};

TEST_F(CpuUboeEndpointTest, Ut_When_Init_WithIpv4_Expect_HCCL_SUCCESS)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Init_WithIpv6_Expect_HCCL_SUCCESS)
{
    SetupIpv6EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Init_LocTypeNotHost_Expect_HCCL_E_NOT_SUPPORT)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_IP_V4;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_DEVICE;
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_E_NOT_SUPPORT);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Init_AddrTypeNotSupported_Expect_HCCL_E_NOT_SUPPORT)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_ID;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_HOST;
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_E_NOT_SUPPORT);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Init_AddrTypeEid_Expect_HCCL_E_NOT_SUPPORT)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_EID;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_HOST;
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_E_NOT_SUPPORT);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Init_GetEidByHostIpAddrSuccess_Expect_HCCL_SUCCESS)
{
    SetupIpv4EndpointDesc(endpointDesc);
    MOCKER(&Hccl::RdmaHandleManager::GetEidByHostIpAddr).stubs().will(returnValue(HCCL_SUCCESS));
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Init_GetEidByHostIpAddrFail_QueryNetDevFail_Expect_Error)
{
    SetupIpv4EndpointDesc(endpointDesc);
    MOCKER(&Hccl::RdmaHandleManager::GetEidByHostIpAddr).stubs().will(returnValue(HCCL_E_NOT_FOUND));
    MOCKER_CPP(&CpuUboeEndpoint::QueryNetDevNameByCommAddr).stubs().will(returnValue(HCCL_E_INTERNAL));
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_NE(endpoint->Init(), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Init_RdmaHandleNull_Expect_HCCL_E_PTR)
{
    SetupIpv4EndpointDesc(endpointDesc);
    RdmaHandle rdmaHandle{nullptr};
    MOCKER(&Hccl::RdmaHandleManager::GetByAddr).stubs().will(returnValue(rdmaHandle));
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_ServerSocketListen_Normal_Expect_HCCL_SUCCESS)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStartListen).stubs().will(returnValue(HCCL_SUCCESS));
    EXPECT_EQ(endpoint->ServerSocketListen(60001), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_ServerSocketStopListen_Normal_Expect_HCCL_SUCCESS)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStopListen).stubs().will(returnValue(HCCL_SUCCESS));
    EXPECT_EQ(endpoint->ServerSocketStopListen(60001), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_ServerSocketGetListenPort_FirstTime_Expect_HCCL_SUCCESS)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    uint32_t requestPort = 50000;
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStartListen)
        .stubs()
        .with(any(), any(), any(), outBoundP(&requestPort))
        .will(returnValue(HCCL_SUCCESS));
    uint32_t port = 0;
    EXPECT_EQ(endpoint->ServerSocketGetListenPort(&port), HCCL_SUCCESS);
    EXPECT_EQ(port, requestPort);
}

TEST_F(CpuUboeEndpointTest, Ut_When_ServerSocketGetListenPort_AlreadyListening_Expect_SamePort)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    uint32_t requestPort = 50000;
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStartListen)
        .stubs()
        .with(any(), any(), any(), outBoundP(&requestPort))
        .will(returnValue(HCCL_SUCCESS));
    uint32_t port1 = 0;
    EXPECT_EQ(endpoint->ServerSocketGetListenPort(&port1), HCCL_SUCCESS);
    EXPECT_EQ(port1, requestPort);
    uint32_t port2 = 0;
    EXPECT_EQ(endpoint->ServerSocketGetListenPort(&port2), HCCL_SUCCESS);
    EXPECT_EQ(port2, requestPort);
}

TEST_F(CpuUboeEndpointTest, Ut_When_ServerSocketGetListenPort_InvalidPort_Expect_HCCL_E_NETWORK)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    uint32_t requestPort = 0;
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStartListen)
        .stubs()
        .with(any(), any(), any(), outBoundP(&requestPort))
        .will(returnValue(HCCL_SUCCESS));
    uint32_t port = 0;
    EXPECT_EQ(endpoint->ServerSocketGetListenPort(&port), HCCL_E_NETWORK);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Destructor_WithDynamicPort_Expect_StopListen)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    uint32_t requestPort = 50000;
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStartListen)
        .stubs()
        .with(any(), any(), any(), outBoundP(&requestPort))
        .will(returnValue(HCCL_SUCCESS));
    uint32_t port = 0;
    EXPECT_EQ(endpoint->ServerSocketGetListenPort(&port), HCCL_SUCCESS);
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStopListen).stubs().will(returnValue(HCCL_SUCCESS));
    endpoint.reset();
}

TEST_F(CpuUboeEndpointTest, Ut_When_QueryNetDevNameByCommAddr_UnsupportedType_Expect_HCCL_E_NOT_SUPPORT)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_ID;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_HOST;
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_E_NOT_SUPPORT);
}

TEST_F(CpuUboeEndpointTest, Ut_When_RegisterMemory_Normal_Expect_HCCL_SUCCESS)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);

    endpoint->regedMemMgr_ = std::make_shared<FakeRegedMemMgrForEndpointUt>();
    HcommMem mem;
    mem.type = COMM_MEM_TYPE_HOST;
    mem.addr = reinterpret_cast<void *>(0x1000U);
    mem.size = 10;
    void *memHandle = nullptr;
    EXPECT_EQ(endpoint->RegisterMemory(mem, "test", &memHandle), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_UnregisterMemory_Normal_Expect_HCCL_SUCCESS)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);

    endpoint->regedMemMgr_ = std::make_shared<FakeRegedMemMgrForEndpointUt>();
    void *memHandle = (void *)0x12345678;
    EXPECT_EQ(endpoint->UnregisterMemory(memHandle), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_MemoryExport_Normal_Expect_HCCL_SUCCESS)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);

    endpoint->regedMemMgr_ = std::make_shared<FakeRegedMemMgrForEndpointUt>();
    void *memHandle = (void *)0x12345678;
    void *memDesc = nullptr;
    uint32_t memDescLen = 0;
    EXPECT_EQ(endpoint->MemoryExport(memHandle, &memDesc, &memDescLen), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_MemoryImport_Normal_Expect_HCCL_SUCCESS)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);

    endpoint->regedMemMgr_ = std::make_shared<FakeRegedMemMgrForEndpointUt>();
    uint8_t memDescBuf[32] = {0};
    HcommMem outMem{};
    EXPECT_EQ(endpoint->MemoryImport(memDescBuf, sizeof(memDescBuf), &outMem), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_MemoryUnimport_Normal_Expect_HCCL_SUCCESS)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);

    endpoint->regedMemMgr_ = std::make_shared<FakeRegedMemMgrForEndpointUt>();
    uint8_t memDescBuf[32] = {0};
    EXPECT_EQ(endpoint->MemoryUnimport(memDescBuf, sizeof(memDescBuf)), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetAllMemHandles_Normal_Expect_HCCL_SUCCESS)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);

    endpoint->regedMemMgr_ = std::make_shared<FakeRegedMemMgrForEndpointUt>();
    void *memHandles = nullptr;
    uint32_t memHandleNum = 0;
    EXPECT_EQ(endpoint->GetAllMemHandles(&memHandles, &memHandleNum), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_RegisterMemory_RegedMemMgrNull_Expect_HCCL_E_PTR)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    endpoint->regedMemMgr_ = nullptr;
    HcommMem mem;
    mem.type = COMM_MEM_TYPE_HOST;
    mem.addr = reinterpret_cast<void *>(0x1000U);
    mem.size = 10;
    void *memHandle = nullptr;
    EXPECT_EQ(endpoint->RegisterMemory(mem, "test", &memHandle), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_UnregisterMemory_RegedMemMgrNull_Expect_HCCL_E_PTR)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    endpoint->regedMemMgr_ = nullptr;
    void *memHandle = (void *)0x12345678;
    EXPECT_EQ(endpoint->UnregisterMemory(memHandle), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_MemoryExport_RegedMemMgrNull_Expect_HCCL_E_PTR)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    endpoint->regedMemMgr_ = nullptr;
    void *memHandle = (void *)0x12345678;
    void *memDesc = nullptr;
    uint32_t memDescLen = 0;
    EXPECT_EQ(endpoint->MemoryExport(memHandle, &memDesc, &memDescLen), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_MemoryImport_RegedMemMgrNull_Expect_HCCL_E_PTR)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    endpoint->regedMemMgr_ = nullptr;
    uint8_t memDescBuf[32] = {0};
    HcommMem outMem{};
    EXPECT_EQ(endpoint->MemoryImport(memDescBuf, sizeof(memDescBuf), &outMem), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_MemoryUnimport_RegedMemMgrNull_Expect_HCCL_E_PTR)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    endpoint->regedMemMgr_ = nullptr;
    uint8_t memDescBuf[32] = {0};
    EXPECT_EQ(endpoint->MemoryUnimport(memDescBuf, sizeof(memDescBuf)), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetAllMemHandles_RegedMemMgrNull_Expect_HCCL_E_PTR)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    endpoint->regedMemMgr_ = nullptr;
    void *memHandles = nullptr;
    uint32_t memHandleNum = 0;
    EXPECT_EQ(endpoint->GetAllMemHandles(&memHandles, &memHandleNum), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_ServerSocketListen_Fail_Expect_Error)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStartListen).stubs().will(returnValue(HCCL_E_INTERNAL));
    EXPECT_EQ(endpoint->ServerSocketListen(60001), HCCL_E_INTERNAL);
}

TEST_F(CpuUboeEndpointTest, Ut_When_ServerSocketStopListen_Fail_Expect_Error)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStopListen).stubs().will(returnValue(HCCL_E_INTERNAL));
    EXPECT_EQ(endpoint->ServerSocketStopListen(60001), HCCL_E_INTERNAL);
}

TEST_F(CpuUboeEndpointTest, Ut_When_ServerSocketGetListenPort_StartListenFail_Expect_Error)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStartListen).stubs().will(returnValue(HCCL_E_INTERNAL));
    uint32_t port = 0;
    EXPECT_EQ(endpoint->ServerSocketGetListenPort(&port), HCCL_E_INTERNAL);
}

TEST_F(CpuUboeEndpointTest, Ut_When_DynamicPort_InvalidPort_Expect_HCCL_E_NETWORK)
{
    SetupIpv4EndpointDesc(endpointDesc);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    uint32_t requestPort = Hccl::HCCL_INVALID_PORT;
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStartListen)
        .stubs()
        .with(any(), any(), any(), outBoundP(&requestPort))
        .will(returnValue(HCCL_SUCCESS));
    uint32_t port = 0;
    EXPECT_EQ(endpoint->ServerSocketGetListenPort(&port), HCCL_E_NETWORK);
}
