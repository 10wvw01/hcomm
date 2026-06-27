/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef COLL_BATCH_SEND_RECV_GROUP_EXECUTOR_H
#define COLL_BATCH_SEND_RECV_GROUP_EXECUTOR_H

#include "coll_comm_executor.h"
#include "coll_batch_send_recv_executor.h"

namespace hccl {
class CollBatchSendRecvGroupExecutor : public CollBatchSendRecvExecutor {
public:
    CollBatchSendRecvGroupExecutor(const HcclDispatcher dispatcher, std::unique_ptr<TopoMatcher> &topoMatcher);
    ~CollBatchSendRecvGroupExecutor() override = default;
    HcclResult Orchestrate(OpParam& param, AlgResourceResponse& algResource) override;
protected:

    /* *************** 算法编排 *************** */
    u64 CalcSendLoopMaxCount(const u32 unitSize) const;
    u64 CalcRecvLoopMaxCount(const u32 unitSize) const;
    HcclResult ProcessSendStreamDataSlice(Stream& stream, bool needStreamSync, bool retryEnable,
        bool isSendStream = false, u32 sendStreamId = 0);
    HcclResult ProcessRecvStreamDataSlice(Stream& stream, bool needStreamSync, bool retryEnable,
        bool isRecvStream = false, u32 recvStreamId = 0);
    HcclResult ProcessDataSliceSmall(OpParam& param);
    HcclResult CalcSendSlices();
    HcclResult CalcRecvSlices();
    HcclResult CalcSendSlicesSmall();
    HcclResult CalcRecvSlicesSmall();
    HcclResult OrganizeSendSlices();
    HcclResult OrganizeRecvSlices();
    HcclResult OrganizeSendItemByStream();
    HcclResult OrganizeRecvItemByStream();
    HcclResult SeparateRdmaTasks();
    HcclResult CalcCommInfo(std::vector<LevelNSubCommTransport>& opTransport) override;
    HcclResult CalcRdmaSendSlices();
    HcclResult CalcRdmaRecvSlices();
    HcclResult QueueRdmaTasksBig();
    struct SendRecvSlice {
        u8* addr;
        u64 size;
        u32 remoteRank;
        SendRecvSlice(u8* addr, u64 size, u32 remoteRank) : addr(addr), size(size), remoteRank(remoteRank) {}
    };

    std::deque<SendRecvSlice> sendDataSilces_;
    std::deque<SendRecvSlice> recvDataSilces_;
    std::vector<std::deque<SendRecvSlice>> sendDataSilcesBySendStream_;
    std::vector<std::deque<SendRecvSlice>> recvDataSilcesByRecvStream_;

    // RDMA separation
    static constexpr u32 RDMA_STREAM_NUM = 2;
    static constexpr u32 RDMA_CONTROL_STREAM_NUM = 1; // RDMA控制流，用于主流与RDMA从流之间的扇出/扇入
    std::deque<HcclSendRecvItem*> rdmaSendDeque_;
    std::deque<HcclSendRecvItem*> rdmaRecvDeque_;
    std::deque<SendRecvSlice> rdmaSendSlices_;
    std::deque<SendRecvSlice> rdmaRecvSlices_;

private:
    HcclResult RunLoopBig(OpParam& param);
    HcclResult RunTasksBig(OpParam& param);
    HcclResult RunLoopSmall(OpParam& param);
    HcclResult ProcessPreloadedSendSlice(u32 streamIdx, u32& pendingSendCount, u32& nonEmptySendStream);
    HcclResult ProcessNewRankSendSlice(u32 streamIdx, u32& pendingSendCount, u32& nonEmptySendStream);
    HcclResult ProcessRecvSliceBig(u32 streamIdx, u32& nonEmptyRecvStream);
    HcclResult SetNormalModeIfDeviceDirect();
    HcclResult CalcStreamNum(u32& streamNum) override;
    HcclResult isGroupBigCount(HcclSendRecvItem *sendRecvInfo, u32 itemNum, bool& isBig) const;
    HcclResult CalcBufferSliceSize();
    HcclResult CalcPingPongHalfSize();

    HcclResult MainPostSubWait(Stream& mainStream);
    HcclResult MainWaitSubPost(Stream& mainStream);
    HcclResult SubNotifyMain(Stream& stream, u32 streamId) const;
    HcclResult MainPostSubWaitSmall(Stream& mainStream, Stream& subStream) const;
    HcclResult MainWaitSubPostSmall(Stream& mainStream, Stream& subStream) const;

    // RDMA控制流同步机制：主流通知RDMA控制流，控制流扇出/扇入RDMA从流
    HcclResult MainNotifyRdmaControlStart(Stream& mainStream);
    HcclResult RdmaControlNotifyMainFinish(Stream& mainStream);
    HcclResult RdmaControlNotifySubStart();
    HcclResult SubNotifyRdmaControlFinish();

private:

    std::vector<std::deque<HcclSendRecvItem*>> sendQueueBySendstream_;
    std::vector<std::deque<HcclSendRecvItem*>> recvQueueByRecvstream_;
    u32 sendStreamNum_ = 0;
    u32 recvStreamNum_ = 0;
    u64 bufferSliceSize_ = 0;
    u64 rdmaDataBlockSize_ = 0; // CCLOut half-size for RDMA: A=send scratch, B=recv scratch
    // Ping-pong state
    std::vector<u32> sendCurPhase_;         // which half has loaded data, ready to Record+Send (0=A, 1=B)
    std::vector<u64> sendLoadedSize_;       // size of data loaded in current sendCurPhase_ half (0 = nothing)
    std::vector<u32> sendLoadedRemoteRank_; // remote rank for the data loaded in current sendCurPhase_
    std::vector<u32> recvCurPhase_;         // which half to read from for recv (0=A, 1=B)
    std::vector<u32> recvCurRemoteRank_;    // current remote rank being received on this stream
};
} // namespace hccl

#endif