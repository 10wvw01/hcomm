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

#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <securec.h>
#include <ifaddrs.h>
#include <sys/socket.h>
#include <netdb.h>

#include <sys/types.h>
#include <stddef.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <sys/mman.h>

#include <memory>
#include <iostream>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <vector>
#include <atomic>
#include <hccl/hccl_comm.h>
#include <hccl/hccl_inner.h>

#define private public
#define protected public
#include "adapter_rts.h"
#include "exception_handler.h"
#include "hccl_socket_manager.h"
#include "notify_pool.h"
#include "i_hccl_one_sided_service.h"
#include "hccl_one_sided_service.h"
#include <hccl/hccl_one_sided_services.h>
#include "hccl_one_sided_conn.h"
#include "rma_buffer_mgr.h"
#include "local_rdma_rma_buffer.h"
#include "local_ipc_rma_buffer.h"
#include "remote_rdma_rma_buffer.h"
#include "remote_ipc_rma_buffer.h"
#include "local_rdma_rma_buffer_impl.h"
#include "local_ipc_rma_buffer_impl.h"
#include "remote_rdma_rma_buffer_impl.h"
#include "remote_ipc_rma_buffer_impl.h"
#include "hccl_network.h"
#include "transport_roce_mem.h"
#include "transport_ipc_mem.h"
#include "dispatcher_pub.h"
#include "op_base.h"
#include "global_mem_record.h"
#include "global_mem_manager.h"
#include "externalinput.h"
#undef protected
#undef private

using namespace std;
using namespace hccl;
using LocalIpcRmaBufferMgr = NetDevContext::LocalIpcRmaBufferMgr;
using LocalRdmaRmaBufferMgr = NetDevContext::LocalRdmaRmaBufferMgr;

class OneSidedUt : public testing::Test
{
protected:
    void SetUp() override {
        s32 portNum = -1;
        MOCKER(hrtGetHccsPortNum)
            .stubs()
            .with(mockcpp::any(), outBound(portNum))
            .will(returnValue(HCCL_SUCCESS));
        std::cout << "A Test SetUP" << std::endl;
    }

    void TearDown() override {
        std::cout << "A Test TearDown" << std::endl;
    }
};

TEST_F(OneSidedUt, Prepare_When_PrepareFullMeshFail_With_NullptrConn_Expect_SkipClean)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    MOCKER_CPP(&HcclOneSidedService::PrepareFullMesh)
    .stubs()
    .will(returnValue(HCCL_E_INTERNAL));
    MOCKER_CPP(&HcclOneSidedConn::CleanSocketResource)
    .stubs()
    .will(returnValue(HCCL_SUCCESS));

    // 构造ranktable
    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    service->oneSidedConns_[1] = nullptr;

    std::string commIdentifier("test");
    HcclPrepareConfig config;
    config.topoType = HcclTopoType::HCCL_TOPO_FULLMESH;
    HcclResult ret = service->Prepare(commIdentifier, &config, 1);
    EXPECT_EQ(ret, HCCL_E_INTERNAL);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, HcclRegisterGlobalMem_ValidMem_Expect_ReinterpretCastCovered)
{
    auto buffer = std::vector<int8_t>(10);
    CommMem mem{COMM_MEM_TYPE_DEVICE, buffer.data(), buffer.size()};
    void* memHandle = nullptr;
    HcclResult ret = HcclRegisterGlobalMem(&mem, &memHandle);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_NE(memHandle, nullptr);

    HcclDeregisterGlobalMem(memHandle);
}

TEST_F(OneSidedUt, HcclRemapRegistedMemory_ValidParams_Expect_ReinterpretCastCovered)
{
    auto commObj = std::make_unique<hccl::hcclComm>();
    void* commArr[1] = {static_cast<void*>(commObj.get())};

    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    hccl::HcclOneSidedService service(socketManager, notifyPool, commConfig);

    hccl::IHcclOneSidedService* servicePtr = &service;

    CommMem memInfoArray[1];
    memInfoArray[0].type = COMM_MEM_TYPE_DEVICE;
    memInfoArray[0].addr = reinterpret_cast<void*>(0x1000);
    memInfoArray[0].size = 1024;

    MOCKER_CPP(&hccl::hcclComm::GetOneSidedService)
    .stubs()
    .with(outBoundP(&servicePtr))
    .will(returnValue(HCCL_SUCCESS));

    HcclResult ret = HcclRemapRegistedMemory(commArr, memInfoArray, 1, 1);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    commObj.reset();
    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, HcclEnableMemAccess_LegacyPath_Expect_ReinterpretCastCovered)
{
    auto commObj = std::make_unique<hccl::hcclComm>();

    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    hccl::HcclOneSidedService service(socketManager, notifyPool, commConfig);

    hccl::IHcclOneSidedService* servicePtr = &service;

    MOCKER_CPP(&hccl::hcclComm::GetOneSidedService)
    .stubs()
    .with(outBoundP(&servicePtr))
    .will(returnValue(HCCL_SUCCESS));

    MOCKER_CPP(&HcclOneSidedService::EnableMemAccess, void(HcclOneSidedService::*)(const HcclMemDesc &, HcclMem &))
    .stubs()
    .will(returnValue(HCCL_SUCCESS));

    HcclMemDesc remoteMemDesc{};
    CommMem remoteMem{};
    HcclResult ret = HcclEnableMemAccess(static_cast<HcclComm>(commObj.get()), &remoteMemDesc, &remoteMem);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    commObj.reset();
    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, ExchangeMemDesc_When_ConnExists_Expect_ReuseExistingConn)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->isUsedRdmaMap_[1] = true;

    MOCKER_CPP(&HcclOneSidedConn::ExchangeMemDesc, HcclResult(HcclOneSidedConn::*)(const HcclMemDescs&, HcclMemDescs&, u32&))
        .stubs().will(returnValue(HCCL_SUCCESS));

    HcclMemDesc localDesc;
    HcclMemDesc remoteDesc;
    HcclMemDescs localMemDescs;
    localMemDescs.array = &localDesc;
    localMemDescs.arrayLength = 1;
    HcclMemDescs remoteMemDescs;
    remoteMemDescs.array = &remoteDesc;
    remoteMemDescs.arrayLength = 1;
    u32 actualNumOfRemote = 0;

    HcclResult ret = service->ExchangeMemDesc(1, localMemDescs, remoteMemDescs, actualNumOfRemote, "test", 10);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, ExchangeMemDesc_When_ConnNotFound_Expect_CreateAndInsertNewConn)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);
    service->isUsedRdmaMap_[1] = true;
    service->netDevRdmaCtx_ = devCtx;

    MOCKER_CPP(&HcclOneSidedService::SetupRemoteRankInfo).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedService::InitAicpuUnfoldMode).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedConn::Connect).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedConn::ExchangeMemDesc, HcclResult(HcclOneSidedConn::*)(const HcclMemDescs&, HcclMemDescs&, u32&))
        .stubs().will(returnValue(HCCL_SUCCESS));

    HcclMemDesc localDesc;
    HcclMemDesc remoteDesc;
    HcclMemDescs localMemDescs;
    localMemDescs.array = &localDesc;
    localMemDescs.arrayLength = 1;
    HcclMemDescs remoteMemDescs;
    remoteMemDescs.array = &remoteDesc;
    remoteMemDescs.arrayLength = 1;
    u32 actualNumOfRemote = 0;

    HcclResult ret = service->ExchangeMemDesc(1, localMemDescs, remoteMemDescs, actualNumOfRemote, "test", 10);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_TRUE(service->oneSidedConns_.find(1) != service->oneSidedConns_.end());

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, EnableMemAccess_When_ConnNotFound_Expect_ThrowLogicError)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclMemDesc remoteMemDesc;
    u32 remoteRank = 1;
    memcpy_s(&remoteMemDesc.desc[0], sizeof(remoteMemDesc.desc), &remoteRank, sizeof(u32));
    HcclMem remoteMem;

    EXPECT_THROW(service->EnableMemAccess(remoteMemDesc, remoteMem), std::logic_error);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, EnableMemAccess_When_RdmaMode_Expect_SkipIpcExchange)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->isUsedRdmaMap_[1] = true;

    MOCKER_CPP(&HcclOneSidedConn::EnableMemAccess, void(HcclOneSidedConn::*)(const HcclMemDesc&, HcclMem&))
        .stubs();

    HcclMemDesc remoteMemDesc;
    u32 remoteRank = 1;
    memcpy_s(&remoteMemDesc.desc[0], sizeof(remoteMemDesc.desc), &remoteRank, sizeof(u32));
    HcclMem remoteMem;

    service->EnableMemAccess(remoteMemDesc, remoteMem);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, EnableMemAccess_When_IpcMode_Expect_ExchangeProcessInfoAndGrant)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::VNIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, false, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->isUsedRdmaMap_[1] = false;
    service->netDevIpcCtx_ = &devContext;

    HcclMemDesc desc;
    service->localMemDescs_[1].push_back(desc);

    MOCKER(SalGetBareTgid).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedConn::ExchangeIpcProcessInfo).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedService::Grant, HcclResult(HcclOneSidedService::*)(const HcclMemDesc&, const HcclOneSidedConn::ProcessInfo&))
        .stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedConn::EnableMemAccess, void(HcclOneSidedConn::*)(const HcclMemDesc&, HcclMem&))
        .stubs();

    HcclMemDesc remoteMemDesc;
    u32 remoteRank = 1;
    memcpy_s(&remoteMemDesc.desc[0], sizeof(remoteMemDesc.desc), &remoteRank, sizeof(u32));
    HcclMem remoteMem;

    service->EnableMemAccess(remoteMemDesc, remoteMem);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, DisableMemAccess_When_ConnNotFound_Expect_ThrowLogicError)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclMemDesc remoteMemDesc;
    u32 remoteRank = 1;
    memcpy_s(&remoteMemDesc.desc[0], sizeof(remoteMemDesc.desc), &remoteRank, sizeof(u32));

    EXPECT_THROW(service->DisableMemAccess(remoteMemDesc), std::logic_error);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, DisableMemAccess_When_ConnExists_Expect_CallDisableMemAccess)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;

    MOCKER_CPP(&HcclOneSidedConn::DisableMemAccess, void(HcclOneSidedConn::*)(const HcclMemDesc&))
        .stubs();

    HcclMemDesc remoteMemDesc;
    u32 remoteRank = 1;
    memcpy_s(&remoteMemDesc.desc[0], sizeof(remoteMemDesc.desc), &remoteRank, sizeof(u32));

    service->DisableMemAccess(remoteMemDesc);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, BatchPut_When_ConnNotFound_Expect_ThrowOutOfRange)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclOneSideOpDesc desc;
    rtStream_t stream = nullptr;

    EXPECT_THROW(service->BatchPut(1, &desc, 1, stream), std::out_of_range);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, BatchPut_When_NonAicpuMode_Expect_CallBatchWrite)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;

    MOCKER_CPP(&HcclOneSidedConn::BatchWrite, void(HcclOneSidedConn::*)(const HcclOneSideOpDesc*, u32, const rtStream_t&))
        .stubs();

    HcclOneSideOpDesc desc;
    rtStream_t stream = nullptr;

    service->BatchPut(1, &desc, 1, stream);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, BatchPut_When_AicpuMode_Expect_CallOrchestrateAicpu)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->aicpuUnfoldMode_ = true;
    service->isUsedRdmaMap_[1] = true;

    MOCKER_CPP(&HcclOneSidedService::OrchestrateAicpu).stubs().will(returnValue(HCCL_SUCCESS));

    HcclOneSideOpDesc desc;
    rtStream_t stream = nullptr;

    service->BatchPut(1, &desc, 1, stream);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, BatchGet_When_ConnNotFound_Expect_ThrowOutOfRange)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclOneSideOpDesc desc;
    rtStream_t stream = nullptr;

    EXPECT_THROW(service->BatchGet(1, &desc, 1, stream), std::out_of_range);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, BatchGet_When_NonAicpuMode_Expect_CallBatchRead)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;

    MOCKER_CPP(&HcclOneSidedConn::BatchRead, void(HcclOneSidedConn::*)(const HcclOneSideOpDesc*, u32, const rtStream_t&))
        .stubs();

    HcclOneSideOpDesc desc;
    rtStream_t stream = nullptr;

    service->BatchGet(1, &desc, 1, stream);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, BatchGet_When_AicpuMode_Expect_CallOrchestrateAicpu)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->aicpuUnfoldMode_ = true;
    service->isUsedRdmaMap_[1] = true;

    MOCKER_CPP(&HcclOneSidedService::OrchestrateAicpu).stubs().will(returnValue(HCCL_SUCCESS));

    HcclOneSideOpDesc desc;
    rtStream_t stream = nullptr;

    service->BatchGet(1, &desc, 1, stream);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, CreateLinkFullmesh_When_AllRanksSucceed_Expect_Success)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);
    service->isUsedRdmaMap_[1] = true;
    service->netDevRdmaCtx_ = devCtx;

    MOCKER_CPP(&HcclOneSidedService::SetupRemoteRankInfo).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedService::InitAicpuUnfoldMode).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedService::ConnectByThread).stubs();

    HcclResult ret = service->CreateLinkFullmesh("test", 10);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, CreateLinkFullmesh_When_CreateConnectionFail_Expect_ReturnError)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    MOCKER_CPP(&HcclOneSidedService::SetupRemoteRankInfo).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedService::CreateConnection).stubs().will(returnValue(HCCL_E_INTERNAL));

    HcclResult ret = service->CreateLinkFullmesh("test", 10);
    EXPECT_EQ(ret, HCCL_E_INTERNAL);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, CreateLinkFullmesh_When_ConnectWithRemoteFail_Expect_ReturnError)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);
    service->isUsedRdmaMap_[1] = true;
    service->netDevRdmaCtx_ = devCtx;

    MOCKER_CPP(&HcclOneSidedService::SetupRemoteRankInfo).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedService::InitAicpuUnfoldMode).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedConn::ConnectWithRemote).stubs().will(returnValue(HCCL_E_INTERNAL));
    MOCKER(hrtResetDevice).stubs().will(returnValue(HCCL_SUCCESS));

    HcclResult ret = service->CreateLinkFullmesh("test", 10);
    EXPECT_EQ(ret, HCCL_E_INTERNAL);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, ExchangeMemDescFullMesh_When_AllRanksSucceed_Expect_Success)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->isUsedRdmaMap_[1] = true;

    MOCKER_CPP(&HcclOneSidedService::ExchangeMemDescByThread).stubs().will(returnValue(HCCL_SUCCESS));

    HcclResult ret = service->ExchangeMemDescFullMesh();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, ExchangeMemDescFullMesh_When_ExchangeFail_Expect_ReturnError)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->isUsedRdmaMap_[1] = true;

    MOCKER_CPP(&HcclOneSidedConn::ExchangeMemDesc, HcclResult(HcclOneSidedConn::*)(const HcclMemDescs&))
        .stubs().will(returnValue(HCCL_E_INTERNAL));
    MOCKER(hrtResetDevice).stubs().will(returnValue(HCCL_SUCCESS));

    HcclResult ret = service->ExchangeMemDescFullMesh();
    EXPECT_EQ(ret, HCCL_E_INTERNAL);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, EnableMemAccessAllRanks_When_AllConnsSucceed_Expect_Success)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;

    MOCKER_CPP(&HcclOneSidedConn::EnableMemAccess, HcclResult(HcclOneSidedConn::*)())
        .stubs().will(returnValue(HCCL_SUCCESS));

    HcclResult ret = service->EnableMemAccess();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, EnableMemAccessAllRanks_When_OneConnFail_Expect_ReturnError)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;

    MOCKER_CPP(&HcclOneSidedConn::EnableMemAccess, HcclResult(HcclOneSidedConn::*)())
        .stubs().will(returnValue(HCCL_E_INTERNAL));

    HcclResult ret = service->EnableMemAccess();
    EXPECT_EQ(ret, HCCL_E_INTERNAL);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, DisableMemAccessAllRanks_When_AllConnsSucceed_Expect_Success)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;

    MOCKER_CPP(&HcclOneSidedConn::DisableMemAccess, HcclResult(HcclOneSidedConn::*)())
        .stubs().will(returnValue(HCCL_SUCCESS));

    HcclResult ret = service->DisableMemAccess();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, DisableMemAccessAllRanks_When_OneConnFail_Expect_ReturnError)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;

    MOCKER_CPP(&HcclOneSidedConn::DisableMemAccess, HcclResult(HcclOneSidedConn::*)())
        .stubs().will(returnValue(HCCL_E_INTERNAL));

    HcclResult ret = service->DisableMemAccess();
    EXPECT_EQ(ret, HCCL_E_INTERNAL);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, Grant_When_IpcMode_Expect_GrantForAllIpcConns)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::VNIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, false, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->isUsedRdmaMap_[1] = false;

    MOCKER_CPP(&HcclOneSidedConn::GetRemoteProcessInfo).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclMemGrant).stubs().will(returnValue(HCCL_SUCCESS));

    HcclBuf buf;
    HcclResult ret = service->Grant(buf);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    GlobalMockObject::verify();
}

TEST_F(OneSidedUt, Grant_When_GetRemoteProcessInfoFail_Expect_ReturnError)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::VNIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, false, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->isUsedRdmaMap_[1] = false;

    MOCKER_CPP(&HcclOneSidedConn::GetRemoteProcessInfo).stubs().will(returnValue(HCCL_E_INTERNAL));

    HcclBuf buf;
    HcclResult ret = service->Grant(buf);
    EXPECT_EQ(ret, HCCL_E_INTERNAL);

    GlobalMockObject::verify();
}

// ======================== 多线程用例 ========================
// 以下用例结合commit 184561a2为oneSidedConns_引入的shared_mutex保护，
// 在多线程并发访问oneSidedConns_的场景下验证读读、写写、读写均执行无误。

// 并发读：多线程同时调用BatchPut/BatchGet，验证shared_lock读读并发无数据竞争
TEST_F(OneSidedUt, MultiThread_BatchPutAndGet_When_ConcurrentReaders_Expect_AllSucceed)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;

    MOCKER_CPP(&HcclOneSidedConn::BatchWrite, void(HcclOneSidedConn::*)(const HcclOneSideOpDesc*, u32, const rtStream_t&))
        .stubs();
    MOCKER_CPP(&HcclOneSidedConn::BatchRead, void(HcclOneSidedConn::*)(const HcclOneSideOpDesc*, u32, const rtStream_t&))
        .stubs();

    constexpr u32 THREAD_NUM = 4U;
    constexpr u32 ITER_NUM = 20U;
    std::atomic<bool> noException(true);
    std::vector<std::thread> threads;
    threads.reserve(THREAD_NUM);
    for (u32 i = 0; i < THREAD_NUM; ++i) {
        threads.emplace_back([&service, &noException]() {
            HcclOneSideOpDesc desc;
            rtStream_t stream = nullptr;
            try {
                for (u32 j = 0; j < ITER_NUM; ++j) {
                    service->BatchPut(1, &desc, 1, stream);
                    service->BatchGet(1, &desc, 1, stream);
                }
            } catch (...) {
                noException.store(false, std::memory_order_relaxed);
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }

    EXPECT_TRUE(noException.load());

    GlobalMockObject::verify();
}

// 并发读：多线程同时调用EnableMemAccess/DisableMemAccess(单rank重载)，验证shared_lock读读并发无数据竞争
TEST_F(OneSidedUt, MultiThread_EnableAndDisableMemAccess_When_ConcurrentReaders_Expect_AllSucceed)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->isUsedRdmaMap_[1] = true;

    MOCKER_CPP(&HcclOneSidedConn::EnableMemAccess, void(HcclOneSidedConn::*)(const HcclMemDesc&, HcclMem&))
        .stubs();
    MOCKER_CPP(&HcclOneSidedConn::DisableMemAccess, void(HcclOneSidedConn::*)(const HcclMemDesc&))
        .stubs();

    HcclMemDesc remoteMemDesc;
    u32 remoteRank = 1;
    memcpy_s(&remoteMemDesc.desc[0], sizeof(remoteMemDesc.desc), &remoteRank, sizeof(u32));

    constexpr u32 THREAD_NUM = 4U;
    constexpr u32 ITER_NUM = 20U;
    std::atomic<bool> noException(true);
    std::vector<std::thread> threads;
    threads.reserve(THREAD_NUM);
    for (u32 i = 0; i < THREAD_NUM; ++i) {
        threads.emplace_back([&service, &remoteMemDesc, &noException]() {
            HcclMem remoteMem;
            try {
                for (u32 j = 0; j < ITER_NUM; ++j) {
                    service->EnableMemAccess(remoteMemDesc, remoteMem);
                    service->DisableMemAccess(remoteMemDesc);
                }
            } catch (...) {
                noException.store(false, std::memory_order_relaxed);
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }

    EXPECT_TRUE(noException.load());

    GlobalMockObject::verify();
}

// 并发写：多线程同时调用ExchangeMemDesc向oneSidedConns_插入不同rank的连接，
// 验证unique_lock写写互斥，无数据竞争且全部插入成功
TEST_F(OneSidedUt, MultiThread_ExchangeMemDesc_When_ConcurrentWriters_Expect_AllConnsInserted)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    RankInfo_t rankInfo2;
    rankInfo2.rankId = 2;
    RankInfo_t rankInfo3;
    rankInfo3.rankId = 3;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    rankTable.rankList.push_back(rankInfo2);
    rankTable.rankList.push_back(rankInfo3);
    service->Config(dispatcher, localRankInfo, &rankTable);
    service->isUsedRdmaMap_[1] = true;
    service->isUsedRdmaMap_[2] = true;
    service->isUsedRdmaMap_[3] = true;
    service->netDevRdmaCtx_ = devCtx;

    MOCKER_CPP(&HcclOneSidedService::SetupRemoteRankInfo).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedService::InitAicpuUnfoldMode).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedConn::Connect).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedConn::ExchangeMemDesc, HcclResult(HcclOneSidedConn::*)(const HcclMemDescs&, HcclMemDescs&, u32&))
        .stubs().will(returnValue(HCCL_SUCCESS));

    constexpr u32 THREAD_NUM = 3U;
    std::atomic<u32> successCnt(0);
    std::vector<std::thread> threads;
    threads.reserve(THREAD_NUM);
    for (u32 rank = 1; rank <= THREAD_NUM; ++rank) {
        threads.emplace_back([&service, rank, &successCnt]() {
            HcclMemDesc localDesc;
            HcclMemDesc remoteDesc;
            HcclMemDescs localMemDescs;
            localMemDescs.array = &localDesc;
            localMemDescs.arrayLength = 1;
            HcclMemDescs remoteMemDescs;
            remoteMemDescs.array = &remoteDesc;
            remoteMemDescs.arrayLength = 1;
            u32 actualNumOfRemote = 0;
            HcclResult ret = service->ExchangeMemDesc(rank, localMemDescs, remoteMemDescs, actualNumOfRemote, "test", 10);
            if (ret == HCCL_SUCCESS) {
                successCnt.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }

    EXPECT_EQ(successCnt.load(), THREAD_NUM);
    EXPECT_TRUE(service->oneSidedConns_.find(1) != service->oneSidedConns_.end());
    EXPECT_TRUE(service->oneSidedConns_.find(2) != service->oneSidedConns_.end());
    EXPECT_TRUE(service->oneSidedConns_.find(3) != service->oneSidedConns_.end());

    GlobalMockObject::verify();
}

// 读写混合：一个线程通过ExchangeMemDesc写入插入新连接，多个线程并发BatchPut读取已有连接，
// 验证unique_lock与shared_lock读写互斥，无数据竞争
TEST_F(OneSidedUt, MultiThread_ExchangeMemDescMixedWithBatchPut_When_ConcurrentReadWrite_Expect_AllSucceed)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    RankInfo_t rankInfo2;
    rankInfo2.rankId = 2;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    rankTable.rankList.push_back(rankInfo2);
    service->Config(dispatcher, localRankInfo, &rankTable);

    // 预置rank 1连接供读线程使用
    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->isUsedRdmaMap_[1] = true;
    service->isUsedRdmaMap_[2] = true;
    service->netDevRdmaCtx_ = devCtx;

    MOCKER_CPP(&HcclOneSidedService::SetupRemoteRankInfo).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedService::InitAicpuUnfoldMode).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedConn::Connect).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedConn::ExchangeMemDesc, HcclResult(HcclOneSidedConn::*)(const HcclMemDescs&, HcclMemDescs&, u32&))
        .stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedConn::BatchWrite, void(HcclOneSidedConn::*)(const HcclOneSideOpDesc*, u32, const rtStream_t&))
        .stubs();

    constexpr u32 READER_NUM = 3U;
    constexpr u32 ITER_NUM = 20U;
    std::atomic<bool> noException(true);
    std::atomic<bool> writerOk(true);
    std::vector<std::thread> threads;

    // 写线程：反复ExchangeMemDesc插入/复用rank 2连接
    threads.emplace_back([&service, &noException, &writerOk]() {
        HcclMemDesc localDesc;
        HcclMemDesc remoteDesc;
        HcclMemDescs localMemDescs;
        localMemDescs.array = &localDesc;
        localMemDescs.arrayLength = 1;
        HcclMemDescs remoteMemDescs;
        remoteMemDescs.array = &remoteDesc;
        remoteMemDescs.arrayLength = 1;
        u32 actualNumOfRemote = 0;
        try {
            for (u32 j = 0; j < ITER_NUM; ++j) {
                if (service->ExchangeMemDesc(2, localMemDescs, remoteMemDescs, actualNumOfRemote, "test", 10) != HCCL_SUCCESS) {
                    writerOk.store(false, std::memory_order_relaxed);
                }
            }
        } catch (...) {
            noException.store(false, std::memory_order_relaxed);
        }
    });
    // 读线程：并发BatchPut读取rank 1连接
    for (u32 i = 0; i < READER_NUM; ++i) {
        threads.emplace_back([&service, &noException]() {
            HcclOneSideOpDesc desc;
            rtStream_t stream = nullptr;
            try {
                for (u32 j = 0; j < ITER_NUM; ++j) {
                    service->BatchPut(1, &desc, 1, stream);
                }
            } catch (...) {
                noException.store(false, std::memory_order_relaxed);
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }

    EXPECT_TRUE(noException.load());
    EXPECT_TRUE(writerOk.load());
    EXPECT_TRUE(service->oneSidedConns_.find(2) != service->oneSidedConns_.end());

    GlobalMockObject::verify();
}

// 并发读(全rank遍历)：多线程同时调用EnableMemAccess()/DisableMemAccess()(无参重载)，
// 验证遍历oneSidedConns_时shared_lock读读并发无数据竞争
TEST_F(OneSidedUt, MultiThread_EnableAndDisableMemAccessAllRanks_When_ConcurrentCalls_Expect_AllSucceed)
{
    unique_ptr<HcclSocketManager> socketManager = std::make_unique<HcclSocketManager>(NICDeployment::NIC_DEPLOYMENT_DEVICE, 0, 0, 0);
    unique_ptr<NotifyPool> notifyPool = std::make_unique<NotifyPool>();
    CommConfig commConfig;
    NetDevContext devContext;
    devContext.nicType_ = NicType::DEVICE_NIC_TYPE;
    devContext.localIpcRmaBufferMgr_ = std::make_shared<LocalIpcRmaBufferMgr>();
    devContext.localRdmaRmaBufferMgr_ = std::make_shared<LocalRdmaRmaBufferMgr>();
    HcclNetDevCtx devCtx = &devContext;
    unique_ptr<HcclOneSidedService> service = std::make_unique<HcclOneSidedService>(socketManager, notifyPool, commConfig);

    HcclDispatcher dispatcher = &notifyPool;
    HcclRankLinkInfo localRankInfo{};
    localRankInfo.userRank = 0;
    RankTable_t rankTable{};
    RankInfo_t rankInfo0;
    rankInfo0.rankId = 0;
    RankInfo_t rankInfo1;
    rankInfo1.rankId = 1;
    RankInfo_t rankInfo2;
    rankInfo2.rankId = 2;
    RankInfo_t rankInfo3;
    rankInfo3.rankId = 3;
    rankTable.rankList.push_back(rankInfo0);
    rankTable.rankList.push_back(rankInfo1);
    rankTable.rankList.push_back(rankInfo2);
    rankTable.rankList.push_back(rankInfo3);
    service->Config(dispatcher, localRankInfo, &rankTable);

    HcclRankLinkInfo localLinkInfo {};
    HcclRankLinkInfo remoteLinkInfo {};
    remoteLinkInfo.userRank = 1;
    shared_ptr<HcclOneSidedConn> connPtr = make_shared<HcclOneSidedConn>(devCtx, localLinkInfo, remoteLinkInfo,
        service->socketManager_, service->notifyPool_, service->dispatcher_, true, 0U, 0U);
    service->oneSidedConns_[1] = connPtr;
    service->oneSidedConns_[2] = connPtr;
    service->oneSidedConns_[3] = connPtr;

    MOCKER_CPP(&HcclOneSidedConn::EnableMemAccess, HcclResult(HcclOneSidedConn::*)())
        .stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&HcclOneSidedConn::DisableMemAccess, HcclResult(HcclOneSidedConn::*)())
        .stubs().will(returnValue(HCCL_SUCCESS));

    constexpr u32 THREAD_NUM = 4U;
    constexpr u32 ITER_NUM = 10U;
    std::atomic<bool> allSuccess(true);
    std::vector<std::thread> threads;
    threads.reserve(THREAD_NUM);
    for (u32 i = 0; i < THREAD_NUM; ++i) {
        threads.emplace_back([&service, &allSuccess]() {
            for (u32 j = 0; j < ITER_NUM; ++j) {
                if (service->EnableMemAccess() != HCCL_SUCCESS || service->DisableMemAccess() != HCCL_SUCCESS) {
                    allSuccess.store(false, std::memory_order_relaxed);
                }
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }

    EXPECT_TRUE(allSuccess.load());

    GlobalMockObject::verify();
}
