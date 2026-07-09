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

#include "hccl/base.h"
#include <hccl/hccl_types.h>
#include "llt_hccl_stub_pub.h"
#include "dlra_function.h"

#define private public
#define protected public

#include "hccl_alg.h"
#include "hccl_impl.h"
#include "hccl_communicator.h"
#include "hccl_comm_pub.h"
#include "comm_impl.h"
#include "alg_template_base_pub.h"
#include "coll_comm_executor.h"
#include "coll_batch_send_recv_executor.h"
#include "coll_batch_send_recv_group_executor.h"
#include "dispatcher_pub.h"
#include "comm_factory.h"
#include "externalinput.h"
#include "workflow_pub.h"

#undef private
#undef protected

using namespace std;
using namespace hccl;

class CollBatchSendRecvGroupExecutorTest : public testing::Test
{
protected:
    static HcclDispatcher dispatcherPtr;
    static DispatcherPub *dispatcher;
    static void SetUpTestCase()
    {
        s32 ret = HcclDispatcherInit(DispatcherType::DISPATCHER_NORMAL, 0, &dispatcherPtr);
        if (ret != HCCL_SUCCESS) return;
        if (dispatcherPtr == nullptr) return;
        dispatcher = reinterpret_cast<DispatcherPub*>(dispatcherPtr);
        DlRaFunction::GetInstance().DlRaFunctionInit();
        std::cout << "CollBatchSendRecvGroupExecutorTest SetUP" << std::endl;
    }
    static void TearDownTestCase()
    {
        if (dispatcherPtr != nullptr) {
            s32 ret = HcclDispatcherDestroy(dispatcherPtr);
            EXPECT_EQ(ret, HCCL_SUCCESS);
            dispatcherPtr = nullptr;
            dispatcher = nullptr;
        }
        std::cout << "CollBatchSendRecvGroupExecutorTest TearDown" << std::endl;
    }
    virtual void SetUp()
    {
        s32 portNum = -1;
        MOCKER(hrtGetHccsPortNum)
            .stubs()
            .with(mockcpp::any(), outBound(portNum))
            .will(returnValue(HCCL_SUCCESS));
        MOCKER_CPP(&HcclCommunicator::InitPreResource)
            .stubs()
            .will(returnValue(HCCL_SUCCESS));
        MOCKER(hrtProfRegisterCtrlCallback)
            .stubs()
            .with(mockcpp::any())
            .will(returnValue(HCCL_SUCCESS));
        std::cout << "A Test SetUP" << std::endl;
    }
    virtual void TearDown()
    {
        GlobalMockObject::verify();
        std::cout << "A Test TearDown" << std::endl;
    }
};

HcclDispatcher CollBatchSendRecvGroupExecutorTest::dispatcherPtr = nullptr;
DispatcherPub *CollBatchSendRecvGroupExecutorTest::dispatcher = nullptr;

// 构造2 rank(2 server, 910)测试参数
static void TestConstructParam(HcclCommParams &params, RankTable_t &rankTable)
{
    string commId = "comm ";
    memcpy_s(params.id.internal, HCCL_ROOT_INFO_BYTES, commId.c_str(), commId.length() + 1);
    params.rank = 0;
    params.totalRanks = 2;
    params.isHeterogComm = false;
    params.logicDevId = 0;
    params.commWorkMode = WorkMode::HCCL_MODE_NORMAL;
    params.deviceType = DevType::DEV_TYPE_910;

    rankTable.collectiveId = "192.168.0.101-8000-8001";
    vector<RankInfo_t> rankVec(2);
    rankVec[0].rankId = 0;
    rankVec[0].deviceInfo.devicePhyId = 0;
    HcclIpAddress ipAddr1(1694542016);
    rankVec[0].deviceInfo.deviceIp.push_back(ipAddr1);
    rankVec[0].serverIdx = 0;
    rankVec[0].serverId = "192.168.0.101";
    rankVec[1].rankId = 1;
    rankVec[1].deviceInfo.devicePhyId = 0;
    HcclIpAddress ipAddr2(1711319232);
    rankVec[1].deviceInfo.deviceIp.push_back(ipAddr2);
    rankVec[1].serverIdx = 1;
    rankVec[1].serverId = "192.168.0.102";
    rankTable.rankList.assign(rankVec.begin(), rankVec.end());
    rankTable.deviceNum = 2;
    rankTable.serverNum = 2;
}

// 初始化communicator并创建executor的辅助宏, 减少重复代码
#define SETUP_EXECUTOR()                                                                          \
    MOCKER_CPP(&HcclCommunicator::InitRaResource)                                                \
        .stubs()                                                                                  \
        .with(mockcpp::any())                                                                     \
        .will(returnValue(HCCL_SUCCESS));                                                         \
    HcclResult ret = HCCL_SUCCESS;                                                                \
    HcclCommParams params;                                                                        \
    RankTable_t rankTable;                                                                        \
    TestConstructParam(params, rankTable);                                                        \
    std::unique_ptr<HcclCommunicator> implBase(new (std::nothrow) HcclCommunicator());            \
    ret = implBase->Init(params, rankTable);                                                      \
    EXPECT_EQ(ret, HCCL_SUCCESS);                                                                 \
    std::shared_ptr<AlgConfigurator> algConfigurator = implBase->implAlg_->algConfigurator_;      \
    std::unique_ptr<hcclImpl> &impl = implBase->implAlg_->pimpl_;                                 \
    (void) SetWorkflowMode(HcclWorkflowMode::HCCL_WORKFLOW_MODE_OPS_KERNEL_INFO_LIB);             \
    std::unique_ptr<TopoMatcher> &topoMatcher = implBase->implAlg_->topoMatcher_;                 \
    topoMatcher->topoInfo_.deviceLogicId = 0;                                                    \
    topoMatcher->topoInfo_.deviceType = DevType::DEV_TYPE_910;                                    \
    topoMatcher->topoInfo_.topoType = TopoType::TOPO_TYPE_8P_RING;                               \
    CollBatchSendRecvGroupExecutor* executor =                                                    \
        new CollBatchSendRecvGroupExecutor(impl->dispatcher_, topoMatcher);

/* ============================ Orchestrate 端到端测试 ============================ */

// 验证rankSize==1时Orchestrate走自发自收快速返回路径
TEST_F(CollBatchSendRecvGroupExecutorTest, orchestrate_single_rank_self_sendrecv_returns_success)
{
    SETUP_EXECUTOR();

    MOCKER(HcclD2DMemcpyAsync).stubs().will(returnValue(HCCL_SUCCESS));

    // 构造自发自收任务 (remoteRank == userRank == 0)
    u8 sendBuf[1024];
    u8 recvBuf[1024];
    HcclSendRecvItem sendRecvItems[2] = {
        {HcclSendRecvType::HCCL_SEND, sendBuf, 256, HcclDataType::HCCL_DATA_TYPE_FP32, 0},
        {HcclSendRecvType::HCCL_RECV, recvBuf, 256, HcclDataType::HCCL_DATA_TYPE_FP32, 0}
    };

    OpParam opParam;
    opParam.tag = "test_single_rank";
    opParam.opType = HcclCMDType::HCCL_CMD_BATCH_SEND_RECV;
    opParam.BatchSendRecvDataDes.sendRecvItemsPtr = sendRecvItems;
    opParam.BatchSendRecvDataDes.itemNum = 2;
    opParam.stream = Stream(StreamType::STREAM_TYPE_ONLINE);

    // 单rank: totalRanks=1
    const_cast<u32&>(executor->topoAttr_.userRankSize) = 1;

    AlgResourceRequest resourceRequest;
    AlgResourceResponse resourceResponse;
    ret = executor->CalcResRequest(opParam, resourceRequest);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    implBase->AllocAlgResource(opParam.tag, HcclCMDType::HCCL_CMD_BATCH_SEND_RECV, opParam,
        resourceRequest, resourceResponse);

    DeviceMem inputMem = DeviceMem::alloc(512 * 1024);
    DeviceMem outputMem = DeviceMem::alloc(64 * 1024);
    resourceResponse.cclInputMem = inputMem;
    resourceResponse.cclOutputMem = outputMem;

    ret = executor->Orchestrate(opParam, resourceResponse);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    delete executor;
}

// 验证rankSize>1且全部为自发自收任务时, Orchestrate走完整流程但通信为空
TEST_F(CollBatchSendRecvGroupExecutorTest, orchestrate_multi_rank_all_self_tasks_returns_success)
{
    SETUP_EXECUTOR();

    MOCKER(HcclD2DMemcpyAsync).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(LaunchTaskExtend).stubs().will(returnValue(HCCL_SUCCESS));

    // 构造自发自收任务 (remoteRank == userRank == 0), rankSize==2
    u8 sendBuf[1024];
    u8 recvBuf[1024];
    HcclSendRecvItem sendRecvItems[2] = {
        {HcclSendRecvType::HCCL_SEND, sendBuf, 256, HcclDataType::HCCL_DATA_TYPE_FP32, 0},
        {HcclSendRecvType::HCCL_RECV, recvBuf, 256, HcclDataType::HCCL_DATA_TYPE_FP32, 0}
    };

    OpParam opParam;
    opParam.tag = "test_multi_rank_self";
    opParam.opType = HcclCMDType::HCCL_CMD_BATCH_SEND_RECV;
    opParam.BatchSendRecvDataDes.sendRecvItemsPtr = sendRecvItems;
    opParam.BatchSendRecvDataDes.itemNum = 2;
    opParam.stream = Stream(StreamType::STREAM_TYPE_ONLINE);

    AlgResourceRequest resourceRequest;
    AlgResourceResponse resourceResponse;
    ret = executor->CalcResRequest(opParam, resourceRequest);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    implBase->AllocAlgResource(opParam.tag, HcclCMDType::HCCL_CMD_BATCH_SEND_RECV, opParam,
        resourceRequest, resourceResponse);

    DeviceMem inputMem = DeviceMem::alloc(512 * 1024);
    DeviceMem outputMem = DeviceMem::alloc(64 * 1024);
    resourceResponse.cclInputMem = inputMem;
    resourceResponse.cclOutputMem = outputMem;

    ret = executor->Orchestrate(opParam, resourceResponse);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    delete executor;
}

/* ============================ CalcStreamNum 单元测试 ============================ */

// 验证rankSize==1时CalcStreamNum返回0
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_stream_num_single_rank_returns_zero)
{
    SETUP_EXECUTOR();

    const_cast<u32&>(executor->topoAttr_.userRankSize) = 1;

    u32 streamNum = 0;
    ret = executor->CalcStreamNum(streamNum);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(streamNum, 0u);
    EXPECT_EQ(executor->sendStreamNum_, 0u);
    EXPECT_EQ(executor->recvStreamNum_, 0u);

    delete executor;
}

// 验证rankSize>1时CalcStreamNum返回 sendStreamNum + recvStreamNum + RDMA_STREAM_NUM
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_stream_num_multi_rank_returns_correct_number)
{
    SETUP_EXECUTOR();

    const_cast<u32&>(executor->topoAttr_.userRankSize) = 2;

    u32 streamNum = 0;
    ret = executor->CalcStreamNum(streamNum);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    // sendStreamNum(8) + recvStreamNum(8) + RDMA_STREAM_NUM(2) = 18
    EXPECT_EQ(streamNum, GROUP_MAX_CONCURRENT * 2 + 2u);
    EXPECT_EQ(executor->sendStreamNum_, GROUP_MAX_CONCURRENT);
    EXPECT_EQ(executor->recvStreamNum_, GROUP_MAX_CONCURRENT);

    delete executor;
}

/* ============================ OrganizeSendItemByStream / OrganizeRecvItemByStream 单元测试 ============================ */

// 验证send item按 remoteRank % sendStreamNum 分发到各从流
TEST_F(CollBatchSendRecvGroupExecutorTest, organize_send_item_by_stream_distributes_by_stream)
{
    SETUP_EXECUTOR();

    executor->sendStreamNum_ = 4;

    u8 buf[6][128];
    HcclSendRecvItem items[6];
    for (u32 i = 0; i < 6; i++) {
        items[i].sendRecvType = HcclSendRecvType::HCCL_SEND;
        items[i].buf = buf[i];
        items[i].count = 32;
        items[i].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
        items[i].remoteRank = i;
        executor->sendDeque_.push_back(&items[i]);
    }

    ret = executor->OrganizeSendItemByStream();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    EXPECT_EQ(executor->sendQueueBySendstream_.size(), 4u);
    // remoteRank % 4: rank0->stream0, rank1->stream1, rank2->stream2, rank3->stream3, rank4->stream0, rank5->stream1
    EXPECT_EQ(executor->sendQueueBySendstream_[0].size(), 2u);
    EXPECT_EQ(executor->sendQueueBySendstream_[1].size(), 2u);
    EXPECT_EQ(executor->sendQueueBySendstream_[2].size(), 1u);
    EXPECT_EQ(executor->sendQueueBySendstream_[3].size(), 1u);
    EXPECT_TRUE(executor->sendDeque_.empty());

    delete executor;
}

// 验证recv item按 remoteRank % recvStreamNum 分发到各从流
TEST_F(CollBatchSendRecvGroupExecutorTest, organize_recv_item_by_stream_distributes_by_stream)
{
    SETUP_EXECUTOR();

    executor->recvStreamNum_ = 4;

    u8 buf[6][128];
    HcclSendRecvItem items[6];
    for (u32 i = 0; i < 6; i++) {
        items[i].sendRecvType = HcclSendRecvType::HCCL_RECV;
        items[i].buf = buf[i];
        items[i].count = 32;
        items[i].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
        items[i].remoteRank = i;
        executor->recvDeque_.push_back(&items[i]);
    }

    ret = executor->OrganizeRecvItemByStream();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    EXPECT_EQ(executor->recvQueueByRecvstream_.size(), 4u);
    EXPECT_EQ(executor->recvQueueByRecvstream_[0].size(), 2u);
    EXPECT_EQ(executor->recvQueueByRecvstream_[1].size(), 2u);
    EXPECT_EQ(executor->recvQueueByRecvstream_[2].size(), 1u);
    EXPECT_EQ(executor->recvQueueByRecvstream_[3].size(), 1u);
    EXPECT_TRUE(executor->recvDeque_.empty());

    delete executor;
}

/* ============================ IsRemoteRankRdma 单元测试 ============================ */

// 验证pod范围内的rank为SDMA(false), pod范围外的rank为RDMA(true)
TEST_F(CollBatchSendRecvGroupExecutorTest, is_remote_rank_rdma_returns_correct_result)
{
    SETUP_EXECUTOR();

    executor->podStartRank_ = 2;
    executor->podEndRank_ = 5;

    EXPECT_FALSE(executor->IsRemoteRankRdma(2));
    EXPECT_FALSE(executor->IsRemoteRankRdma(3));
    EXPECT_FALSE(executor->IsRemoteRankRdma(4));
    EXPECT_FALSE(executor->IsRemoteRankRdma(5));

    EXPECT_TRUE(executor->IsRemoteRankRdma(0));
    EXPECT_TRUE(executor->IsRemoteRankRdma(1));
    EXPECT_TRUE(executor->IsRemoteRankRdma(6));
    EXPECT_TRUE(executor->IsRemoteRankRdma(7));

    delete executor;
}

/* ============================ GetNextDstRank / GetPreSrcRank 单元测试 ============================ */

// 验证send方向: 沿rank id递增环绕遍历, 跳过本pod
TEST_F(CollBatchSendRecvGroupExecutorTest, get_next_dst_rank_traverses_forward_skipping_pod)
{
    SETUP_EXECUTOR();

    executor->podStartRank_ = 0;
    executor->devNumInlocalPod_ = 4;
    const_cast<u32&>(executor->topoAttr_.userRankSize) = 8;

    u32 curDstRank = 4;
    EXPECT_EQ(executor->GetNextDstRank(curDstRank), 4u);
    EXPECT_EQ(executor->GetNextDstRank(curDstRank), 5u);
    EXPECT_EQ(executor->GetNextDstRank(curDstRank), 6u);
    EXPECT_EQ(executor->GetNextDstRank(curDstRank), 7u);
    // 环绕: curDstRank=8%8=0, 0==podStartRank_, 跳到0+4=4
    EXPECT_EQ(executor->GetNextDstRank(curDstRank), 4u);

    delete executor;
}

// 验证recv方向: 沿rank id递减环绕遍历, 跳过本pod
TEST_F(CollBatchSendRecvGroupExecutorTest, get_pre_src_rank_traverses_backward_skipping_pod)
{
    SETUP_EXECUTOR();

    executor->podStartRank_ = 0;
    executor->devNumInlocalPod_ = 4;
    const_cast<u32&>(executor->topoAttr_.userRankSize) = 8;

    u32 curSrcRank = 4;
    EXPECT_EQ(executor->GetPreSrcRank(curSrcRank), 4u);
    // curSrcRank=3 == podStart_+devNum-1=3, 跳到(3+8-4)%8=7
    EXPECT_EQ(executor->GetPreSrcRank(curSrcRank), 7u);
    EXPECT_EQ(executor->GetPreSrcRank(curSrcRank), 6u);
    EXPECT_EQ(executor->GetPreSrcRank(curSrcRank), 5u);

    delete executor;
}

/* ============================ CalcPingPongHalfSize 单元测试 ============================ */

// 验证ping-pong半区大小与RDMA slot大小的计算
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_ping_pong_half_size_calculates_correct_size)
{
    SETUP_EXECUTOR();

    AlgResourceResponse algResp;
    DeviceMem inputMem = DeviceMem::alloc(512 * 1024);
    DeviceMem outputMem = DeviceMem::alloc(64 * 1024);
    algResp.cclInputMem = inputMem;
    algResp.cclOutputMem = outputMem;
    executor->algResResp_ = &algResp;

    ret = executor->CalcPingPongHalfSize();
    EXPECT_EQ(ret, HCCL_SUCCESS);
    // bufferSliceSize_ = 512*1024 / 16384 / 16 * 16384 = 32768
    EXPECT_EQ(executor->bufferSliceSize_, 32768u);
    // rdmaDataBlockSize_ = 64*1024 / 16384 / 2 * 16384 = 32768
    EXPECT_EQ(executor->rdmaDataBlockSize_, 32768u);

    delete executor;
}

/* ============================ CalcSendLoopMaxCount / CalcRecvLoopMaxCount 单元测试 ============================ */

// 验证CalcSendLoopMaxCount返回 bufferSliceSize_ / unitSize
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_send_loop_max_count_returns_correct_count)
{
    SETUP_EXECUTOR();

    executor->bufferSliceSize_ = 32768;
    EXPECT_EQ(executor->CalcSendLoopMaxCount(4), 32768u / 4u);
    EXPECT_EQ(executor->CalcSendLoopMaxCount(2), 32768u / 2u);

    delete executor;
}

// 验证CalcRecvLoopMaxCount返回 bufferSliceSize_ / unitSize
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_recv_loop_max_count_returns_correct_count)
{
    SETUP_EXECUTOR();

    executor->bufferSliceSize_ = 32768;
    EXPECT_EQ(executor->CalcRecvLoopMaxCount(4), 32768u / 4u);

    delete executor;
}
