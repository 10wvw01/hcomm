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

/* ============================ OrderRdmaSlices 单元测试 ============================ */

// 验证send方向按前向递增遍历跨pod rank，跳过无任务的对端
TEST_F(CollBatchSendRecvGroupExecutorTest, order_rdma_slices_send_skips_ranks_without_tasks)
{
    SETUP_EXECUTOR();

    // userRank=0, pod=[0,3], devNumInlocalPod=4, RDMA ranks=[4,5,6,7]
    const_cast<u32&>(executor->topoAttr_.userRankSize) = 8;
    executor->devNumInlocalPod_ = 4;
    executor->podStartRank_ = 0;
    executor->podEndRank_ = 3;

    u8 buf[4][64];
    std::map<u32, std::deque<CollBatchSendRecvGroupExecutor::SendRecvSlice>> byRank;
    // Only ranks 4 and 6 have tasks; ranks 5 and 7 have no tasks
    byRank[4].emplace_back(buf[0], 32, 4, true);
    byRank[4].emplace_back(buf[1], 16, 4, true);
    byRank[6].emplace_back(buf[2], 128, 6, true);

    std::deque<CollBatchSendRecvGroupExecutor::SendRecvSlice> out;
    executor->OrderRdmaSlices(true, byRank, out);

    // Send方向: startRank=(0+4)%8=4 → rank4有任务→输出rank4的两个slice
    //            然后GetNextDstRank: rank5(跳过), rank6有任务→输出rank6的一个slice
    //            然后GetNextDstRank: rank7(跳过), 环绕到rank4(但总共4个RDMA rank, 遍历4次后结束)
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[0].remoteRank, 4u);
    EXPECT_EQ(out[0].size, 32u);
    EXPECT_EQ(out[1].remoteRank, 4u);
    EXPECT_EQ(out[1].size, 16u);
    EXPECT_EQ(out[2].remoteRank, 6u);
    EXPECT_EQ(out[2].size, 128u);

    delete executor;
}

// 验证recv方向按后向递减遍历跨pod rank，跳过无任务的对端
TEST_F(CollBatchSendRecvGroupExecutorTest, order_rdma_slices_recv_skips_ranks_without_tasks)
{
    SETUP_EXECUTOR();

    // userRank=0, pod=[0,3], devNumInlocalPod=4, RDMA ranks=[4,5,6,7]
    const_cast<u32&>(executor->topoAttr_.userRankSize) = 8;
    executor->devNumInlocalPod_ = 4;
    executor->podStartRank_ = 0;
    executor->podEndRank_ = 3;

    u8 buf[4][64];
    std::map<u32, std::deque<CollBatchSendRecvGroupExecutor::SendRecvSlice>> byRank;
    // Only ranks 5 and 7 have tasks; ranks 4 and 6 have no tasks
    byRank[5].emplace_back(buf[0], 64, 5, true);
    byRank[7].emplace_back(buf[1], 32, 7, true);
    byRank[7].emplace_back(buf[2], 48, 7, true);

    std::deque<CollBatchSendRecvGroupExecutor::SendRecvSlice> out;
    executor->OrderRdmaSlices(false, byRank, out);

    // Recv方向: startRank=(0+8-4)%8=4 → GetPreSrcRank: rank7有任务→输出rank7的两个slice
    //            然后GetPreSrcRank: rank6(跳过), rank5有任务→输出rank5的一个slice
    //            然后GetPreSrcRank: rank4(跳过)
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[0].remoteRank, 7u);
    EXPECT_EQ(out[0].size, 32u);
    EXPECT_EQ(out[1].remoteRank, 7u);
    EXPECT_EQ(out[1].size, 48u);
    EXPECT_EQ(out[2].remoteRank, 5u);
    EXPECT_EQ(out[2].size, 64u);

    delete executor;
}

// 验证OrderRdmaSlices在byRank为空时不崩溃
TEST_F(CollBatchSendRecvGroupExecutorTest, order_rdma_slices_empty_by_rank_returns_empty)
{
    SETUP_EXECUTOR();

    const_cast<u32&>(executor->topoAttr_.userRankSize) = 8;
    executor->devNumInlocalPod_ = 4;
    executor->podStartRank_ = 0;
    executor->podEndRank_ = 3;

    std::map<u32, std::deque<CollBatchSendRecvGroupExecutor::SendRecvSlice>> byRank;
    std::deque<CollBatchSendRecvGroupExecutor::SendRecvSlice> out;

    executor->OrderRdmaSlices(true, byRank, out);
    EXPECT_TRUE(out.empty());

    executor->OrderRdmaSlices(false, byRank, out);
    EXPECT_TRUE(out.empty());

    delete executor;
}

/* ============================ CalcStreamTaskStatus 单元测试 ============================ */

// 验证所有流为空时CalcStreamTaskStatus返回全零
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_stream_task_status_all_empty_returns_zero)
{
    SETUP_EXECUTOR();

    executor->sendStreamNum_ = 4;
    executor->recvStreamNum_ = 4;
    executor->sendDataSlicesBySendStream_.resize(4);
    executor->recvDataSlicesByRecvStream_.resize(4);

    u32 nonEmptySendStream = 0;
    u32 nonEmptyRecvStream = 0;
    ret = executor->CalcStreamTaskStatus(nonEmptySendStream, nonEmptyRecvStream);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    EXPECT_EQ(nonEmptySendStream, 0u);
    EXPECT_EQ(nonEmptyRecvStream, 0u);
    EXPECT_EQ(executor->sendStreamHasTask_.size(), 4u);
    EXPECT_EQ(executor->recvStreamHasTask_.size(), 4u);
    EXPECT_FALSE(executor->rdmaSendHasTask_);
    EXPECT_FALSE(executor->rdmaRecvHasTask_);
    for (u32 i = 0; i < 4; i++) {
        EXPECT_FALSE(executor->sendStreamHasTask_[i]);
        EXPECT_FALSE(executor->recvStreamHasTask_[i]);
    }

    delete executor;
}

// 验证混合SDMA和RDMA任务时CalcStreamTaskStatus正确统计
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_stream_task_status_mixed_sdma_rdma)
{
    SETUP_EXECUTOR();

    executor->sendStreamNum_ = 4;
    executor->recvStreamNum_ = 4;
    executor->sendDataSlicesBySendStream_.resize(4);
    executor->recvDataSlicesByRecvStream_.resize(4);

    u8 buf[4][64];
    // 向send stream 0和2添加SDMA slice
    executor->sendDataSlicesBySendStream_[0].emplace_back(buf[0], 32, 0, false);
    executor->sendDataSlicesBySendStream_[2].emplace_back(buf[1], 64, 2, false);
    // 向recv stream 1添加SDMA slice
    executor->recvDataSlicesByRecvStream_[1].emplace_back(buf[2], 48, 1, false);
    // 添加RDMA send/recv slice
    executor->rdmaSendSlices_.emplace_back(buf[3], 128, 5, true);
    executor->rdmaRecvSlices_.emplace_back(buf[3], 64, 6, true);

    u32 nonEmptySendStream = 0;
    u32 nonEmptyRecvStream = 0;
    ret = executor->CalcStreamTaskStatus(nonEmptySendStream, nonEmptyRecvStream);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    EXPECT_EQ(nonEmptySendStream, 2u);   // stream0 + stream2
    EXPECT_EQ(nonEmptyRecvStream, 1u);   // stream1
    EXPECT_TRUE(executor->sendStreamHasTask_[0]);
    EXPECT_FALSE(executor->sendStreamHasTask_[1]);
    EXPECT_TRUE(executor->sendStreamHasTask_[2]);
    EXPECT_FALSE(executor->sendStreamHasTask_[3]);
    EXPECT_FALSE(executor->recvStreamHasTask_[0]);
    EXPECT_TRUE(executor->recvStreamHasTask_[1]);
    EXPECT_FALSE(executor->recvStreamHasTask_[2]);
    EXPECT_FALSE(executor->recvStreamHasTask_[3]);
    EXPECT_TRUE(executor->rdmaSendHasTask_);
    EXPECT_TRUE(executor->rdmaRecvHasTask_);

    delete executor;
}

// 验证仅有RDMA任务(无SDMA)时CalcStreamTaskStatus正确
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_stream_task_status_only_rdma_tasks)
{
    SETUP_EXECUTOR();

    executor->sendStreamNum_ = 4;
    executor->recvStreamNum_ = 4;
    executor->sendDataSlicesBySendStream_.resize(4);
    executor->recvDataSlicesByRecvStream_.resize(4);

    u8 buf[2][64];
    executor->rdmaSendSlices_.emplace_back(buf[0], 128, 5, true);
    executor->rdmaRecvSlices_.emplace_back(buf[1], 64, 6, true);

    u32 nonEmptySendStream = 0;
    u32 nonEmptyRecvStream = 0;
    ret = executor->CalcStreamTaskStatus(nonEmptySendStream, nonEmptyRecvStream);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    EXPECT_EQ(nonEmptySendStream, 0u);
    EXPECT_EQ(nonEmptyRecvStream, 0u);
    for (u32 i = 0; i < 4; i++) {
        EXPECT_FALSE(executor->sendStreamHasTask_[i]);
        EXPECT_FALSE(executor->recvStreamHasTask_[i]);
    }
    EXPECT_TRUE(executor->rdmaSendHasTask_);
    EXPECT_TRUE(executor->rdmaRecvHasTask_);

    delete executor;
}

/* ============================ CalcSendSlices / CalcRecvSlices 单元测试 ============================ */

// 验证全部SDMA(send)时CalcSendSlices不产生RDMA slice
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_send_slices_all_sdma_no_rdma)
{
    SETUP_EXECUTOR();

    // pod=[0,7], 所有rank都是SDMA
    executor->podStartRank_ = 0;
    executor->podEndRank_ = 7;
    executor->devNumInlocalPod_ = 8;
    executor->sendStreamNum_ = 4;
    executor->bufferSliceSize_ = 65536; // 64KB per half
    executor->rdmaDataBlockSize_ = 32768;

    // 构造send items，通过OrganizeSendItemByStream入队
    u8 buf[2][256];
    HcclSendRecvItem items[3];
    items[0].sendRecvType = HcclSendRecvType::HCCL_SEND;
    items[0].buf = buf[0];
    items[0].count = 32; // 32 * 4 = 128 bytes (< bufferSliceSize_/4 = 16384)
    items[0].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    items[0].remoteRank = 2;
    items[1].sendRecvType = HcclSendRecvType::HCCL_SEND;
    items[1].buf = buf[0] + 128;
    items[1].count = 16;
    items[1].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    items[1].remoteRank = 2;
    items[2].sendRecvType = HcclSendRecvType::HCCL_SEND;
    items[2].buf = buf[1];
    items[2].count = 64;
    items[2].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    items[2].remoteRank = 6;

    executor->sendDeque_.push_back(&items[0]);
    executor->sendDeque_.push_back(&items[1]);
    executor->sendDeque_.push_back(&items[2]);
    ret = executor->OrganizeSendItemByStream();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = executor->CalcSendSlices();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    // 全部SDMA, rdmaSendSlices_应为空
    EXPECT_TRUE(executor->rdmaSendSlices_.empty());

    u32 totalSlices = 0;
    for (u32 i = 0; i < executor->sendStreamNum_; i++) {
        for (const auto& slice : executor->sendDataSlicesBySendStream_[i]) {
            EXPECT_FALSE(slice.isRdma);
        }
        totalSlices += executor->sendDataSlicesBySendStream_[i].size();
    }
    EXPECT_GT(totalSlices, 0u);

    delete executor;
}

// 验证混合SDMA/RDMA时CalcSendSlices正确分流
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_send_slices_mixed_sdma_rdma)
{
    SETUP_EXECUTOR();

    // pod=[0,3], rank 0-3 SDMA, rank 4-7 RDMA
    executor->podStartRank_ = 0;
    executor->podEndRank_ = 3;
    executor->devNumInlocalPod_ = 4;
    const_cast<u32&>(executor->topoAttr_.userRankSize) = 8;
    executor->sendStreamNum_ = 4;
    executor->bufferSliceSize_ = 65536;
    executor->rdmaDataBlockSize_ = 32768;

    u8 buf[3][256];
    HcclSendRecvItem items[3];
    // SDMA item: remoteRank=2 (in pod)
    items[0].sendRecvType = HcclSendRecvType::HCCL_SEND;
    items[0].buf = buf[0];
    items[0].count = 32;
    items[0].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    items[0].remoteRank = 2;
    // RDMA item: remoteRank=5 (outside pod)
    items[1].sendRecvType = HcclSendRecvType::HCCL_SEND;
    items[1].buf = buf[1];
    items[1].count = 16;
    items[1].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    items[1].remoteRank = 5;
    // another SDMA item: remoteRank=3
    items[2].sendRecvType = HcclSendRecvType::HCCL_SEND;
    items[2].buf = buf[2];
    items[2].count = 48;
    items[2].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    items[2].remoteRank = 3;

    executor->sendDeque_.push_back(&items[0]);
    executor->sendDeque_.push_back(&items[1]);
    executor->sendDeque_.push_back(&items[2]);
    ret = executor->OrganizeSendItemByStream();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = executor->CalcSendSlices();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    // RDMA slices should be present (rank 5 → send direction)
    EXPECT_FALSE(executor->rdmaSendSlices_.empty());
    for (const auto& slice : executor->rdmaSendSlices_) {
        EXPECT_EQ(slice.remoteRank, 5u);
        EXPECT_TRUE(slice.isRdma);
    }

    // SDMA slices in sendDataSlicesBySendStream_
    u32 totalSdmaSlices = 0;
    for (u32 i = 0; i < executor->sendStreamNum_; i++) {
        for (const auto& slice : executor->sendDataSlicesBySendStream_[i]) {
            EXPECT_FALSE(slice.isRdma);
            EXPECT_TRUE(slice.remoteRank == 2u || slice.remoteRank == 3u);
        }
        totalSdmaSlices += executor->sendDataSlicesBySendStream_[i].size();
    }
    EXPECT_GT(totalSdmaSlices, 0u);

    delete executor;
}

// 验证全部SDMA(recv)时CalcRecvSlices不产生RDMA slice
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_recv_slices_all_sdma_no_rdma)
{
    SETUP_EXECUTOR();

    executor->podStartRank_ = 0;
    executor->podEndRank_ = 7;
    executor->devNumInlocalPod_ = 8;
    executor->recvStreamNum_ = 4;
    executor->bufferSliceSize_ = 65536;
    executor->rdmaDataBlockSize_ = 32768;

    u8 buf[2][256];
    HcclSendRecvItem items[2];
    items[0].sendRecvType = HcclSendRecvType::HCCL_RECV;
    items[0].buf = buf[0];
    items[0].count = 32;
    items[0].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    items[0].remoteRank = 2;
    items[1].sendRecvType = HcclSendRecvType::HCCL_RECV;
    items[1].buf = buf[1];
    items[1].count = 64;
    items[1].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    items[1].remoteRank = 6;

    executor->recvDeque_.push_back(&items[0]);
    executor->recvDeque_.push_back(&items[1]);
    ret = executor->OrganizeRecvItemByStream();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = executor->CalcRecvSlices();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    EXPECT_TRUE(executor->rdmaRecvSlices_.empty());
    u32 totalSlices = 0;
    for (u32 i = 0; i < executor->recvStreamNum_; i++) {
        for (const auto& slice : executor->recvDataSlicesByRecvStream_[i]) {
            EXPECT_FALSE(slice.isRdma);
        }
        totalSlices += executor->recvDataSlicesByRecvStream_[i].size();
    }
    EXPECT_GT(totalSlices, 0u);

    delete executor;
}

// 验证混合SDMA/RDMA时CalcRecvSlices正确分流
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_recv_slices_mixed_sdma_rdma)
{
    SETUP_EXECUTOR();

    executor->podStartRank_ = 0;
    executor->podEndRank_ = 3;
    executor->devNumInlocalPod_ = 4;
    const_cast<u32&>(executor->topoAttr_.userRankSize) = 8;
    executor->recvStreamNum_ = 4;
    executor->bufferSliceSize_ = 65536;
    executor->rdmaDataBlockSize_ = 32768;

    u8 buf[3][256];
    HcclSendRecvItem items[3];
    items[0].sendRecvType = HcclSendRecvType::HCCL_RECV;
    items[0].buf = buf[0];
    items[0].count = 32;
    items[0].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    items[0].remoteRank = 1;  // SDMA
    items[1].sendRecvType = HcclSendRecvType::HCCL_RECV;
    items[1].buf = buf[1];
    items[1].count = 16;
    items[1].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    items[1].remoteRank = 5;  // RDMA
    items[2].sendRecvType = HcclSendRecvType::HCCL_RECV;
    items[2].buf = buf[2];
    items[2].count = 48;
    items[2].dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    items[2].remoteRank = 3;  // SDMA

    executor->recvDeque_.push_back(&items[0]);
    executor->recvDeque_.push_back(&items[1]);
    executor->recvDeque_.push_back(&items[2]);
    ret = executor->OrganizeRecvItemByStream();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = executor->CalcRecvSlices();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    EXPECT_FALSE(executor->rdmaRecvSlices_.empty());
    for (const auto& slice : executor->rdmaRecvSlices_) {
        EXPECT_EQ(slice.remoteRank, 5u);
        EXPECT_TRUE(slice.isRdma);
    }

    u32 totalSdmaSlices = 0;
    for (u32 i = 0; i < executor->recvStreamNum_; i++) {
        for (const auto& slice : executor->recvDataSlicesByRecvStream_[i]) {
            EXPECT_FALSE(slice.isRdma);
        }
        totalSdmaSlices += executor->recvDataSlicesByRecvStream_[i].size();
    }
    EXPECT_GT(totalSdmaSlices, 0u);

    delete executor;
}

/* ============================ CalcPodRange 单元测试 ============================ */

// 验证CalcPodRange在非910B(走superPod路径)下正确计算pod范围
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_pod_range_non_910b_super_pod)
{
    SETUP_EXECUTOR();

    const_cast<DevType&>(executor->topoAttr_.deviceType) = DevType::DEV_TYPE_910;
    const_cast<u32&>(executor->topoAttr_.userRank) = 2;
    // Mock GetExternalInputInterHccsDisable 返回false, 走GetLocalSuperPodRankSize
    MOCKER_CPP(&TopoMatcher::GetExternalInputInterHccsDisable)
        .stubs()
        .will(returnValue(false));
    u32 devNumInlocalPod = 4;
    u32 rankIdxInPod = 2;
    MOCKER_CPP(&TopoMatcher::GetLocalSuperPodRankSize)
        .stubs()
        .with(mockcpp::any(), outBound(devNumInlocalPod), outBound(rankIdxInPod))
        .will(returnValue(HCCL_SUCCESS));

    ret = executor->CalcPodRange();
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(executor->podStartRank_, 0u);    // userRank(2) - rankIdxInPod(2) = 0
    EXPECT_EQ(executor->podEndRank_, 3u);       // podStartRank_(0) + devNumInlocalPod(4) - 1 = 3
    EXPECT_EQ(executor->devNumInlocalPod_, 4u);

    delete executor;
}

// 验证CalcPodRange在910B多模块下走server路径
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_pod_range_910b_multi_module)
{
    SETUP_EXECUTOR();

    const_cast<DevType&>(executor->topoAttr_.deviceType) = DevType::DEV_TYPE_910B;
    const_cast<bool&>(executor->topoAttr_.isSingleMeshAggregation) = false;
    const_cast<u32&>(executor->topoAttr_.userRank) = 5;
    u32 devNumInlocalPod = 8;
    u32 rankIdxInPod = 5;
    MOCKER_CPP(&TopoMatcher::GetLocalServerRankSize)
        .stubs()
        .with(mockcpp::any(), outBound(devNumInlocalPod), outBound(rankIdxInPod))
        .will(returnValue(HCCL_SUCCESS));

    ret = executor->CalcPodRange();
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(executor->podStartRank_, 0u);    // userRank(5) - rankIdxInPod(5) = 0
    EXPECT_EQ(executor->podEndRank_, 7u);       // podStartRank_(0) + devNumInlocalPod(8) - 1 = 7
    EXPECT_EQ(executor->devNumInlocalPod_, 8u);

    delete executor;
}

// 验证CalcPodRange在InterHccsDisable场景下走server路径
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_pod_range_inter_hccs_disabled)
{
    SETUP_EXECUTOR();

    const_cast<DevType&>(executor->topoAttr_.deviceType) = DevType::DEV_TYPE_910;
    const_cast<u32&>(executor->topoAttr_.userRank) = 6;
    // InterHccsDisable 返回 true → 走 GetLocalServerRankSize
    MOCKER_CPP(&TopoMatcher::GetExternalInputInterHccsDisable)
        .stubs()
        .will(returnValue(true));
    u32 devNumInlocalPod = 4;
    u32 rankIdxInPod = 2;
    MOCKER_CPP(&TopoMatcher::GetLocalServerRankSize)
        .stubs()
        .with(mockcpp::any(), outBound(devNumInlocalPod), outBound(rankIdxInPod))
        .will(returnValue(HCCL_SUCCESS));

    ret = executor->CalcPodRange();
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(executor->podStartRank_, 4u);    // userRank(6) - rankIdxInPod(2) = 4
    EXPECT_EQ(executor->podEndRank_, 7u);       // podStartRank_(4) + devNumInlocalPod(4) - 1 = 7
    EXPECT_EQ(executor->devNumInlocalPod_, 4u);

    delete executor;
}

/* ============================ 边界条件测试 ============================ */

// 验证CalcSendSlices当count超过maxCountPerLoop时会分割为多个slice
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_send_slices_splits_large_count)
{
    SETUP_EXECUTOR();

    executor->podStartRank_ = 0;
    executor->podEndRank_ = 7;
    executor->devNumInlocalPod_ = 8;
    executor->sendStreamNum_ = 4;
    // bufferSliceSize_=128, unitSize=4 → maxCountPerLoop=32
    executor->bufferSliceSize_ = 128;
    executor->rdmaDataBlockSize_ = 128;

    u8 buf[512];
    HcclSendRecvItem item;
    item.sendRecvType = HcclSendRecvType::HCCL_SEND;
    item.buf = buf;
    item.count = 100;  // > maxCountPerLoop(32), should split to 4 slices: 32+32+32+4
    item.dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    item.remoteRank = 2;

    executor->sendDeque_.push_back(&item);
    ret = executor->OrganizeSendItemByStream();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = executor->CalcSendSlices();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    // Verify slices on the correct stream
    u32 streamIdx = item.remoteRank % executor->sendStreamNum_; // = 2 % 4 = 2
    u32 sliceCount = executor->sendDataSlicesBySendStream_[streamIdx].size();
    EXPECT_GE(sliceCount, 3u); // 100/32 ≈ 4 slices
    // First 3 slices should be 32*4=128 bytes each
    for (u32 k = 0; k < sliceCount - 1; k++) {
        EXPECT_LE(executor->sendDataSlicesBySendStream_[streamIdx][k].size, 128u);
    }
    // Each slice should point to the correct remoteRank
    for (u32 k = 0; k < sliceCount; k++) {
        EXPECT_EQ(executor->sendDataSlicesBySendStream_[streamIdx][k].remoteRank, 2u);
    }

    delete executor;
}

// 验证IsRemoteRankRdma边界条件: pod边界上的rank
TEST_F(CollBatchSendRecvGroupExecutorTest, is_remote_rank_rdma_boundary_ranks)
{
    SETUP_EXECUTOR();

    executor->podStartRank_ = 4;
    executor->podEndRank_ = 7;

    // pod内
    EXPECT_FALSE(executor->IsRemoteRankRdma(4));
    EXPECT_FALSE(executor->IsRemoteRankRdma(5));
    EXPECT_FALSE(executor->IsRemoteRankRdma(6));
    EXPECT_FALSE(executor->IsRemoteRankRdma(7));
    // pod外
    EXPECT_TRUE(executor->IsRemoteRankRdma(0));
    EXPECT_TRUE(executor->IsRemoteRankRdma(3));
    EXPECT_TRUE(executor->IsRemoteRankRdma(8));

    delete executor;
}

// 验证GetNextDstRank在起点=podStartRank_时的处理
TEST_F(CollBatchSendRecvGroupExecutorTest, get_next_dst_rank_at_pod_boundary)
{
    SETUP_EXECUTOR();

    executor->podStartRank_ = 4;
    executor->devNumInlocalPod_ = 4;
    const_cast<u32&>(executor->topoAttr_.userRankSize) = 16;

    u32 curDstRank = 4; // == podStartRank_
    u32 result = executor->GetNextDstRank(curDstRank);
    // curDstRank==podStartRank_ → curDstRank += devNumInlocalPod_ → 8
    // result = curDstRank++ = 8, curDstRank becomes 9
    EXPECT_EQ(result, 8u);

    result = executor->GetNextDstRank(curDstRank);
    // curDstRank(9) != podStartRank_(4), result = curDstRank++ = 9
    EXPECT_EQ(result, 9u);

    delete executor;
}

// 验证GetPreSrcRank在跨越pod边界时的处理
TEST_F(CollBatchSendRecvGroupExecutorTest, get_pre_src_rank_cross_pod_boundary)
{
    SETUP_EXECUTOR();

    executor->podStartRank_ = 0;
    executor->devNumInlocalPod_ = 4;
    const_cast<u32&>(executor->topoAttr_.userRankSize) = 8;

    u32 curSrcRank = 3; // == podStartRank_ + devNumInlocalPod_ - 1 = 3
    u32 result = executor->GetPreSrcRank(curSrcRank);
    // curSrcRank==podStart_+devNum-1 → curSrcRank=(3+8-4)%8=7
    // result = curSrcRank-- = 7
    EXPECT_EQ(result, 7u);

    result = executor->GetPreSrcRank(curSrcRank);
    // curSrcRank(6) != boundary → result = curSrcRank-- = 6
    EXPECT_EQ(result, 6u);

    delete executor;
}

// 验证CalcPingPongHalfSize同时计算bufferSliceSize_和rdmaDataBlockSize_
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_ping_pong_half_size_both_sizes)
{
    SETUP_EXECUTOR();

    AlgResourceResponse algResp;
    // cclInputMem = 256KB, cclOutputMem = 128KB
    DeviceMem inputMem = DeviceMem::alloc(256 * 1024);  // 262144
    DeviceMem outputMem = DeviceMem::alloc(128 * 1024); // 131072
    algResp.cclInputMem = inputMem;
    algResp.cclOutputMem = outputMem;
    executor->algResResp_ = &algResp;

    ret = executor->CalcPingPongHalfSize();
    EXPECT_EQ(ret, HCCL_SUCCESS);
    // bufferSliceSize_ = 262144 / 16384 / 16 * 16384 = 16384
    EXPECT_EQ(executor->bufferSliceSize_, 16384u);
    // rdmaDataBlockSize_ = 131072 / 16384 / 2 * 16384 = 65536
    EXPECT_EQ(executor->rdmaDataBlockSize_, 65536u);

    delete executor;
}

// 验证CalcSendSlices中RDMA slice使用rdmaDataBlockSize_作为maxCountPerLoop
TEST_F(CollBatchSendRecvGroupExecutorTest, calc_send_slices_rdma_uses_rdma_block_size)
{
    SETUP_EXECUTOR();

    // pod=[0,3], rank 5 is RDMA
    executor->podStartRank_ = 0;
    executor->podEndRank_ = 3;
    executor->devNumInlocalPod_ = 4;
    const_cast<u32&>(executor->topoAttr_.userRankSize) = 8;
    executor->sendStreamNum_ = 4;
    executor->bufferSliceSize_ = 128;      // small SDMA, max SDMA = 128/4 = 32
    executor->rdmaDataBlockSize_ = 65536;  // large RDMA, max RDMA = 65536/4 = 16384

    u8 buf[1024];
    HcclSendRecvItem item;
    item.sendRecvType = HcclSendRecvType::HCCL_SEND;
    item.buf = buf;
    item.count = 200;  // > SDMA max(32) but < RDMA max(16384), should be 2*4=800 bytes < 65536
    item.dataType = HcclDataType::HCCL_DATA_TYPE_FP32;
    item.remoteRank = 5;  // RDMA

    executor->sendDeque_.push_back(&item);
    ret = executor->OrganizeSendItemByStream();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = executor->CalcSendSlices();
    EXPECT_EQ(ret, HCCL_SUCCESS);

    // RDMA: count=200 > rdmaDataBlockSize_/4=16384? no, 200 < 16384
    // So it should be a single RDMA slice
    EXPECT_FALSE(executor->rdmaSendSlices_.empty());
    EXPECT_EQ(executor->rdmaSendSlices_.size(), 1u);
    EXPECT_EQ(executor->rdmaSendSlices_[0].size, 800u);  // 200 * 4
    EXPECT_TRUE(executor->rdmaSendSlices_[0].isRdma);

    delete executor;
}
