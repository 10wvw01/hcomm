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
#include <mockcpp/mockcpp.hpp>
#define private public
#define protected public
#include "topoinfo_exchange_agent.h"
#include "adapter_error_manager_pub.h"
#include "sal_pub.h"
#include "device_capacity.h"
#include "preempt_port_manager.h"
#undef protected
#undef private

using namespace std;
using namespace hccl;

class ErrorMessageTest : public testing::Test {
protected:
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
};

static void ConstructRankTable(RankTable_t &rankTable, u32 rankSize)
{
    rankTable.collectiveId = "192.168.0.101-8000-8001";
    vector<RankInfo_t> rankVec(rankSize);
    for (u32 i = 0; i < rankSize; i++) {
        rankVec[i].rankId = i;
        rankVec[i].deviceInfo.devicePhyId = i % 2;
        rankVec[i].serverId = "192.168.0.101";
    }
    rankTable.rankList.assign(rankVec.begin(), rankVec.end());
    rankTable.deviceNum = rankSize;
    rankTable.serverNum = rankSize / 2;
}

TEST_F(ErrorMessageTest, Ut_VerifyClusterTlsConsistency_AllSupportTls_Inconsistent_TlsUnknownRankStrEmptyReplacedWithNA)
{
    HcclIpAddress localIp(1694542016);
    HcclNetDevCtx netDevCtx;
    HcclBasicRankInfo localRankInfo;
    localRankInfo.deviceType = DevType::DEV_TYPE_910_93;
    u32 serverPort = 60000;
    string identifier = "test";
    RankTable_t clusterInfo;
    ConstructRankTable(clusterInfo, 4);
    clusterInfo.rankList[0].tlsStatus = TlsStatus::ENABLE;
    clusterInfo.rankList[1].tlsStatus = TlsStatus::DISABLE;
    clusterInfo.rankList[2].tlsStatus = TlsStatus::ENABLE;
    clusterInfo.rankList[3].tlsStatus = TlsStatus::DISABLE;

    MOCKER(RptInputErr)
        .stubs()
        .will(returnValue(HCCL_SUCCESS));

    TopoInfoExchangeAgent agent(localIp, serverPort, identifier, netDevCtx, localRankInfo);
    HcclResult ret = agent.VerifyClusterTlsConsistency(clusterInfo);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(ErrorMessageTest, Ut_VerifyClusterTlsConsistency_PartialSupportTls_Inconsistent_TlsUnknownRankStrKept)
{
    HcclIpAddress localIp(1694542016);
    HcclNetDevCtx netDevCtx;
    HcclBasicRankInfo localRankInfo;
    localRankInfo.deviceType = DevType::DEV_TYPE_910_93;
    u32 serverPort = 60000;
    string identifier = "test";
    RankTable_t clusterInfo;
    ConstructRankTable(clusterInfo, 4);
    clusterInfo.rankList[0].tlsStatus = TlsStatus::ENABLE;
    clusterInfo.rankList[1].tlsStatus = TlsStatus::DISABLE;
    clusterInfo.rankList[2].tlsStatus = TlsStatus::ENABLE;
    clusterInfo.rankList[3].tlsStatus = TlsStatus::UNKNOWN;

    MOCKER(RptInputErr)
        .stubs()
        .will(returnValue(HCCL_SUCCESS));

    TopoInfoExchangeAgent agent(localIp, serverPort, identifier, netDevCtx, localRankInfo);
    HcclResult ret = agent.VerifyClusterTlsConsistency(clusterInfo);
    EXPECT_EQ(ret, HCCL_E_PARA);
}
