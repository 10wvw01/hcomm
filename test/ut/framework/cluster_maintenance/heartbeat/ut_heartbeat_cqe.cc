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
#include "heartbeat.h"
#include "profiler_base_pub.h"
#include "env_config.h"
#undef private

using namespace std;
using namespace hccl;

class HeartbeatCqeTest_UT : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "HeartbeatCqeTest_UT SetUP" << std::endl;
    }
    static void TearDownTestCase()
    {
        std::cout << "HeartbeatCqeTest_UT TearDown" << std::endl;
    }
    virtual void SetUp()
    {
        std::cout << "A Test SetUP" << std::endl;
    }
    virtual void TearDown()
    {
        GlobalMockObject::verify();
        std::cout << "A Test TearDown" << std::endl;
    }
};

static std::vector<OpWithTag> StubCollectAllOps_Empty()
{
    return {};
}

static std::vector<OpWithTag> StubCollectAllOps_NonEmpty()
{
    std::vector<OpWithTag> result;
    for (u32 i = 0; i < 5; i++) {
        OpWithTag item;
        item.op.globalIndex = i * 10;
        item.tag = "test_tag";
        result.push_back(item);
    }
    return result;
}

TEST_F(HeartbeatCqeTest_UT, PrintLocalOpDiagInfo_NoOps)
{
    MOCKER_CPP(&Heartbeat::CollectAllOps)
        .stubs()
        .will(invoke(StubCollectAllOps_Empty));
    Heartbeat &hb = Heartbeat::GetInstance(0);
    hb.PrintLocalOpDiagInfo();
}

TEST_F(HeartbeatCqeTest_UT, PrintLocalOpDiagInfo_HasOps)
{
    MOCKER_CPP(&Heartbeat::CollectAllOps)
        .stubs()
        .will(invoke(StubCollectAllOps_NonEmpty));
    Heartbeat &hb = Heartbeat::GetInstance(0);
    hb.PrintLocalOpDiagInfo();
}

static bool StubGetExternalInconsistentCheckSwitch_Off()
{
    return false;
}

static bool StubGetExternalInconsistentCheckSwitch_On()
{
    return true;
}

TEST_F(HeartbeatCqeTest_UT, CheckOpInconsistentError_SwitchOff)
{
    MOCKER_CPP(GetExternalInconsistentCheckSwitch)
        .stubs()
        .will(invoke(StubGetExternalInconsistentCheckSwitch_Off));
    Heartbeat &hb = Heartbeat::GetInstance(0);
    HcclResult result = HCCL_E_INTERNAL;
    EXPECT_EQ(hb.CheckOpInconsistentError("test_id", result), HCCL_SUCCESS);
}

TEST_F(HeartbeatCqeTest_UT, CheckOpInconsistentError_IdentifierNotFound)
{
    MOCKER_CPP(GetExternalInconsistentCheckSwitch)
        .stubs()
        .will(invoke(StubGetExternalInconsistentCheckSwitch_On));
    Heartbeat &hb = Heartbeat::GetInstance(0);
    HcclResult result = HCCL_E_INTERNAL;
    EXPECT_EQ(hb.CheckOpInconsistentError("nonexistent", result), HCCL_SUCCESS);
}

TEST_F(HeartbeatCqeTest_UT, BroadcastTaskException_NotInitialized)
{
    Heartbeat &hb = Heartbeat::GetInstance(0);
    hb.initialized_ = false;
    EXPECT_EQ(hb.BroadcastTaskException(), HCCL_SUCCESS);
}
