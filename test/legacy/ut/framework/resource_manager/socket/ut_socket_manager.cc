/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "gtest/gtest.h"
#include <mockcpp/mokc.h>
#include <mockcpp/mockcpp.hpp>
#define private public
#define protected public
#include "socket_manager.h"
#include "socket_handle_manager.h"
#include "communicator_impl.h"
#include "ranktable_stub_clos.h"
#include "preempt_port_manager.h"
#include "host_socket_handle_manager.h"
#include "phy_topo.h"
#undef protected
#undef private

using namespace Hccl;

class SocketManagerTest : public testing::Test {
protected:
    static void SetUpTestCase() {
        std::cout << "SocketManagerTest SetUP" << std::endl;
    }

    static void TearDownTestCase() {
        std::cout << "SocketManagerTest TearDown" << std::endl;
    }

    virtual void SetUp() {
        hccpSocketHandle = new int(0);
        MOCKER_CPP(&SocketHandleManager::Create)
            .stubs()
            .with(mockcpp::any(), mockcpp::any())
            .will(returnValue(hccpSocketHandle));
        MOCKER_CPP(&SocketHandleManager::Get)
            .stubs()
            .with(mockcpp::any(), mockcpp::any())
            .will(returnValue(hccpSocketHandle));
        MOCKER_CPP(&PreemptPortManager::ListenPreempt)
            .stubs()
            .will(ignoreReturnValue());
        SetLinks();

        std::cout << "A Test case in SocketManagerTest SetUP" << std::endl;
    }

    virtual void TearDown() {
        GlobalMockObject::verify();
        delete hccpSocketHandle;
        std::cout << "A Test case in SocketManagerTest TearDown" << std::endl;
    }

    IpAddress GetAnIpAddress(RankId rankId=1)
    {
        IpAddress ipAddress(StringFormat("%u.0.0.0", rankId));
        return ipAddress;
    }

    void SetLinks()
    {
        links.clear();
        for (u32 i = 0; i < 4; i++) {
            PortDeploymentType portDeploymentType = PortDeploymentType::DEV_NET;
            LinkProtocol linkProtocol = LinkProtocol::UB_CTP;
            RankId localRankId = 0;
            RankId remoteRankId = 3 - i;
            
            LinkData tmpLink(portDeploymentType, linkProtocol, localRankId, remoteRankId,
                GetAnIpAddress(localRankId), GetAnIpAddress(remoteRankId));
            links.push_back(tmpLink);
        }
    }

    void *hccpSocketHandle;
    IpAddress           localIp;
    IpAddress           remoteIp;
    vector<LinkData>    links;
    CommunicatorImpl impl;
    u32 localRank = 0;
    u32 devicePhyId = 0;
    u32 listenPort = 60001;
};


TEST_F(SocketManagerTest, batch_create_sockets_should_ok) {
    // Given
    MOCKER_CPP(&SocketManager::BatchAddWhiteList).stubs();
    
    // when

    // then
    SocketManager socketMgr(impl, localRank, devicePhyId, listenPort);
    socketMgr.BatchCreateSockets(links);
    auto &serverSocketMap = SocketManager::GetServerSocketMap();
    for (const auto& sock: serverSocketMap) {
        EXPECT_EQ(sock.second->socketStatus, SocketStatus::LISTENING);
    }

    for (const auto& sock: socketMgr.connectedSocketMap) {
        if (sock.first.role == SocketRole::CLIENT) {
            EXPECT_EQ(sock.second->socketStatus, SocketStatus::CONNECT_STARTING);
        }
        std::cout << sock.first.remoteRank << " " << sock.second->socketStatus << std::endl;
    }
}


TEST_F(SocketManagerTest, batch_server_listen_async_conect_sockets_should_ok) {
    MOCKER_CPP(&SocketManager::BatchAddWhiteList).stubs();
    SocketManager socketMgr(localRank, devicePhyId, devicePhyId, "tmp");
 	auto link = links[0];
    Hccl::SocketConfig socketConfig(link.GetRemoteRankId(), link, "test");
    socketMgr.ServerListen(socketConfig);
    auto &serverSocketMap = SocketManager::GetServerSocketMap();
    for (const auto& sock: serverSocketMap) {
        EXPECT_EQ(sock.second->socketStatus, SocketStatus::LISTENING);
    }
    socketMgr.ConnectSockets(socketConfig);
    for (const auto& sock: socketMgr.connectedSocketMap) {
        if (sock.first.role == SocketRole::CLIENT) {
            EXPECT_EQ(sock.second->socketStatus, SocketStatus::CONNECT_STARTING);
        }
        std::cout << sock.first.remoteRank << " " << sock.second->socketStatus << std::endl;
    }
}

TEST_F(SocketManagerTest, test_ServerDeInit_and_GetServerListenSocket) {
    MOCKER_CPP(&SocketManager::BatchAddWhiteList).stubs();
    SocketManager socketMgr(impl, localRank, devicePhyId, listenPort);
    socketMgr.BatchCreateSockets(links);
    for(auto& link : links){
        auto portData = link.GetLocalPort();
        socketMgr.ServerDeInit(portData);
        socketMgr.GetServerListenSocket(portData);
    }
}

TEST_F(SocketManagerTest, Ut_ServerInitAll_Skip_Init_When_Env_not_Config) {
    EnvHostNicConfig envConfig;
    EnvHostNicConfig &fakeEnvConfig = envConfig;
    fakeEnvConfig.hcclDeviceSocketPortRange = CfgField<std::vector<SocketPortRange>>{"HCCL_NPU_SOCKET_PORT_RANGE", {}, 
        [] (const std::string &s) -> std::vector<SocketPortRange> { return CastSocketPortRange(s, "HCCL_NPU_SOCKET_PORT_RANGE"); }};
    fakeEnvConfig.hcclDeviceSocketPortRange.isParsed = true;
    MOCKER_CPP(&EnvConfig::GetHostNicConfig).stubs().will(returnValue(fakeEnvConfig));
    NewRankInfo rankInfo;
    EXPECT_NO_THROW(SocketManager::ServerInitAll(rankInfo));
}

TEST_F(SocketManagerTest, Ut_ServerInitAll_Skip_Init_When_Env_Config) {
    EnvHostNicConfig envConfig;
    EnvHostNicConfig &fakeEnvConfig = envConfig;
    fakeEnvConfig.hcclDeviceSocketPortRange = CfgField<std::vector<SocketPortRange>>{"HCCL_NPU_SOCKET_PORT_RANGE", {{16666, 18888}}, 
        [] (const std::string &s) -> std::vector<SocketPortRange> { return CastSocketPortRange(s, "HCCL_NPU_SOCKET_PORT_RANGE"); }};
    fakeEnvConfig.hcclDeviceSocketPortRange.isParsed = true;
    MOCKER_CPP(&EnvConfig::GetHostNicConfig).stubs().will(returnValue(fakeEnvConfig));

    string topoFilePath{HCOMM_CODE_ROOT_DIR "/test/legacy/ut/framework/communicator/topo2pclos.json"};
    MOCKER_CPP(&CommunicatorImpl::GetTopoFilePath)
        .stubs()
        .will(returnValue(topoFilePath));
    MOCKER(HrtGetDevice)
        .stubs()
        .will(returnValue(0));
    RankGraphBuilder rankGraphBuilder;
    unique_ptr<RankGraph> graph = rankGraphBuilder.Build(RankTable2pClos, topoFilePath, 0);
    EXPECT_NE(nullptr, graph);
    NewRankInfo rankInfo = rankGraphBuilder.GetRankTableInfo()->ranks[0];
    EXPECT_NO_THROW(SocketManager::ServerInitAll(rankInfo));
}

TEST_F(SocketManagerTest, test_BatchCreateSockets_with_SocketConfig) {
    SocketManager socketMgr(localRank, devicePhyId, devicePhyId, "tmp");
    auto link = links[0];
    Hccl::SocketConfig socketConfig(link.GetRemoteRankId(), link, "test");
    socketMgr.BatchCreateSockets(socketConfig);
    socketMgr.GetConnectedSocket(socketConfig);
}

TEST_F(SocketManagerTest, Ut_HostListenPortDetect_EmptyRankLevelInfos_Expect_NoThrow)
{
    // Given: rankInfo with empty rankLevelInfos
    NewRankInfo rankInfo;
    rankInfo.rankId = 0;
    rankInfo.deviceId = 0;
    rankInfo.localId = 0;
    // rankLevelInfos is empty by default

    MOCKER(HrtGetDevice).stubs().will(returnValue(0));

    string topoFilePath{HCOMM_CODE_ROOT_DIR "/test/legacy/ut/framework/communicator/topohost.json"};
    MOCKER_CPP(&CommunicatorImpl::GetTopoFilePath)
        .stubs()
        .will(returnValue(topoFilePath));

    // When & Then: function should iterate zero times and return without error
    EXPECT_NO_THROW(SocketManager::HostListenPortDetect(rankInfo));
}

TEST_F(SocketManagerTest, Ut_HostListenPortDetect_NoTopoGraph_Expect_NoThrow)
{
    // Given: rankInfo with rankLevelInfos but PhyTopo has no graph built
    NewRankInfo rankInfo;
    rankInfo.rankId = 0;
    rankInfo.deviceId = 0;
    rankInfo.localId = 0;

    AddressInfo addrInfo;
    addrInfo.addr = IpAddress("192.168.1.1");
    addrInfo.socketPort_ = 0;
    RankLevelInfo levelInfo;
    levelInfo.netLayer = 0;
    levelInfo.rankAddrs.push_back(addrInfo);
    rankInfo.rankLevelInfos.push_back(levelInfo);

    MOCKER(HrtGetDevice).stubs().will(returnValue(0));

    string topoFilePath{HCOMM_CODE_ROOT_DIR "/test/legacy/ut/framework/communicator/topohost.json"};
    MOCKER_CPP(&CommunicatorImpl::GetTopoFilePath)
        .stubs()
        .will(returnValue(topoFilePath));

    // When: PhyTopo has no built graph, GetTopoGraph returns nullptr
    // Then: function should skip the nullptr graph, log debug, continue, and return without error
    EXPECT_NO_THROW(SocketManager::HostListenPortDetect(rankInfo));
    // hostPort should remain at default since no HOST link was processed
    EXPECT_EQ(rankInfo.hostPort, DEFAULT_VALUE_TCPPORT);
}

TEST_F(SocketManagerTest, Ut_HostListenPortDetect_MultipleRankLevelInfos_Expect_NoThrow)
{
    // Given: multiple rankLevelInfos, all with no topo graph
    NewRankInfo rankInfo;
    rankInfo.rankId = 0;
    rankInfo.deviceId = 0;
    rankInfo.localId = 0;

    for (u32 i = 0; i < 3; i++) {
        AddressInfo addrInfo;
        addrInfo.addr = IpAddress(StringFormat("192.168.%u.1", i + 1));
        addrInfo.socketPort_ = 0;
        RankLevelInfo levelInfo;
        levelInfo.netLayer = i;
        levelInfo.rankAddrs.push_back(addrInfo);
        rankInfo.rankLevelInfos.push_back(levelInfo);
    }

    MOCKER(HrtGetDevice).stubs().will(returnValue(0));

    string topoFilePath{HCOMM_CODE_ROOT_DIR "/test/legacy/ut/framework/communicator/topohost.json"};
    MOCKER_CPP(&CommunicatorImpl::GetTopoFilePath)
        .stubs()
        .will(returnValue(topoFilePath));

    // When & Then: iterate all level infos, all graphs nullptr, no throw
    EXPECT_NO_THROW(SocketManager::HostListenPortDetect(rankInfo));
    EXPECT_EQ(rankInfo.hostPort, DEFAULT_VALUE_TCPPORT);
}

TEST_F(SocketManagerTest, Ut_TearDown_HostSocketNull_Expect_EarlyReturn)
{
    // Given: hostSocket_ is nullptr (default state, no HostListenPortDetect called)

    // When & Then: TearDown should return immediately without any side effects
    EXPECT_NO_THROW(SocketManager::TearDown(0));
}

TEST_F(SocketManagerTest, Ut_HostListenPortDetect_TearDown_Sequence_Expect_NoThrow)
{
    // Given: full sequence HostListenPortDetect → TearDown with no HOST links
    NewRankInfo rankInfo;
    rankInfo.rankId = 0;
    rankInfo.deviceId = 0;
    rankInfo.localId = 0;
    AddressInfo addrInfo;
    addrInfo.addr = IpAddress("10.0.0.1");
    RankLevelInfo levelInfo;
    levelInfo.netLayer = 0;
    levelInfo.rankAddrs.push_back(addrInfo);
    rankInfo.rankLevelInfos.push_back(levelInfo);

    MOCKER(HrtGetDevice).stubs().will(returnValue(0));

    string topoFilePath{HCOMM_CODE_ROOT_DIR "/test/legacy/ut/framework/communicator/topohost.json"};
    MOCKER_CPP(&CommunicatorImpl::GetTopoFilePath)
        .stubs()
        .will(returnValue(topoFilePath));

    // When: execute the full sequence
    EXPECT_NO_THROW(SocketManager::HostListenPortDetect(rankInfo));
    EXPECT_NO_THROW(SocketManager::TearDown(0));

    // Then: calling TearDown again should still be safe (idempotent)
    EXPECT_NO_THROW(SocketManager::TearDown(0));
}

// HOST RDMA link exists but rankAddrs empty, should skip
TEST_F(SocketManagerTest, Ut_HostListenPortDetect_RdmaLinkEmptyRankAddrs_Expect_Continue)
{
    // Given: topohost.json has HOST+ROCE at netLayer=3, but rankAddrs is empty
    NewRankInfo rankInfo;
    rankInfo.rankId = 0;
    rankInfo.deviceId = 0;
    rankInfo.localId = 0;

    RankLevelInfo levelInfo;
    levelInfo.netLayer = 3;  // HOST+ROCE link at netLayer=3
    // rankAddrs left EMPTY — triggers the rankLevelInfo.rankAddrs.empty() check
    rankInfo.rankLevelInfos.push_back(levelInfo);

    MOCKER(HrtGetDevice).stubs().will(returnValue(0));

    string topoFilePath{HCOMM_CODE_ROOT_DIR "/test/legacy/ut/framework/communicator/topohost.json"};
    MOCKER_CPP(&CommunicatorImpl::GetTopoFilePath)
        .stubs()
        .will(returnValue(topoFilePath));

    // When & Then: ROCE → RDMA but rankAddrs.empty() → skip, hostPort unchanged
    PhyTopo::GetInstance()->Clear();
    EXPECT_NO_THROW(SocketManager::HostListenPortDetect(rankInfo));
    EXPECT_EQ(rankInfo.hostPort, DEFAULT_VALUE_TCPPORT);
}

// basePort configured, portRange empty
TEST_F(SocketManagerTest, Ut_SetupHostListenPort_BasePort_Expect_HostPortSet)
{
    // Given: HOST+ROCE link at netLayer=3, basePort configured
    EnvHostNicConfig fakeConfig;
    // hcclHostSocketPortRange: empty and parsed (no port range configured)
    fakeConfig.hcclHostSocketPortRange = CfgField<std::vector<SocketPortRange>>{"HCCL_HOST_SOCKET_PORT_RANGE", {},
        [] (const std::string &s) -> std::vector<SocketPortRange> { return CastSocketPortRange(s, "HCCL_HOST_SOCKET_PORT_RANGE"); }};
    fakeConfig.hcclHostSocketPortRange.isParsed = true;
    // hcclIfBasePort: configured to valid value 50000
    fakeConfig.hcclIfBasePort = CfgField<u32>{"HCCL_IF_BASE_PORT", 50000, Str2T<u32>};
    fakeConfig.hcclIfBasePort.isParsed = true;
    MOCKER_CPP(&EnvConfig::GetHostNicConfig).stubs().will(returnValue(fakeConfig));

    NewRankInfo rankInfo;
    rankInfo.rankId = 0;
    rankInfo.deviceId = 0;
    rankInfo.localId = 0;

    AddressInfo addrInfo;
    addrInfo.addr = IpAddress("192.168.1.1");
    RankLevelInfo levelInfo;
    levelInfo.netLayer = 3;  // HOST+ROCE link at netLayer=3
    levelInfo.rankAddrs.push_back(addrInfo);
    rankInfo.rankLevelInfos.push_back(levelInfo);

    MOCKER(HrtGetDevice).stubs().will(returnValue(0));

    string topoFilePath{HCOMM_CODE_ROOT_DIR "/test/legacy/ut/framework/communicator/topohost.json"};
    MOCKER_CPP(&CommunicatorImpl::GetTopoFilePath)
        .stubs()
        .will(returnValue(topoFilePath));

    // When: basePort valid → listenPort = basePort + devPhyId_ = 50000 + 0
    PhyTopo::GetInstance()->Clear();
    EXPECT_NO_THROW(SocketManager::HostListenPortDetect(rankInfo));

    // Then: hostPort should be set to basePort + devPhyId_
    EXPECT_EQ(rankInfo.hostPort, 50000u);

    // Cleanup: TearDown resets hostSocket_
    SocketManager::TearDown(0);
}

// HCCL_HOST_SOCKET_PORT_RANGEno config, use default port range [60000, 60015]
TEST_F(SocketManagerTest, Ut_SetupHostListenPort_DefaultRange_Expect_NoThrow)
{
    // Given: no port config (both portRange empty and basePort invalid)
    EnvHostNicConfig fakeConfig;
    fakeConfig.hcclHostSocketPortRange = CfgField<std::vector<SocketPortRange>>{"HCCL_HOST_SOCKET_PORT_RANGE", {},
        [] (const std::string &s) -> std::vector<SocketPortRange> { return CastSocketPortRange(s, "HCCL_HOST_SOCKET_PORT_RANGE"); }};
    fakeConfig.hcclHostSocketPortRange.isParsed = true;
    // hcclIfBasePort: default invalid value (HCCL_INVALIED_IF_BASE_PORT = 65536)
    fakeConfig.hcclIfBasePort.isParsed = true;
    MOCKER_CPP(&EnvConfig::GetHostNicConfig).stubs().will(returnValue(fakeConfig));

    MOCKER_CPP(&HostSocketHandleManager::Create)
        .stubs()
        .with(mockcpp::any(), mockcpp::any())
        .will(returnValue(hccpSocketHandle));

    NewRankInfo rankInfo;
    rankInfo.rankId = 0;
    rankInfo.deviceId = 0;
    rankInfo.localId = 0;

    AddressInfo addrInfo;
    addrInfo.addr = IpAddress("192.168.1.1");
    RankLevelInfo levelInfo;
    levelInfo.netLayer = 3;
    levelInfo.rankAddrs.push_back(addrInfo);
    rankInfo.rankLevelInfos.push_back(levelInfo);

    MOCKER(HrtGetDevice).stubs().will(returnValue(0));

    string topoFilePath{HCOMM_CODE_ROOT_DIR "/test/legacy/ut/framework/communicator/topohost.json"};
    MOCKER_CPP(&CommunicatorImpl::GetTopoFilePath)
        .stubs()
        .will(returnValue(topoFilePath));

    // When: defaults used → fallback to default range [60000, 60015]
    PhyTopo::GetInstance()->Clear();
    // Then: should not throw, hostPort set (to HCCL_INVALID_PORT since ListenPreempt is mocked)
    EXPECT_NO_THROW(SocketManager::HostListenPortDetect(rankInfo));
    EXPECT_NE(rankInfo.hostPort, DEFAULT_VALUE_TCPPORT);

    // Cleanup
    SocketManager::TearDown(0);
}

// portRange explicitly configured
TEST_F(SocketManagerTest, Ut_SetupHostListenPort_PortRange_Expect_NoThrow)
{
    // Given: portRange configured, basePort invalid
    EnvHostNicConfig fakeConfig;
    fakeConfig.hcclHostSocketPortRange = CfgField<std::vector<SocketPortRange>>{"HCCL_HOST_SOCKET_PORT_RANGE", {{16666, 18888}},
        [] (const std::string &s) -> std::vector<SocketPortRange> { return CastSocketPortRange(s, "HCCL_HOST_SOCKET_PORT_RANGE"); }};
    fakeConfig.hcclHostSocketPortRange.isParsed = true;
    // basePort stays at default invalid value (65536)
    fakeConfig.hcclIfBasePort.isParsed = true;
    MOCKER_CPP(&EnvConfig::GetHostNicConfig).stubs().will(returnValue(fakeConfig));

    MOCKER_CPP(&HostSocketHandleManager::Create)
        .stubs()
        .with(mockcpp::any(), mockcpp::any())
        .will(returnValue(hccpSocketHandle));

    NewRankInfo rankInfo;
    rankInfo.rankId = 0;
    rankInfo.deviceId = 0;
    rankInfo.localId = 0;

    AddressInfo addrInfo;
    addrInfo.addr = IpAddress("192.168.1.1");
    RankLevelInfo levelInfo;
    levelInfo.netLayer = 3;
    levelInfo.rankAddrs.push_back(addrInfo);
    rankInfo.rankLevelInfos.push_back(levelInfo);

    MOCKER(HrtGetDevice).stubs().will(returnValue(0));

    string topoFilePath{HCOMM_CODE_ROOT_DIR "/test/legacy/ut/framework/communicator/topohost.json"};
    MOCKER_CPP(&CommunicatorImpl::GetTopoFilePath)
        .stubs()
        .will(returnValue(topoFilePath));

    // When: configured portRange → use {{16666, 18888}} for ListenPreempt
    PhyTopo::GetInstance()->Clear();
    // Then: should not throw, hostPort set
    EXPECT_NO_THROW(SocketManager::HostListenPortDetect(rankInfo));
    EXPECT_NE(rankInfo.hostPort, DEFAULT_VALUE_TCPPORT);

    // Cleanup
    SocketManager::TearDown(0);
}

TEST_F(SocketManagerTest, test_CheckServerPortListening_When_Port_Inconsistent_Expected_False) {
    SocketManager socketMgr(localRank, devicePhyId, devicePhyId, "tmp");
    auto link = links[0];
    auto &serverSocketMap = SocketManager::GetServerSocketMap();
    serverSocketMap[link.GetLocalPort()] = std::make_shared<Socket>(hccpSocketHandle, link.GetLocalPort().GetAddr(), 60001, link.GetRemotePort().GetAddr(), "test", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    bool isListen = socketMgr.CheckServerPortListening(link.GetLocalPort(), 60002);
    EXPECT_FALSE(isListen);
}