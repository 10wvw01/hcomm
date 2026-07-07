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
    HcclResult CalcSendSlices();
    HcclResult CalcRecvSlices();
    HcclResult OrganizeSendSlices();
    HcclResult OrganizeRecvSlices();
    HcclResult OrganizeSendItemByStream();
    HcclResult OrganizeRecvItemByStream();
    HcclResult CalcCommInfo(std::vector<LevelNSubCommTransport>& opTransport) override;
    struct SendRecvSlice {
        u8* addr;
        u64 size;
        u32 remoteRank;
        bool isRdma; // true=RDMA任务(用CCLOut拆半，无ping-pong)；false=SDMA任务(用CCLIn，ping-pong)
        SendRecvSlice(u8* addr, u64 size, u32 remoteRank, bool isRdma = false)
            : addr(addr), size(size), remoteRank(remoteRank), isRdma(isRdma) {}
    };

    // SDMA与RDMA slice统一存放于此，按remoteRank % streamNum分发，isRdma区分类型
    std::vector<std::deque<SendRecvSlice>> sendDataSilcesBySendStream_;
    std::vector<std::deque<SendRecvSlice>> recvDataSilcesByRecvStream_;

    // RDMA与SDMA共享同一批发送/接收从流，不申请额外RDMA流。
    // RDMA使用CCLOut拆半：A(offset 0)=send scratch, B(offset rdmaDataBlockSize_*sendStreamNum_)=recv scratch。
    // 每个流在A/B半区内各分得 rdmaDataBlockSize_ 大小的slot。RDMA不做ping-pong，逐slice处理。
    static constexpr u32 RDMA_CCLOUT_HALF_NUM = 2; // CCLOut拆成两半：A=send, B=recv

private:
    HcclResult RunLoop(OpParam& param);
    HcclResult RunTasks(OpParam& param);
    HcclResult ProcessPreloadedSendSlice(u32 streamIdx, u32& pendingSendCount, u32& nonEmptySendStream);
    HcclResult ProcessNewRankSendSlice(u32 streamIdx, u32& pendingSendCount, u32& nonEmptySendStream);
    HcclResult ProcessRecvSlice(u32 streamIdx, u32& nonEmptyRecvStream);
    HcclResult ProcessRdmaSendSlice(u32 streamIdx, u32& nonEmptySendStream);
    HcclResult ProcessRdmaRecvSlice(u32 streamIdx, u32& nonEmptyRecvStream);
    HcclResult CalcPodRange();
    bool IsRemoteRankRdma(u32 remoteRank) const;
    HcclResult SetNormalModeIfDeviceDirect();
    HcclResult CalcStreamNum(u32& streamNum) override;
    HcclResult CalcPingPongHalfSize();

    HcclResult MainPostSubWait(Stream& mainStream);
    HcclResult MainWaitSubPost(Stream& mainStream);

private:

    std::vector<std::deque<HcclSendRecvItem*>> sendQueueBySendstream_;
    std::vector<std::deque<HcclSendRecvItem*>> recvQueueByRecvstream_;
    u32 sendStreamNum_ = 0;
    u32 recvStreamNum_ = 0;
    u64 bufferSliceSize_ = 0;
    u64 rdmaDataBlockSize_ = 0; // RDMA每流slot大小 = CCLOut/2/sendStreamNum_
    u32 podStartRank_ = 0; // pod(rank)范围，用于判定isRdma：[podStartRank_, podEndRank_]内为SDMA，跨pod为RDMA
    u32 podEndRank_ = 0;
    // Ping-pong state
    std::vector<u32> sendCurPhase_;         // which half has loaded data, ready to Record+Send (0=A, 1=B)
    std::vector<u64> sendLoadedSize_;       // size of data loaded in current sendCurPhase_ half (0 = nothing)
    std::vector<u32> sendLoadedRemoteRank_; // remote rank for the data loaded in current sendCurPhase_
    std::vector<u32> recvCurPhase_;         // which half to read from for recv (0=A, 1=B)
    std::vector<u32> recvCurRemoteRank_;    // current remote rank being received on this stream
};
} // namespace hccl

#endif