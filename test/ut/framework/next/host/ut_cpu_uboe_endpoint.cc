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

void SetupMultiPortEndpointDesc(EndpointDesc &endpointDesc, uint8_t portNum)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_MULTI_PORT;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_HOST;
    endpointDesc.commAddr.portsAddr.portNum = portNum;
    endpointDesc.commAddr.portsAddr.family = AF_INET;
    for (uint8_t i = 0; i < portNum && i < HCOMM_NIC_PORT_MAX_NUM; ++i) {
        for (uint8_t j = 0; j < COMM_ADDR_EID_LEN; ++j) {
            endpointDesc.commAddr.portsAddr.eidList[i][j] = static_cast<uint8_t>(i + 1);
        }
    }
    struct in_addr linkAddr4;
    linkAddr4.s_addr = htonl(INADDR_LOOPBACK);
    endpointDesc.commAddr.portsAddr.linkAddr.addr = linkAddr4;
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
        SetupMultiPortEndpointDesc(endpointDesc, 1);
        rdmaHandle = (void *)0x1000000;

        MOCKER(hrtGetDevice).stubs().will(returnValue(HCCL_SUCCESS));
        MOCKER(hrtGetDevicePhyIdByIndex).stubs().with(any(), any()).will(returnValue(HCCL_SUCCESS));
        MOCKER(&Hccl::RdmaHandleManager::GetByAddr).stubs().will(returnValue(rdmaHandle));
        MOCKER(RaSocketSetWhiteListStatus).stubs().will(returnValue(0));
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        std::cout << "A Test case in CpuUboeEndpointTest TearDown" << std::endl;
    }

    EndpointDesc endpointDesc{};
    RdmaHandle rdmaHandle{nullptr};
};

TEST_F(CpuUboeEndpointTest, Ut_When_Normal_Init_With_SinglePort_Expect_HCCL_SUCCESS)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Normal_Init_With_DualPort_Expect_HCCL_SUCCESS)
{
    SetupMultiPortEndpointDesc(endpointDesc, 2);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Init_LocTypeNotHost_Expect_HCCL_E_NOT_SUPPORT)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_MULTI_PORT;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_DEVICE;
    endpointDesc.commAddr.portsAddr.portNum = 1;
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_E_NOT_SUPPORT);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Init_PortNumZero_Expect_HCCL_E_PARA)
{
    SetupMultiPortEndpointDesc(endpointDesc, 0);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_E_PARA);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Init_PortNumExceedMax_Expect_HCCL_E_PARA)
{
    SetupMultiPortEndpointDesc(endpointDesc, static_cast<uint8_t>(HCOMM_NIC_PORT_MAX_NUM + 1));
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_E_PARA);
}

TEST_F(CpuUboeEndpointTest, Ut_When_Init_AddrTypeNotMultiPort_Expect_HCCL_E_NOT_SUPPORT)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_IP_V4;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_HOST;
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_E_NOT_SUPPORT);
}

TEST_F(CpuUboeEndpointTest, Ut_When_ServerSocketListen_Normal_Expect_HCCL_SUCCESS)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStartListen).stubs().will(returnValue(HCCL_SUCCESS));
    EXPECT_EQ(endpoint->ServerSocketListen(60001), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_ServerSocketStopListen_Normal_Expect_HCCL_SUCCESS)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    MOCKER_CPP(&hcomm::ServerSocketManager::ServerSocketStopListen).stubs().will(returnValue(HCCL_SUCCESS));
    EXPECT_EQ(endpoint->ServerSocketStopListen(60001), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_ServerSocketGetListenPort_Expect_HCCL_E_NOT_SUPPORT)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);
    uint32_t port = 0;
    EXPECT_EQ(endpoint->ServerSocketGetListenPort(&port), HCCL_E_NOT_SUPPORT);
}

TEST_F(CpuUboeEndpointTest, Ut_When_RegisterMemory_Normal_Expect_HCCL_SUCCESS)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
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
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);

    endpoint->regedMemMgr_ = std::make_shared<FakeRegedMemMgrForEndpointUt>();
    void *memHandle = (void *)0x12345678;
    EXPECT_EQ(endpoint->UnregisterMemory(memHandle), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_MemoryExport_Normal_Expect_HCCL_SUCCESS)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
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
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);

    endpoint->regedMemMgr_ = std::make_shared<FakeRegedMemMgrForEndpointUt>();
    uint8_t memDescBuf[32] = {0};
    HcommMem outMem{};
    EXPECT_EQ(endpoint->MemoryImport(memDescBuf, sizeof(memDescBuf), &outMem), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_MemoryUnimport_Normal_Expect_HCCL_SUCCESS)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);

    endpoint->regedMemMgr_ = std::make_shared<FakeRegedMemMgrForEndpointUt>();
    uint8_t memDescBuf[32] = {0};
    EXPECT_EQ(endpoint->MemoryUnimport(memDescBuf, sizeof(memDescBuf)), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetAllMemHandles_Normal_Expect_HCCL_SUCCESS)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->Init(), HCCL_SUCCESS);

    endpoint->regedMemMgr_ = std::make_shared<FakeRegedMemMgrForEndpointUt>();
    void *memHandles = nullptr;
    uint32_t memHandleNum = 0;
    EXPECT_EQ(endpoint->GetAllMemHandles(&memHandles, &memHandleNum), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_RegisterMemory_RegedMemMgrNull_Expect_HCCL_E_PTR)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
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
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    endpoint->regedMemMgr_ = nullptr;
    void *memHandle = (void *)0x12345678;
    EXPECT_EQ(endpoint->UnregisterMemory(memHandle), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_MemoryExport_RegedMemMgrNull_Expect_HCCL_E_PTR)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    endpoint->regedMemMgr_ = nullptr;
    void *memHandle = (void *)0x12345678;
    void *memDesc = nullptr;
    uint32_t memDescLen = 0;
    EXPECT_EQ(endpoint->MemoryExport(memHandle, &memDesc, &memDescLen), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_MemoryImport_RegedMemMgrNull_Expect_HCCL_E_PTR)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    endpoint->regedMemMgr_ = nullptr;
    uint8_t memDescBuf[32] = {0};
    HcommMem outMem{};
    EXPECT_EQ(endpoint->MemoryImport(memDescBuf, sizeof(memDescBuf), &outMem), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_MemoryUnimport_RegedMemMgrNull_Expect_HCCL_E_PTR)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    endpoint->regedMemMgr_ = nullptr;
    uint8_t memDescBuf[32] = {0};
    EXPECT_EQ(endpoint->MemoryUnimport(memDescBuf, sizeof(memDescBuf)), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetAllMemHandles_RegedMemMgrNull_Expect_HCCL_E_PTR)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    endpoint->regedMemMgr_ = nullptr;
    void *memHandles = nullptr;
    uint32_t memHandleNum = 0;
    EXPECT_EQ(endpoint->GetAllMemHandles(&memHandles, &memHandleNum), HCCL_E_PTR);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetPortNumFromEndpointDesc_NotMultiPort_Expect_1)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_IP_V4;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_HOST;
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->GetPortNumFromEndpointDesc(), 1);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetPortNumFromEndpointDesc_MultiPort1_Expect_1)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->GetPortNumFromEndpointDesc(), 1);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetPortNumFromEndpointDesc_MultiPort2_Expect_2)
{
    SetupMultiPortEndpointDesc(endpointDesc, 2);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->GetPortNumFromEndpointDesc(), 2);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetPortNumFromEndpointDesc_PortNumZero_Expect_0)
{
    SetupMultiPortEndpointDesc(endpointDesc, 0);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->GetPortNumFromEndpointDesc(), 0);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetPortNumFromEndpointDesc_PortNumExceedMax_Expect_0)
{
    SetupMultiPortEndpointDesc(endpointDesc, static_cast<uint8_t>(HCOMM_NIC_PORT_MAX_NUM + 1));
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    EXPECT_EQ(endpoint->GetPortNumFromEndpointDesc(), 0);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetPortAddressByPortIdx_NotMultiPort_Expect_HCCL_E_NOT_SUPPORT)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_IP_V4;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_HOST;
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    Hccl::IpAddress ipAddr{};
    EXPECT_EQ(endpoint->GetPortAddressByPortIdx(0, ipAddr), HCCL_E_NOT_SUPPORT);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetPortAddressByPortIdx_IdxOutOfRange_Expect_HCCL_E_PARA)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    Hccl::IpAddress ipAddr{};
    EXPECT_EQ(endpoint->GetPortAddressByPortIdx(1, ipAddr), HCCL_E_PARA);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetPortAddressByPortIdx_NormalIdx_Expect_HCCL_SUCCESS)
{
    SetupMultiPortEndpointDesc(endpointDesc, 2);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    Hccl::IpAddress ipAddr{};
    EXPECT_EQ(endpoint->GetPortAddressByPortIdx(0, ipAddr), HCCL_SUCCESS);
    EXPECT_EQ(endpoint->GetPortAddressByPortIdx(1, ipAddr), HCCL_SUCCESS);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetPortAddressByPortIdx_PortNumZero_Expect_HCCL_E_PARA)
{
    SetupMultiPortEndpointDesc(endpointDesc, 0);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    Hccl::IpAddress ipAddr{};
    EXPECT_EQ(endpoint->GetPortAddressByPortIdx(0, ipAddr), HCCL_E_PARA);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetLinkAddress_NotMultiPort_Expect_HCCL_E_NOT_SUPPORT)
{
    endpointDesc.protocol = COMM_PROTOCOL_UBOE;
    endpointDesc.commAddr.type = COMM_ADDR_TYPE_IP_V4;
    endpointDesc.loc.locType = ENDPOINT_LOC_TYPE_HOST;
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    Hccl::IpAddress ipAddr{};
    EXPECT_EQ(endpoint->GetLinkAddress(ipAddr), HCCL_E_NOT_SUPPORT);
}

TEST_F(CpuUboeEndpointTest, Ut_When_GetLinkAddress_Normal_Expect_HCCL_SUCCESS)
{
    SetupMultiPortEndpointDesc(endpointDesc, 1);
    auto endpoint = std::make_unique<CpuUboeEndpoint>(endpointDesc);
    Hccl::IpAddress ipAddr{};
    EXPECT_EQ(endpoint->GetLinkAddress(ipAddr), HCCL_SUCCESS);
}
