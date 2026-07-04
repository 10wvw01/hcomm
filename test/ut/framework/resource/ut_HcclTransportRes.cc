#include "gtest/gtest.h"
#include <mockcpp/mockcpp.hpp>
#include <stdio.h>

#define private public
#define protected public
#include "transport_manager.h"
#undef protected
#undef private

#include "llt_hccl_stub_pub.h"
#include "device_capacity.h"
#include "rank_consistentcy_checker.h"
#include "dispatcher_aicpu_pub.h"

using namespace hccl;

class HcclTransportResTest : public testing::Test
{
protected:
    static void SetUpTestCase()
    {
        s32 ret = HcclDispatcherInit(DispatcherType::DISPATCHER_NORMAL, 0, &dispatcherPtr);
        if (ret != HCCL_SUCCESS) return;
        dispatcher = reinterpret_cast<DispatcherPub*>(dispatcherPtr);
    }
    static void TearDownTestCase()
    {
        if (dispatcherPtr != nullptr) {
            HcclDispatcherDestroy(dispatcherPtr);
            dispatcherPtr = nullptr;
            dispatcher = nullptr;
        }
    }
    virtual void SetUp()
    {
        s32 portNum = 7;
        MOCKER(hrtGetHccsPortNum)
            .stubs()
            .with(mockcpp::any(), outBound(portNum))
            .will(returnValue(HCCL_SUCCESS));
    }
    virtual void TearDown()
    {
        GlobalMockObject::verify();
    }
    static HcclDispatcher dispatcherPtr;
    static DispatcherPub *dispatcher;
};

HcclDispatcher HcclTransportResTest::dispatcherPtr = nullptr;
DispatcherPub *HcclTransportResTest::dispatcher = nullptr;

static void InitRankInfoList(std::vector<RankInfo> &rankInfoList)
{
    RankInfo info0;
    info0.userRank = 0;
    info0.worldRank = 0;
    info0.devicePhyId = 0;
    info0.deviceType = static_cast<u32>(DevType::DEV_TYPE_910);
    info0.serverIdx = 0;
    info0.serverId = "192.168.0.101";
    HcclIpAddress ipAddr0(1694542016);
    info0.nicIp.push_back(ipAddr0);
    rankInfoList.push_back(info0);

    RankInfo info1;
    info1.userRank = 1;
    info1.worldRank = 1;
    info1.devicePhyId = 1;
    info1.deviceType = static_cast<u32>(DevType::DEV_TYPE_910);
    info1.serverIdx = 0;
    info1.serverId = "192.168.0.101";
    HcclIpAddress ipAddr1(1711319232);
    info1.nicIp.push_back(ipAddr1);
    rankInfoList.push_back(info1);
}

TEST_F(HcclTransportResTest, ut_SetMachinePara_isMC2_true)
{
    CCLBufferManager cclBufferManager;
    std::unique_ptr<HcclSocketManager> socketManager;
    std::unique_ptr<NotifyPool> notifyPool;
    std::vector<RankInfo> rankInfoList;
    InitRankInfoList(rankInfoList);
    std::vector<u32> ranksPort;
    std::vector<u32> ranksVnicPort;
    std::vector<HcclIpAddress> devIpAddr;
    HcclIpAddress hostIp;
    HcclIpAddress localVnicIp;
    std::map<HcclIpAddress, HcclNetDevCtx> netDevCtxMap;

    TransportManager transManager(cclBufferManager, socketManager, dispatcherPtr, notifyPool,
        rankInfoList, 0, "test_id", 0, NICDeployment::NIC_DEPLOYMENT_DEVICE,
        false, false, false, ranksPort, ranksVnicPort, false,
        devIpAddr, hostIp, localVnicIp, netDevCtxMap);

    MOCKER_CPP(&RankConsistentcyChecker::GetCheckFrame)
        .stubs()
        .will(returnValue(HCCL_SUCCESS));

    MOCKER(IsSupportAtomicWrite)
        .stubs()
        .will(returnValue(HCCL_SUCCESS));

    std::string tag("test");
    MachinePara machinePara;
    RankInfo localRankInfo = rankInfoList[0];
    RankInfo remoteRankInfo = rankInfoList[1];
    HcclNetDevCtx netDevCtx;
    IndOpMem indOpMem;

    HcclResult ret = transManager.SetMachinePara(tag, MachineType::MACHINE_CLIENT_TYPE,
        "192.168.0.101", 1, true, LinkMode::LINK_DUPLEX_MODE,
        {}, DeviceMem(), DeviceMem(), DeviceMem(), false, false, false,
        0, 0, 0, machinePara, localRankInfo, remoteRankInfo,
        netDevCtx, TransportLinkType::RESERVED, indOpMem, false,
        HcclCMDType::HCCL_CMD_INVALID, false, true);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(machinePara.isMC2, true);
}

TEST_F(HcclTransportResTest, ut_SetMachinePara_isMC2_false)
{
    CCLBufferManager cclBufferManager;
    std::unique_ptr<HcclSocketManager> socketManager;
    std::unique_ptr<NotifyPool> notifyPool;
    std::vector<RankInfo> rankInfoList;
    InitRankInfoList(rankInfoList);
    std::vector<u32> ranksPort;
    std::vector<u32> ranksVnicPort;
    std::vector<HcclIpAddress> devIpAddr;
    HcclIpAddress hostIp;
    HcclIpAddress localVnicIp;
    std::map<HcclIpAddress, HcclNetDevCtx> netDevCtxMap;

    TransportManager transManager(cclBufferManager, socketManager, dispatcherPtr, notifyPool,
        rankInfoList, 0, "test_id", 0, NICDeployment::NIC_DEPLOYMENT_DEVICE,
        false, false, false, ranksPort, ranksVnicPort, false,
        devIpAddr, hostIp, localVnicIp, netDevCtxMap);

    MOCKER_CPP(&RankConsistentcyChecker::GetCheckFrame)
        .stubs()
        .will(returnValue(HCCL_SUCCESS));

    MOCKER(IsSupportAtomicWrite)
        .stubs()
        .will(returnValue(HCCL_SUCCESS));

    std::string tag("test");
    MachinePara machinePara;
    RankInfo localRankInfo = rankInfoList[0];
    RankInfo remoteRankInfo = rankInfoList[1];
    HcclNetDevCtx netDevCtx;
    IndOpMem indOpMem;

    HcclResult ret = transManager.SetMachinePara(tag, MachineType::MACHINE_CLIENT_TYPE,
        "192.168.0.101", 1, true, LinkMode::LINK_DUPLEX_MODE,
        {}, DeviceMem(), DeviceMem(), DeviceMem(), false, false, false,
        0, 0, 0, machinePara, localRankInfo, remoteRankInfo,
        netDevCtx, TransportLinkType::RESERVED, indOpMem, false,
        HcclCMDType::HCCL_CMD_INVALID, false, false);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(machinePara.isMC2, false);
}
