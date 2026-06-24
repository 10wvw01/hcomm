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
#include "alltoall_utils_pub.h"

namespace hccl {
class CollBatchSendRecvGroupExecutor : public CollBatchSendRecvExecutor {
public:
    CollBatchSendRecvGroupExecutor(const HcclDispatcher dispatcher, std::unique_ptr<TopoMatcher> &topoMatcher);
    ~CollBatchSendRecvGroupExecutor() override = default;
    HcclResult Orchestrate(OpParam& param, AlgResourceResponse& algResource) override;

private:
    /* ====== 拓扑与通信参数 ====== */
    HcclResult GetLocalSDMAGroupInfo(const u32 userRank, u32& devNumInlocalPod, u32& rankIdxInPod);

    /* ====== Rank分组 ====== */
    HcclResult OrganizeItemsByRank();

    /* ====== 缓冲区与并发参数计算 ====== */
    HcclResult PrepareFullMeshBuffers();
    HcclResult BuildLinkTable();
    HcclResult AllocateSubStreams();
    HcclResult CalcStreamNum(u32& streamNum) override;

    /* ====== Rank配对 ====== */
    void UpdatePartialCommunicationRankSet(u32 roundIdx, u32 groupRankSize,
        std::vector<std::vector<std::pair<u32,u32>>> &partialCommRankSet);
    u32 CalcNumSubSteps();

    /* ====== 数据块信息 ====== */
    HcclResult UpdateCurrRankSendInfo(u32 step, u32 roundIdx, u32 side, u32 destRank,
        std::vector<SendDataBlock>& sendInfo, u32 maxSendStep);
    HcclResult UpdateCurrRankRecvInfo(u32 step, u32 roundIdx, u32 side, u32 destRank,
        std::vector<ReadDataBlock>& readInfo, u32 maxRecvStep);
    void UpdateSendRecvInfo(u32 step, u32 roundIdx,
        std::unordered_map<u32, std::vector<ReadDataBlock>> &subStreamReadInfo,
        std::unordered_map<u32, std::vector<SendDataBlock>> &subStreamSendInfo,
        const std::vector<std::vector<std::pair<u32,u32>>> &partialCommRankSet);
    void UpdateOpBaseSubStreamInfo(u32 step, u32 roundIdx);

    /* ====== 数据打包/解包 (分片) ====== */
    HcclResult PackSendSliceForRank(u32 rank, u64 dstScratchOffset, u64 srcDataOffset, u64 len, Stream& stream);
    HcclResult UnpackRecvSliceForRank(u32 rank, u64 srcScratchOffset, u64 dstDataOffset, u64 len, Stream& stream);
    HcclResult PrepareIntraData(u32 step);

    /* ====== 流同步 ====== */
    HcclResult NotifySubStreamStart();
    HcclResult WaitSubStreamFinish();
    HcclResult NotifyLocalSubStreamStart();
    HcclResult WaitLocalSubStreamFinish();

    /* ====== 通信协议 ====== */
    HcclResult NotifyRemoteRankStart(u32 step);
    HcclResult SDMAwithRemoteRankAndNotifyEnd(u32 step, u32 roundIdx);
    HcclResult SendRecvData(u32 step, u32 roundIdx);

    /* ====== 执行循环 ====== */
    HcclResult RunGroupFullMesh(u32 roundIdx, u32 step);
    HcclResult RunFullMeshBatchSendRecv();
    HcclResult LocalCopyBatchSendRecv();

    /* ====== 辅助 ====== */
    u64 CalcMaxSendLen();

    /* ====== Rank分组后的数据 ====== */
    std::vector<std::deque<HcclSendRecvItem*>> sendItemsByRank_;
    std::vector<std::deque<HcclSendRecvItem*>> recvItemsByRank_;

    /* ====== 每rank聚合元数据 ====== */
    std::vector<u64> sendLengthByRank_;
    std::vector<u64> recvLengthByRank_;

    /* ====== pod拓扑 ====== */
    u32 devNumInlocalPod_ = 0;
    u32 podStartRank_ = 0;
    u32 podEndRank_ = 0;
    u32 rankIdxInPod_ = 0;
    u32 sdmaConcurrentNum_ = 0;
    u64 sdmaDataBlockSize_ = 0;
    u64 commRounds_ = 0;
    bool isBigCount_ = false;
    bool islocalCpyDone_ = false;

    /* ====== 每rank子步计数 ====== */
    std::unordered_map<u32, u32> sendNumSubStep_;
    std::unordered_map<u32, u32> recvNumSubStep_;

    /* ====== 每轮收发数据块信息 (对齐AlltoAllVDirectFullMesh) ====== */
    std::unordered_map<u32, std::vector<SendDataBlock>> subStreamSendInfo_;
    std::unordered_map<u32, std::vector<ReadDataBlock>> subStreamReadInfo_;
    std::unordered_map<u32, std::vector<SendDataBlock>> nextSubStreamSendInfo_;
    std::unordered_map<u32, std::vector<ReadDataBlock>> nextSubStreamReadInfo_;

    /* ====== Rank配对 (每轮) ====== */
    std::vector<std::vector<std::pair<u32, u32>>> partialCommRankSet_;
    std::vector<std::vector<std::pair<u32, u32>>> nextPartialCommRankSet_;

    /* ====== Transport链路 ====== */
    std::vector<LINK> sendLinks_;   // 用于TxAck/RxDataSignal
    std::vector<LINK> recvLinks_;   // 用于RxAck/TxDataSignal/GetRemoteMem
    std::set<u32> commRankSet_;     // 有数据往来的rank集合

    /* ====== SDMA子流 ====== */
    std::vector<Stream> sdmaSubStreams_;
    std::vector<std::shared_ptr<LocalNotify>> sdmaSignalMainToSub_;
    std::vector<std::shared_ptr<LocalNotify>> sdmaSignalSubToMain_;

    /* ====== 本地拷贝子流 (big-count) ====== */
    std::vector<Stream> localSubStreams_;
    std::vector<std::shared_ptr<LocalNotify>> localSignalMainToSub_;
    std::vector<std::shared_ptr<LocalNotify>> localSignalSubToMain_;

    /* ====== 主流的引用 ====== */
    Stream mainStream_;

    /* ====== 后同步追踪 ====== */
    u32 lastStep_ = 0;
    u32 lastRoundIdx_ = 0;
};
} // namespace hccl

#endif
