/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hccl_api_base_test.h"
#include "coll_alg_param.h"
#include "device_capacity.h"
#include "transport_pub.h"
#include "rank_consistentcy_checker.h"
#include "mockcpp/mockcpp.hpp"

#define private public
#define protected public
#include "hccl_communicator.h"
#undef protected
#undef private

using namespace hccl;

class HcclTransportResTest : public BaseInit {
public:
    void SetUp() override
    {
        BaseInit::SetUp();
        UT_USE_RANK_TABLE_910_1SERVER_1RANK;
        UT_COMM_CREATE_DEFAULT(comm);
    }
    void TearDown() override
    {
        Ut_Comm_Destroy(comm);
        BaseInit::TearDown();
        GlobalMockObject::verify();
    }
};

TEST_F(HcclTransportResTest, ut_OpParam_isNpuDirectRoce_DefaultFalse)
{
    OpParam opParam;
    EXPECT_EQ(opParam.isNpuDirectRoce, false);
}

TEST_F(HcclTransportResTest, ut_SetMachinePara_When_isNpuDirectRoceTrue_Expect_qpModeIsNormal)
{
    HcclCommunicator *hcclComm = reinterpret_cast<HcclCommunicator *>(comm);
    ASSERT_NE(hcclComm, nullptr);
    ASSERT_NE(hcclComm->transportManager_, nullptr);

    TransportManager &tm = *hcclComm->transportManager_;

    MachinePara machinePara;
    RankInfo localRank;
    RankInfo remoteRank;

    MOCKER_CPP(&RankConsistentcyChecker::GetCheckFrame)
        .stubs()
        .will(returnValue(HCCL_SUCCESS));

    MOCKER(IsSupportAtomicWrite)
        .stubs()
        .will(returnValue(HCCL_SUCCESS));

    HcclResult ret = tm.SetMachinePara(
        "test_tag", MachineType::MACHINE_SERVER_TYPE,
        tm.rankInfoList_[tm.userRank_].serverId, tm.userRank_,
        true, LinkMode::LINK_MODE_RESERVED, {},
        DeviceMem(), DeviceMem(), DeviceMem(),
        false, false, false,
        0, 0, 0,
        machinePara, localRank, remoteRank,
        HcclNetDevCtx(), TransportLinkType::RESERVED,
        IndOpMem(), false, HcclCMDType::HCCL_CMD_INVALID,
        true);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(machinePara.qpMode, QPMode::NORMAL);
}

TEST_F(HcclTransportResTest, ut_SetMachinePara_When_isNpuDirectRoceFalse_Expect_qpModeNotNormal)
{
    HcclCommunicator *hcclComm = reinterpret_cast<HcclCommunicator *>(comm);
    ASSERT_NE(hcclComm, nullptr);
    ASSERT_NE(hcclComm->transportManager_, nullptr);

    TransportManager &tm = *hcclComm->transportManager_;

    MachinePara machinePara;
    RankInfo localRank;
    RankInfo remoteRank;

    MOCKER_CPP(&RankConsistentcyChecker::GetCheckFrame)
        .stubs()
        .will(returnValue(HCCL_SUCCESS));

    MOCKER(IsSupportAtomicWrite)
        .stubs()
        .will(returnValue(HCCL_SUCCESS));

    HcclResult ret = tm.SetMachinePara(
        "test_tag", MachineType::MACHINE_SERVER_TYPE,
        tm.rankInfoList_[tm.userRank_].serverId, tm.userRank_,
        true, LinkMode::LINK_MODE_RESERVED, {},
        DeviceMem(), DeviceMem(), DeviceMem(),
        false, false, false,
        0, 0, 0,
        machinePara, localRank, remoteRank,
        HcclNetDevCtx(), TransportLinkType::RESERVED,
        IndOpMem(), false, HcclCMDType::HCCL_CMD_INVALID,
        false);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_NE(machinePara.qpMode, QPMode::NORMAL);
}
