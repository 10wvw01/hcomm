/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <gtest/gtest.h>
#include <mockcpp/mockcpp.hpp>
#define private public
#define protected public
#include "topoinfo_exchange_agent.h"
#undef protected
#undef private
#include "adapter_error_manager_pub.h"
#include "sal_pub.h"
#include "device_capacity.h"
#include "preempt_port_manager.h"
#include "adapter_rts_common.h"

using namespace std;
using namespace hccl;

// 前向声明：避免引入 adapter/adapter_rts.h（间接依赖 infiniband/verbs.h）
HcclResult hrtMallocHost(void **hostPtr, u64 size);

// 前向声明：避免引入 orion_adapter_rts.h（950平台，命名空间 Hccl 大写）
namespace Hccl {
void *HrtMalloc(u64 size, int memType);  // memType 实际为 aclrtMemType_t，用 int 避免类型未声明
void *HrtMallocHost(u64 size);
}

namespace {
constexpr u64 kMallocSize = 1024;
}

/* ---- stub functions ---- */

static aclError stub_Malloc_nonOomError(void **devPtr, size_t size, aclrtMemMallocPolicy policy, aclrtMallocConfig *cfg)
{
    *devPtr = reinterpret_cast<void *>(0xDEADBEEF);
    return ACL_ERROR_RT_FEATURE_NOT_SUPPORT;
}

static aclError stub_Malloc_OOM(void **devPtr, size_t size, aclrtMemMallocPolicy policy, aclrtMallocConfig *cfg)
{
    *devPtr = reinterpret_cast<void *>(0xDEADBEEF);
    return ACL_ERROR_RT_MEMORY_ALLOCATION;
}

static aclError stub_MallocHost_error(void **ptr, uint64_t size, aclrtMallocConfig *cfg)
{
    *ptr = reinterpret_cast<void *>(0xCAFEBABE);
    return ACL_ERROR_RT_FEATURE_NOT_SUPPORT;
}

class ErrorMessageTest : public testing::Test {
protected:
    virtual void SetUp()
    {
        s32 portNum = 7;
        MOCKER(hrtGetHccsPortNum)
            .stubs()
            .with(mockcpp::any(), outBound(portNum))
            .will(returnValue(HCCL_SUCCESS));
        MOCKER(RptInputErr)
            .stubs()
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

/* ===== topoinfo_exchange_agent.cc L1029: tlsUnknownRankStr 三元表达式 ===== */

TEST_F(ErrorMessageTest, Ut_TlsConsistency_AllSupport_EmptyReplacedWithNA)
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

    TopoInfoExchangeAgent agent(localIp, serverPort, identifier, netDevCtx, localRankInfo);
    HcclResult ret = agent.VerifyClusterTlsConsistency(clusterInfo);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(ErrorMessageTest, Ut_TlsConsistency_HasUnknown_KeptAsIs)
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

    TopoInfoExchangeAgent agent(localIp, serverPort, identifier, netDevCtx, localRankInfo);
    HcclResult ret = agent.VerifyClusterTlsConsistency(clusterInfo);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

/* ===== adapter_rts.cc hrtMalloc L658-659 (EI0007 "bytes") ===== */

TEST_F(ErrorMessageTest, Ut_hrtMalloc_Error_EI0007)
{
    DevType devType = DevType::DEV_TYPE_910_93;
    MOCKER(hrtGetDeviceType)
        .stubs()
        .with(outBound(devType))
        .will(returnValue(HCCL_SUCCESS));
    s32 deviceId = 0;
    MOCKER(hrtGetDevice)
        .stubs()
        .with(outBound(deviceId))
        .will(returnValue(HCCL_SUCCESS));
    MOCKER(Is310PDevice)
        .stubs()
        .will(returnValue(false));
    MOCKER(aclrtMallocWithCfg)
        .stubs()
        .will(invoke(stub_Malloc_nonOomError));

    void *devPtr = nullptr;
    HcclResult ret = hrtMalloc(&devPtr, kMallocSize, false);
    EXPECT_EQ(ret, HCCL_E_RUNTIME);
}

/* ===== adapter_rts.cc hrtMallocHost L1260-1261 (EI0007 "bytes") ===== */

TEST_F(ErrorMessageTest, Ut_hrtMallocHost_Error_EI0007)
{
    MOCKER(aclrtMallocHostWithCfg)
        .stubs()
        .will(invoke(stub_MallocHost_error));

    void *hostPtr = nullptr;
    HcclResult ret = hrtMallocHost(&hostPtr, kMallocSize);
    EXPECT_EQ(ret, HCCL_E_RUNTIME);
}

/* ===== orion_adapter_rts.cc HrtMalloc L419-420 OOM (EI0007 "bytes") ===== */

TEST_F(ErrorMessageTest, Ut_HrtMalloc_OOM_EI0007)
{
    MOCKER(aclrtMallocWithCfg)
        .stubs()
        .will(invoke(stub_Malloc_OOM));

    EXPECT_ANY_THROW(Hccl::HrtMalloc(kMallocSize, ACL_MEM_TYPE_HIGH_BAND_WIDTH));
}

/* ===== orion_adapter_rts.cc HrtMalloc L427-428 non-OOM error (EI0007 "bytes") ===== */

TEST_F(ErrorMessageTest, Ut_HrtMalloc_NonOOMError_EI0007)
{
    MOCKER(aclrtMallocWithCfg)
        .stubs()
        .will(invoke(stub_Malloc_nonOomError));

    EXPECT_ANY_THROW(Hccl::HrtMalloc(kMallocSize, ACL_MEM_TYPE_HIGH_BAND_WIDTH));
}

/* ===== orion_adapter_rts.cc HrtMallocHost L653-654 (EI0007 "bytes") ===== */

TEST_F(ErrorMessageTest, Ut_HrtMallocHost_Error_EI0007)
{
    MOCKER(aclrtMallocHostWithCfg)
        .stubs()
        .will(invoke(stub_MallocHost_error));

    EXPECT_ANY_THROW(Hccl::HrtMallocHost(kMallocSize));
}
