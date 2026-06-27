/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "coll_batch_send_recv_group_executor.h"

namespace hccl {
constexpr u64 BIG_DATA = 128 * 1024;

CollBatchSendRecvGroupExecutor::CollBatchSendRecvGroupExecutor(const HcclDispatcher dispatcher,
    std::unique_ptr<TopoMatcher> &topoMatcher)
    : CollBatchSendRecvExecutor(dispatcher, topoMatcher)
{
}

HcclResult CollBatchSendRecvGroupExecutor::CalcBufferSliceSize()
{
    u32 bufferSliceNum = GROUP_MAX_CONCURRENT;
    u32 alignSize = HCCL_MIN_SLICE_ALIGN_910B;
    bufferSliceSize_ = algResResp_->cclInputMem.size() / alignSize / bufferSliceNum * alignSize;
    // RDMA uses CCLOutput exclusively: split into two halves A(send) / B(recv)
    rdmaDataBlockSize_ = algResResp_->cclOutputMem.size() / alignSize / RDMA_STREAM_NUM * alignSize;
    HCCL_INFO("[CollBatchSendRecvGroupExecutor][CalcBufferSliceSize] bufferSliceSize_[%llu] rdmaDataBlockSize_[%llu]",
        bufferSliceSize_, rdmaDataBlockSize_);
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::CalcPingPongHalfSize()
{
    u32 pingPongSliceNum = GROUP_MAX_CONCURRENT * 2;
    u32 alignSize = HCCL_MIN_SLICE_ALIGN_910B;
    bufferSliceSize_ = algResResp_->cclInputMem.size() / alignSize / pingPongSliceNum * alignSize;
    // RDMA uses CCLOutput exclusively: split into two halves A(send) / B(recv)
    rdmaDataBlockSize_ = algResResp_->cclOutputMem.size() / alignSize / RDMA_STREAM_NUM * alignSize;
    HCCL_INFO("[CollBatchSendRecvGroupExecutor][CalcPingPongHalfSize] pingPong halfSize[%llu] rdmaDataBlockSize_[%llu]",
        bufferSliceSize_, rdmaDataBlockSize_);
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::OrganizeSendItemByStream()
{
    sendQueueBySendstream_.resize(sendStreamNum_);
    HCCL_INFO("[OrganizeSendItemByStream] sendStreamNum_[%u]", sendStreamNum_);
    while (!sendDeque_.empty()) {
        HcclSendRecvItem* curr = sendDeque_.front();
        CHK_PTR_NULL(curr);
        sendQueueBySendstream_[curr->remoteRank % sendStreamNum_].push_back(curr);
        sendDeque_.pop_front();
    }
    HCCL_INFO("OrganizeSendItemByStream Done!");
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::OrganizeRecvItemByStream()
{
    recvQueueByRecvstream_.resize(recvStreamNum_);
    HCCL_INFO("[OrganizeRecvItemByStream] recvStreamNum_[%u]", recvStreamNum_);
    while (!recvDeque_.empty()) {
        HcclSendRecvItem* curr = recvDeque_.front();
        CHK_PTR_NULL(curr);
        recvQueueByRecvstream_[curr->remoteRank % recvStreamNum_].push_back(curr);
        recvDeque_.pop_front();
    }
    HCCL_INFO("OrganizeRecvItemByStream Done!");
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::SeparateRdmaTasks()
{
    // Determine pod (server/supernode) membership — same approach as alltoallv_direct_fullmesh
    u32 devNumInlocalPod = INVALID_VALUE_RANKSIZE;
    u32 rankIdxInPod = INVALID_VALUE_RANKID;
    bool isA2MultiModule = topoAttr_.deviceType == DevType::DEV_TYPE_910B &&
                            !topoAttr_.isSingleMeshAggregation;
    if (static_cast<bool>(topoMatcher_->GetExternalInputInterHccsDisable()) || isA2MultiModule) {
        CHK_RET(topoMatcher_->GetLocalServerRankSize(topoAttr_.userRank, devNumInlocalPod, rankIdxInPod));
    } else {
        CHK_RET(topoMatcher_->GetLocalSuperPodRankSize(topoAttr_.userRank, devNumInlocalPod, rankIdxInPod));
    }

    u32 podStartRank = topoAttr_.userRank - rankIdxInPod;
    u32 podEndRank = podStartRank + devNumInlocalPod - 1;
    HCCL_INFO("[SeparateRdmaTasks] userRank[%u] pod[%u-%u] devNumInlocalPod[%u] rankIdxInPod[%u]",
        topoAttr_.userRank, podStartRank, podEndRank, devNumInlocalPod, rankIdxInPod);

    // Separate send items: same pod stays in sendDeque_ (SDMA), cross-pod goes to rdmaSendDeque_
    std::deque<HcclSendRecvItem*> sdmaSendDeque;
    while (!sendDeque_.empty()) {
        HcclSendRecvItem* item = sendDeque_.front();
        sendDeque_.pop_front();
        if (item->remoteRank >= podStartRank && item->remoteRank <= podEndRank) {
            sdmaSendDeque.push_back(item);
        } else {
            rdmaSendDeque_.push_back(item);
            HCCL_INFO("[SeparateRdmaTasks] Send item remoteRank[%u] is RDMA (cross-pod)", item->remoteRank);
        }
    }
    sendDeque_ = std::move(sdmaSendDeque);

    // Separate recv items: same pod stays in recvDeque_ (SDMA), cross-pod goes to rdmaRecvDeque_
    std::deque<HcclSendRecvItem*> sdmaRecvDeque;
    while (!recvDeque_.empty()) {
        HcclSendRecvItem* item = recvDeque_.front();
        recvDeque_.pop_front();
        if (item->remoteRank >= podStartRank && item->remoteRank <= podEndRank) {
            sdmaRecvDeque.push_back(item);
        } else {
            rdmaRecvDeque_.push_back(item);
            HCCL_INFO("[SeparateRdmaTasks] Recv item remoteRank[%u] is RDMA (cross-pod)", item->remoteRank);
        }
    }
    recvDeque_ = std::move(sdmaRecvDeque);

    HCCL_INFO("[SeparateRdmaTasks] Done! SDMA send[%zu] recv[%zu], RDMA send[%zu] recv[%zu]",
        sendDeque_.size(), recvDeque_.size(), rdmaSendDeque_.size(), rdmaRecvDeque_.size());
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::CalcCommInfo(std::vector<LevelNSubCommTransport>& opTransport)
{
    CHK_RET(CollBatchSendRecvExecutor::CalcCommInfo(opTransport));

    LevelNSubCommTransport &commTransport = opTransport[COMM_COMBINE_ORDER];
    for (u32 subCommIndex = 0; subCommIndex < commTransport.size(); subCommIndex++) {
        for (auto &transportRequest : commTransport[subCommIndex].transportRequests) {
            transportRequest.isUsedRdma = topoAttr_.isUsedRdmaMap.at(transportRequest.remoteUserRank);
        }
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::isGroupBigCount(HcclSendRecvItem *sendRecvInfo, u32 itemNum, bool& isBig) const
{
    CHK_PTR_NULL(sendRecvInfo);

    for (u32 i = 0; i < itemNum; i++) {
        CHK_PTR_NULL(sendRecvInfo->buf);
        u32 unitSize = SIZE_TABLE[sendRecvInfo->dataType];
        if (sendRecvInfo->count * unitSize > BIG_DATA) { // 只要有一个big，就认为是big
            isBig = true;
            break;
        }
        sendRecvInfo++;
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::Orchestrate(OpParam& param, AlgResourceResponse& algResource)
{
    HcclUs startut = TIME_NOW();
    HCCL_CONFIG_INFO(HCCL_ALG, "[CollBatchSendRecvGroupExecutor] groupsendrecv starts.");
    
    sendStreamNum_ = GROUP_MAX_CONCURRENT;
    recvStreamNum_ = GROUP_MAX_CONCURRENT;
    HCCL_INFO("[Orchestrate] sendStreamNum_[%u], recvStreamNum_[%u]", sendStreamNum_, recvStreamNum_);

    algResResp_ = &algResource;
    CHK_RET(CheckCommSize(COMM_COMBINE_ORDER, COMM_SIZE_TWO));
    CHK_RET(GetPairWiseList(param.BatchSendRecvDataDes.sendRecvItemsPtr, param.BatchSendRecvDataDes.itemNum));
    CHK_RET(ProcessSelfSendRecvTasks(param.stream));
    if (topoAttr_.userRankSize == 1) {
        HCCL_INFO("tag[%s] BatchSendRecvGroup Excutor orchestrate success, take time [%lld]us.",
            param.tag.c_str(), DURATION_US(TIME_NOW() - startut));
        return HCCL_SUCCESS;
    }
    bool isBig = false;
    CHK_RET(isGroupBigCount(param.BatchSendRecvDataDes.sendRecvItemsPtr, param.BatchSendRecvDataDes.itemNum, isBig));
    CHK_RET(SeparateRdmaTasks());
    if (isBig) {
        CHK_RET(CalcPingPongHalfSize()); // 10 halves for ping-pong double buffering + RDMA
        CHK_RET(OrganizeSendItemByStream());
        CHK_RET(OrganizeRecvItemByStream());

        CHK_RET(CalcSendSlices());
        CHK_RET(CalcRecvSlices());

        CHK_RET(CalcRdmaSendSlices());
        CHK_RET(CalcRdmaRecvSlices());

        CHK_RET(RunLoopBig(param));
    } else {
        // 不用按照streamId入队
        CHK_RET(CalcBufferSliceSize()); // 8 slices for small data path
        CHK_RET(CalcSendSlicesSmall());
        CHK_RET(CalcRecvSlicesSmall());

        CHK_RET(CalcRdmaSendSlices());
        CHK_RET(CalcRdmaRecvSlices());

        CHK_RET(RunLoopSmall(param));
    }

    HCCL_INFO("tag[%s] BatchSendRecvGroup Excutor orchestrate success, take time [%lld]us.",
        param.tag.c_str(), DURATION_US(TIME_NOW() - startut));
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::MainPostSubWait(Stream& mainStream)
{
    // 主流通知所有从流开始
    for (u32 i  = 0; i < sendStreamNum_; i++){
        // if (!sendDataSilcesBySendStream_[i].empty()){ // 只对有任务的流进行同步，减少开销
            CHK_RET(LocalNotify::Post(mainStream, dispatcher_, algResResp_->notifiesAux[i], PROF_STAGE_0));
            CHK_RET(LocalNotify::Wait(algResResp_->slaveStreams[i], dispatcher_, algResResp_->notifiesAux[i], PROF_STAGE_0));
            HCCL_INFO("MainPost, Send[%u] Wait", i);
        // }
    }

    for (u32 i  = 0; i < recvStreamNum_; i++){
        // if (!recvDataSilcesByRecvStream_[i].empty()){
            CHK_RET(LocalNotify::Post(mainStream, dispatcher_, algResResp_->notifiesAux[i + sendStreamNum_], PROF_STAGE_0));
            CHK_RET(LocalNotify::Wait(algResResp_->slaveStreams[i + sendStreamNum_], dispatcher_, algResResp_->notifiesAux[i + sendStreamNum_], PROF_STAGE_0));
            HCCL_INFO("MainPost, Recv[%u] Wait", i);
        // }
    }

    // RDMA stream sync via control stream: main → control → work streams
    CHK_RET(MainNotifyRdmaControlStart(mainStream));
    CHK_RET(RdmaControlNotifySubStart());

    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::MainWaitSubPost(Stream& mainStream)
{
    // 最后主流等待所有从流结束
    for (u32 i  = 0; i < sendStreamNum_; i++){
        // if (!sendDataSilcesBySendStream_[i].empty()){ // 只对有任务的流进行同步，减少开销
            CHK_RET(LocalNotify::Post(algResResp_->slaveStreams[i], dispatcher_, algResResp_->notifiesMain[i], PROF_STAGE_0));
            CHK_RET(LocalNotify::Wait(mainStream, dispatcher_, algResResp_->notifiesMain[i], PROF_STAGE_0));
            HCCL_INFO("MainWait, Send[%u] Post", i);
        // }
    }

    for (u32 i  = 0; i < recvStreamNum_; i++){
        // if (!recvDataSilcesByRecvStream_[i].empty()){
            CHK_RET(LocalNotify::Post(algResResp_->slaveStreams[i + sendStreamNum_], dispatcher_, algResResp_->notifiesMain[i + sendStreamNum_], PROF_STAGE_0));
            CHK_RET(LocalNotify::Wait(mainStream, dispatcher_, algResResp_->notifiesMain[i + sendStreamNum_], PROF_STAGE_0));
            HCCL_INFO("MainWait, Recv[%u] Post", i);
        // }
    }

    // RDMA stream sync via control stream: work streams → control → main
    CHK_RET(SubNotifyRdmaControlFinish());
    CHK_RET(RdmaControlNotifyMainFinish(mainStream));

    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::RunTasksBig(OpParam& param)
{
    // Count send/recv streams with work
    u32 nonEmptySendStream = 0;
    u32 nonEmptyRecvStream = 0;
    for (u32 i = 0; i < sendStreamNum_; i++) {
        if (!sendDataSilcesBySendStream_[i].empty()) nonEmptySendStream++;
    }
    for (u32 i = 0; i < recvStreamNum_; i++) {
        if (!recvDataSilcesByRecvStream_[i].empty()) nonEmptyRecvStream++;
    }

    CHK_RET(MainPostSubWait(param.stream));

    // Queue RDMA tasks on dedicated RDMA streams, to run in parallel with SDMA
    CHK_RET(QueueRdmaTasksBig());

    // Initialize ping-pong state
    sendCurPhase_.resize(sendStreamNum_, 0);
    sendLoadedSize_.resize(sendStreamNum_, 0);
    sendLoadedRemoteRank_.resize(sendStreamNum_, 0);
    recvCurPhase_.resize(recvStreamNum_, 0);
    recvCurRemoteRank_.resize(recvStreamNum_, 0);

    // pendingSendCount: streams that have data pre-loaded (ready to Record next iteration)
    u32 pendingSendCount = 0;

    while (pendingSendCount > 0 || nonEmptySendStream > 0 || nonEmptyRecvStream > 0) {
        HCCL_INFO("[RunTasksBig] pendingSendCount[%u] nonEmptySendStream[%u] nonEmptyRecvStream[%u]",
            pendingSendCount, nonEmptySendStream, nonEmptyRecvStream);

        // ============ SEND streams ============
        for (u32 i = 0; i < sendStreamNum_; i++) {
            if (sendLoadedSize_[i] > 0) {
                // Case A: data was pre-loaded in previous round → Record → [D2D next] → Wait
                u32 curPhase = sendCurPhase_[i];
                u32 loadedRank = sendLoadedRemoteRank_[i];
                u64 loadedSize = sendLoadedSize_[i];
                u64 kernelOffset = bufferSliceSize_ * (i * 2 + curPhase);
                u64 phaseOffset = bufferSliceSize_ * curPhase;

                HCCL_INFO("[RunTasksBig] SendStream[%u](loaded) phase[%u] offset[%llu] size[%llu] rank[%u]",
                    i, curPhase, kernelOffset, loadedSize, loadedRank);

                // Step A.1: Record — notify remote data ready (TxPrepare + TxData)
                LINK sendTargetLink;
                CHK_RET(GetSendTargetLink(loadedRank, sendTargetLink));
                DeviceMem inCommMem = algResResp_->cclInputMem.range(kernelOffset, loadedSize);
                CHK_RET(sendTargetLink->TxPrepare(algResResp_->slaveStreams[i]));
                CHK_RET(sendTargetLink->TxData(UserMemType::OUTPUT_MEM, phaseOffset,
                    inCommMem.ptr(), loadedSize, algResResp_->slaveStreams[i]));

                sendLoadedSize_[i] = 0;
                pendingSendCount--;

                // Step A.2: D2D next slice to OTHER half (only if same rank)
                // Last slice of current rank → do NOT fetch next rank's slice
                if (!sendDataSilcesBySendStream_[i].empty()) {
                    SendRecvSlice& nextSlice = sendDataSilcesBySendStream_[i].front();
                    if (nextSlice.remoteRank == loadedRank) {
                        u32 nextPhase = 1 - curPhase;
                        u64 d2dOffset = bufferSliceSize_ * (i * 2 + nextPhase);
                        DeviceMem d2dCommMem = algResResp_->cclInputMem.range(d2dOffset, nextSlice.size);
                        DeviceMem inMem(nextSlice.addr, nextSlice.size);
                        HCCL_INFO("[RunTasksBig] SendStream[%u] load next to phase[%u] offset[%llu] size[%llu]",
                            i, nextPhase, d2dOffset, nextSlice.size);
                        CHK_RET(HcclD2DMemcpyAsync(dispatcher_, d2dCommMem, inMem,
                            algResResp_->slaveStreams[i]));
                        sendLoadedSize_[i] = nextSlice.size;
                        sendLoadedRemoteRank_[i] = nextSlice.remoteRank;
                        sendCurPhase_[i] = nextPhase;
                        sendDataSilcesBySendStream_[i].pop_front();
                        pendingSendCount++;
                        if (sendDataSilcesBySendStream_[i].empty()) {
                            nonEmptySendStream--;
                            HCCL_INFO("[RunTasksBig] nonEmptySendStream[%u]", nonEmptySendStream);
                        }
                    }
                }

                // Step A.3: Wait for remote ack (TxDone)
                CHK_RET(sendTargetLink->TxDone(algResResp_->slaveStreams[i]));
            } else if (!sendDataSilcesBySendStream_[i].empty()) {
                // Case B: new rank (or first time) — preload first slice to A inline
                SendRecvSlice& firstSlice = sendDataSilcesBySendStream_[i].front();
                u32 newRank = firstSlice.remoteRank;

                // Step B.1: D2D first slice to half A (phase 0)
                u64 offsetA = bufferSliceSize_ * (i * 2 + 0);
                DeviceMem commMemA = algResResp_->cclInputMem.range(offsetA, firstSlice.size);
                DeviceMem inMem(firstSlice.addr, firstSlice.size);
                HCCL_INFO("[RunTasksBig] SendStream[%u] preload rank[%u] to A offset[%llu] size[%llu]",
                    i, newRank, offsetA, firstSlice.size);
                CHK_RET(HcclD2DMemcpyAsync(dispatcher_, commMemA, inMem,
                    algResResp_->slaveStreams[i]));

                sendDataSilcesBySendStream_[i].pop_front();

                // Step B.2: Record from A
                LINK sendTargetLink;
                CHK_RET(GetSendTargetLink(newRank, sendTargetLink));
                CHK_RET(sendTargetLink->TxPrepare(algResResp_->slaveStreams[i]));
                CHK_RET(sendTargetLink->TxData(UserMemType::OUTPUT_MEM, 0, // phaseOffset=0 for A
                    commMemA.ptr(), firstSlice.size, algResResp_->slaveStreams[i]));

                // Step B.3: D2D next to B (only if same rank)
                sendLoadedSize_[i] = 0;
                sendLoadedRemoteRank_[i] = newRank;
                sendCurPhase_[i] = 0;
                if (!sendDataSilcesBySendStream_[i].empty()) {
                    SendRecvSlice& nextSlice = sendDataSilcesBySendStream_[i].front();
                    if (nextSlice.remoteRank == newRank) {
                        u64 offsetB = bufferSliceSize_ * (i * 2 + 1);
                        DeviceMem commMemB = algResResp_->cclInputMem.range(offsetB, nextSlice.size);
                        DeviceMem inMemB(nextSlice.addr, nextSlice.size);
                        HCCL_INFO("[RunTasksBig] SendStream[%u] load next to B offset[%llu] size[%llu]",
                            i, offsetB, nextSlice.size);
                        CHK_RET(HcclD2DMemcpyAsync(dispatcher_, commMemB, inMemB,
                            algResResp_->slaveStreams[i]));
                        sendLoadedSize_[i] = nextSlice.size;
                        sendLoadedRemoteRank_[i] = nextSlice.remoteRank;
                        sendCurPhase_[i] = 1;
                        sendDataSilcesBySendStream_[i].pop_front();
                        pendingSendCount++;
                        if (sendDataSilcesBySendStream_[i].empty()) {
                            nonEmptySendStream--;
                            HCCL_INFO("[RunTasksBig] nonEmptySendStream[%u]", nonEmptySendStream);
                        }
                    }
                } else {
                    // Deque became empty after first pop (only 1 slice for this rank)
                    nonEmptySendStream--;
                    HCCL_INFO("[RunTasksBig] nonEmptySendStream[%u]", nonEmptySendStream);
                }

                // Step B.4: Wait for remote ack (TxDone)
                CHK_RET(sendTargetLink->TxDone(algResResp_->slaveStreams[i]));
            }
        }

        // ============ RECV streams ============
        for (u32 i = 0; i < recvStreamNum_; i++) {
            if (recvDataSilcesByRecvStream_[i].empty()) {
                continue;
            }

            SendRecvSlice& slice = recvDataSilcesByRecvStream_[i].front();

            // Reset phase to 0 when encountering a new rank
            if (slice.remoteRank != recvCurRemoteRank_[i]) {
                recvCurPhase_[i] = 0;
                recvCurRemoteRank_[i] = slice.remoteRank;
            }

            u32 curPhase = recvCurPhase_[i];
            u64 offset = bufferSliceSize_ * (i * 2 + curPhase);
            u64 phaseOffset = bufferSliceSize_ * curPhase;
            HCCL_INFO("[RunTasksBig] RecvStream[%u] phase[%u] offset[%llu] phaseOffset[%llu] size[%llu] rank[%u]",
                i, curPhase, offset, phaseOffset, slice.size, slice.remoteRank);

            LINK recvTargetLink;
            CHK_RET(GetRecvTargetLink(slice.remoteRank, recvTargetLink));

            // Data flows from src CCLIn to dst UserOut via RDMA, no intermediate CCL buffer
            CHK_RET(recvTargetLink->RxPrepare(algResResp_->slaveStreams[i + sendStreamNum_]));

            DeviceMem outMem(slice.addr, slice.size);
            CHK_RET(recvTargetLink->RxData(UserMemType::INPUT_MEM, phaseOffset,
                outMem.ptr(), slice.size, algResResp_->slaveStreams[i + sendStreamNum_]));
            HCCL_INFO("[RunTasksBig] RecvStream[%u] direct, outMem ptr[%p], size[%llu]",
                i, outMem.ptr(), outMem.size());

            CHK_RET(recvTargetLink->RxDone(algResResp_->slaveStreams[i + sendStreamNum_]));
            

            // Toggle phase for next slice of same rank
            recvCurPhase_[i] = 1 - curPhase;
            recvDataSilcesByRecvStream_[i].pop_front();
            if (recvDataSilcesByRecvStream_[i].empty()) {
                nonEmptyRecvStream--;
                HCCL_INFO("[RunTasksBig] nonEmptyRecvStream[%u]", nonEmptyRecvStream);
            }
        }

        CHK_RET(LaunchTaskExtend(dispatcher_, param.stream, algResResp_->slaveStreams));
    }
    CHK_RET(MainWaitSubPost(param.stream));
    CHK_RET(LaunchTaskExtend(dispatcher_, param.stream, algResResp_->slaveStreams));
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::QueueRdmaTasksBig()
{
    if (rdmaSendSlices_.empty() && rdmaRecvSlices_.empty()) {
        HCCL_INFO("[QueueRdmaTasksBig] No RDMA tasks, skip.");
        return HCCL_SUCCESS;
    }

    u32 rdmaSendStreamIdx = sendStreamNum_ + recvStreamNum_;
    u32 rdmaRecvStreamIdx = sendStreamNum_ + recvStreamNum_ + 1;
    Stream& rdmaSendStream = algResResp_->slaveStreams[rdmaSendStreamIdx];
    Stream& rdmaRecvStream = algResResp_->slaveStreams[rdmaRecvStreamIdx];

    // CCLOutput split: half A = send scratch (offset 0), half B = recv scratch (offset rdmaDataBlockSize_)
    const u64 sendScratchOffset = 0;
    const u64 recvScratchOffset = rdmaDataBlockSize_;

    // Interleave send/recv submission for better hardware pipelining
    while (!rdmaSendSlices_.empty() || !rdmaRecvSlices_.empty()) {
        if (!rdmaSendSlices_.empty()) {
            auto& slice = rdmaSendSlices_.front();
            // D2D: user input -> CCLOut_A (send scratch)
            DeviceMem sendScratchMem = algResResp_->cclOutputMem.range(sendScratchOffset, slice.size);
            DeviceMem inMem(slice.addr, slice.size);
            HCCL_INFO("[QueueRdmaTasksBig] Send D2D: user[%p] -> CCLOut_A[%p] size[%llu] rank[%u]",
                inMem.ptr(), sendScratchMem.ptr(), slice.size, slice.remoteRank);
            CHK_RET(HcclD2DMemcpyAsync(dispatcher_, sendScratchMem, inMem, rdmaSendStream));

            // Tx from CCLOut_A to remote CCLOut_A
            LINK sendTargetLink;
            CHK_RET(GetSendTargetLink(slice.remoteRank, sendTargetLink));
            CHK_RET(sendTargetLink->TxPrepare(rdmaSendStream));
            CHK_RET(sendTargetLink->TxData(UserMemType::OUTPUT_MEM, recvScratchOffset,
                sendScratchMem.ptr(), slice.size, rdmaSendStream));
            CHK_RET(sendTargetLink->TxDone(rdmaSendStream));
            rdmaSendSlices_.pop_front();
        }

        if (!rdmaRecvSlices_.empty()) {
            auto& slice = rdmaRecvSlices_.front();
            LINK recvTargetLink;
            CHK_RET(GetRecvTargetLink(slice.remoteRank, recvTargetLink));

            // Rx from remote CCLOut_B to local CCLOut_B (recv scratch)
            DeviceMem recvScratchMem = algResResp_->cclOutputMem.range(recvScratchOffset, slice.size);
            CHK_RET(recvTargetLink->RxPrepare(rdmaRecvStream));
            HCCL_INFO("[QueueRdmaTasksBig] Recv Rx: remote -> CCLOut_B[%p] size[%llu] rank[%u]",
                recvScratchMem.ptr(), slice.size, slice.remoteRank);
            CHK_RET(recvTargetLink->RxData(UserMemType::OUTPUT_MEM, recvScratchOffset,
                recvScratchMem.ptr(), slice.size, rdmaRecvStream));
            CHK_RET(recvTargetLink->RxDone(rdmaRecvStream));

            // D2D: CCLOut_B -> user output
            DeviceMem outMem(slice.addr, slice.size);
            CHK_RET(HcclD2DMemcpyAsync(dispatcher_, outMem, recvScratchMem, rdmaRecvStream));
            rdmaRecvSlices_.pop_front();
        }
    }

    HCCL_INFO("[QueueRdmaTasksBig] Done! RDMA tasks interleaved.");
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::RunLoopBig(OpParam& param)
{
    if (static_cast<bool>(topoMatcher_->GetExternalInputHcclEnableFfts())) {
        auto meta = HcclOpMetaInfo::GetOneForBatchSendRecv();
        CHK_RET(InitTask(dispatcher_, param.stream, meta.isEnableCache, meta.GetCacheKey()));
        // 多流子图前后需加空拷贝
        CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem, param.stream,
            dispatcher_));
    }
    bool isSetNormalMode = false; // 设置过一次就不需要再设置了
    for (u32 i = 0; i < sendDataSilces_.size(); ++i) {
        SendRecvSlice& slice = sendDataSilces_[i];
        LINK targetLink;
        CHK_RET(GetSendTargetLink(slice.remoteRank, targetLink));
        if (targetLink->GetTransportType() == TransportType::TRANS_TYPE_DEVICE_DIRECT) {
            CHK_RET(SetNormalMode(dispatcher_));
            isSetNormalMode = true;
            HCCL_INFO("[CollBatchSendRecvGroupExecutor][RunLoopBig]Send Set dispatcher NormalMode");         
            break;
        }
    }

    for (u32 i = 0; i < recvDataSilces_.size() && !isSetNormalMode; ++i) {
        SendRecvSlice& slice = recvDataSilces_[i];
        LINK targetLink;
        CHK_RET(GetRecvTargetLink(slice.remoteRank, targetLink));
        if (targetLink->GetTransportType() == TransportType::TRANS_TYPE_DEVICE_DIRECT) {
            CHK_RET(SetNormalMode(dispatcher_));
            HCCL_INFO("[CollBatchSendRecvGroupExecutor][RunLoopBig]Recv Set NormalMode dispatcher");
            break;
        }
    }
    CHK_RET(RunTasksBig(param));
    if (static_cast<bool>(topoMatcher_->GetExternalInputHcclEnableFfts())) {
        // 多流子图前后需加空拷贝
        CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem, param.stream, dispatcher_));
        CHK_RET(LaunchTaskExtend(dispatcher_, param.stream, algResResp_->slaveStreams));
        HCCL_INFO("LaunchTaskExtend!");
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::RunLoopSmall(OpParam& param)
{
    if (static_cast<bool>(topoMatcher_->GetExternalInputHcclEnableFfts())) {
        auto meta = HcclOpMetaInfo::GetOneForBatchSendRecv();
        CHK_RET(InitTask(dispatcher_, param.stream, meta.isEnableCache, meta.GetCacheKey()));
        // 多流子图前后需加空拷贝
        CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem, param.stream,
            dispatcher_));
    }
    bool isSetNormalMode = false; // 设置过一次就不需要再设置了
    for (u32 i = 0; i < sendDataSilces_.size(); ++i) {
        SendRecvSlice& slice = sendDataSilces_[i];
        LINK targetLink;
        CHK_RET(GetSendTargetLink(slice.remoteRank, targetLink));
        if (targetLink->GetTransportType() == TransportType::TRANS_TYPE_DEVICE_DIRECT) {
            CHK_RET(SetNormalMode(dispatcher_));
            isSetNormalMode = true;
            HCCL_INFO("[CollBatchSendRecvGroupExecutor][RunLoopSmall]Send Set NormalMode dispatcher");
            break;
        }
    }

    for (u32 i = 0; i < recvDataSilces_.size() && !isSetNormalMode; ++i) {
        SendRecvSlice& slice = recvDataSilces_[i];
        LINK targetLink;
        CHK_RET(GetRecvTargetLink(slice.remoteRank, targetLink));
        if (targetLink->GetTransportType() == TransportType::TRANS_TYPE_DEVICE_DIRECT) {
            CHK_RET(SetNormalMode(dispatcher_));
            HCCL_INFO("[CollBatchSendRecvGroupExecutor][RunLoopSmall]Recv Set NormalMode dispatcher");
            break;
        }
    }

    CHK_RET(ProcessDataSliceSmall(param));

    // Process RDMA tasks on dedicated RDMA streams via control stream
    if (!rdmaSendSlices_.empty() || !rdmaRecvSlices_.empty()) {
        // Main → control → work streams
        CHK_RET(MainNotifyRdmaControlStart(param.stream));
        CHK_RET(RdmaControlNotifySubStart());

        CHK_RET(QueueRdmaTasksBig());
        CHK_RET(LaunchTaskExtend(dispatcher_, param.stream, algResResp_->slaveStreams));

        // Work streams → control → main
        CHK_RET(SubNotifyRdmaControlFinish());
        CHK_RET(RdmaControlNotifyMainFinish(param.stream));
    }

    if (static_cast<bool>(topoMatcher_->GetExternalInputHcclEnableFfts())) {
        // 多流子图前后需加空拷贝
        CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem,
            algResResp_->cclOutputMem, param.stream, dispatcher_));
        CHK_RET(LaunchTaskExtend(dispatcher_, param.stream, algResResp_->slaveStreams));
        HCCL_INFO("LaunchTaskExtend!");
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::CalcSendSlices()
{
    sendDataSilcesBySendStream_.resize(sendStreamNum_);
    for (u32 i = 0; i < sendStreamNum_; i++) { // 一个个stream处理
        auto sendQueueInner = sendQueueBySendstream_[i];
        for (u32 j = 0; j < sendQueueInner.size(); j++) {
            HcclSendRecvItem* sendRecvItem = sendQueueInner[j];
            u32 unitSize = SIZE_TABLE[sendRecvItem->dataType];
            u64 maxCountPerLoop = CalcSendLoopMaxCount(unitSize);
            while (sendRecvItem->count > 0) {
                u8 *curInputPtr = static_cast<u8 *>(sendRecvItem->buf);
                CHK_PTR_NULL(curInputPtr);
                u64 curCount = (sendRecvItem->count > maxCountPerLoop) ? maxCountPerLoop : sendRecvItem->count;
                u64 curSize = curCount * unitSize; // 单位：字节
                sendDataSilcesBySendStream_[i].emplace_back(curInputPtr, curSize, sendRecvItem->remoteRank);
                sendRecvItem->count -= curCount;
                sendRecvItem->buf = static_cast<u8 *>(sendRecvItem->buf) + curSize;
            }
        }
    }
    for (u32 i = 0; i < sendStreamNum_; i++) {
        const auto& sendQueueInner = sendDataSilcesBySendStream_[i];
        for (const auto& slice : sendQueueInner){
            HCCL_INFO("[CalcSendSlices] sendstream[%u] slice.addr[%p], slice.size[%llu] slice.remoteRank[%u]", i, slice.addr, slice.size, slice.remoteRank);
        }
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::CalcRecvSlices()
{
    recvDataSilcesByRecvStream_.resize(recvStreamNum_);
    for (u32 i = 0; i < recvStreamNum_; i++) { // 按recvStream来放入dataSlice
        auto recvQueueInner = recvQueueByRecvstream_[i];
        for (u32 j = 0; j < recvQueueInner.size(); j++) {
            HcclSendRecvItem* sendRecvItem = recvQueueInner[j];
            u32 unitSize = SIZE_TABLE[sendRecvItem->dataType];
            u64 maxCountPerLoop = CalcRecvLoopMaxCount(unitSize);
            while (sendRecvItem->count > 0) {
                u8 *curOutputPtr = static_cast<u8 *>(sendRecvItem->buf);
                CHK_PTR_NULL(curOutputPtr);
                u64 curCount = (sendRecvItem->count > maxCountPerLoop) ? maxCountPerLoop : sendRecvItem->count;
                u64 curSize = curCount * unitSize; // 单位：字节
                recvDataSilcesByRecvStream_[i].emplace_back(curOutputPtr, curSize, sendRecvItem->remoteRank);
                sendRecvItem->count -= curCount;
                sendRecvItem->buf = static_cast<u8 *>(sendRecvItem->buf) + curSize;
            }
        }
    }
    for (u32 i = 0; i < recvStreamNum_; i++) {
        auto recvQueueInner = recvDataSilcesByRecvStream_[i];
        for (auto slice : recvQueueInner){
            HCCL_INFO("[CalcRecvSlices] recvstream[%u] slice.addr[%p], slice.size[%llu] slice.remoteRank[%u]", i, slice.addr, slice.size, slice.remoteRank);
        }
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::CalcRdmaSendSlices()
{
    while (!rdmaSendDeque_.empty()) {
        HcclSendRecvItem* sendRecvItem = rdmaSendDeque_.front();
        HCCL_INFO("[CollBatchSendRecvGroupExecutor][CalcRdmaSendSlices] tag[%s], remoteRank[%u], buf[%p], count[%llu],"
            "dataType[%s].", tag_.c_str(), sendRecvItem->remoteRank, sendRecvItem->buf,
            sendRecvItem->count, GetDataTypeEnumStr(sendRecvItem->dataType).c_str());
        u8 *curInputPtr = static_cast<u8 *>(sendRecvItem->buf);
        CHK_PTR_NULL(curInputPtr);
        u32 unitSize = SIZE_TABLE[sendRecvItem->dataType];
        u64 maxCountPerLoop = rdmaDataBlockSize_ / unitSize; // RDMA uses CCLOut_A half

        for (u64 countLeft = sendRecvItem->count, curCount = 0, curOffset = 0; countLeft > 0;
            countLeft -= curCount) {
            curInputPtr += curOffset;
            curCount = (countLeft > maxCountPerLoop) ? maxCountPerLoop : countLeft;
            u64 curSize = curCount * unitSize;
            rdmaSendSlices_.emplace_back(curInputPtr, curSize, sendRecvItem->remoteRank);
            HCCL_INFO("[CalcRdmaSendSlices] slice userAddr[%p], size[%llu], remoteRank[%u]",
                curInputPtr, curSize, sendRecvItem->remoteRank);
            curOffset = curSize;
        }
        rdmaSendDeque_.pop_front();
    }
    HCCL_INFO("[CalcRdmaSendSlices] Done! total slices[%zu]", rdmaSendSlices_.size());
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::CalcRdmaRecvSlices()
{
    while (!rdmaRecvDeque_.empty()) {
        HcclSendRecvItem* sendRecvItem = rdmaRecvDeque_.front();
        HCCL_INFO("[CollBatchSendRecvGroupExecutor][CalcRdmaRecvSlices] tag[%s], remoteRank[%u], buf[%p], count[%llu],"
            "dataType[%s].", tag_.c_str(), sendRecvItem->remoteRank, sendRecvItem->buf,
            sendRecvItem->count, GetDataTypeEnumStr(sendRecvItem->dataType).c_str());
        u8 *curOutputPtr = static_cast<u8*>(sendRecvItem->buf);
        CHK_PTR_NULL(curOutputPtr);
        u32 unitSize = SIZE_TABLE[sendRecvItem->dataType];
        u64 maxCountPerLoop = rdmaDataBlockSize_ / unitSize; // RDMA uses CCLOut_B half

        for (u64 countLeft = sendRecvItem->count, curCount = 0, curOffset = 0; countLeft > 0;
            countLeft -= curCount) {
            curOutputPtr += curOffset;
            curCount = (countLeft > maxCountPerLoop) ? maxCountPerLoop : countLeft;
            u64 curSize = curCount * unitSize;
            rdmaRecvSlices_.emplace_back(curOutputPtr, curSize, sendRecvItem->remoteRank);
            HCCL_INFO("[CalcRdmaRecvSlices] slice userAddr[%p], size[%llu], remoteRank[%u]",
                curOutputPtr, curSize, sendRecvItem->remoteRank);
            curOffset = curSize;
        }
        rdmaRecvDeque_.pop_front();
    }
    HCCL_INFO("[CalcRdmaRecvSlices] Done! total slices[%zu]", rdmaRecvSlices_.size());
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::CalcSendSlicesSmall()
{
    while (!sendDeque_.empty()) {
        HcclSendRecvItem* sendRecvItem = sendDeque_.front();
        HCCL_INFO("[CollBatchSendRecvGroupExecutor][CalcSendSlicesSmall] tag[%s], remoteRank[%u], buf[%p], count[%llu],"\
            "dataType[%s], sendRecvType[%d].", tag_.c_str(), sendRecvItem->remoteRank, sendRecvItem->buf,
            sendRecvItem->count, GetDataTypeEnumStr(sendRecvItem->dataType).c_str(), sendRecvItem->sendRecvType);
        u8 *curInputPtr = static_cast<u8 *>(sendRecvItem->buf);
        CHK_PTR_NULL(curInputPtr);
        u32 unitSize = SIZE_TABLE[sendRecvItem->dataType];
        u64 maxCountPerLoop = CalcSendLoopMaxCount(unitSize);

        for (u64 countLeft = sendRecvItem->count, curCount = 0, curOffset = 0; countLeft > 0;
            countLeft -= curCount) {
            curInputPtr += curOffset;
            curCount = (countLeft > maxCountPerLoop) ? maxCountPerLoop : countLeft;
            u64 curSize = curCount * unitSize; // 单位：字节
            sendDataSilces_.emplace_back(curInputPtr, curSize, sendRecvItem->remoteRank);
            HCCL_INFO("[CollBatchSendRecvGroupExecutor][CalcSendSlicesSmall] slice userAddr[%p], slice size[%llu], remoteRank[%u]", curInputPtr, curSize, sendRecvItem->remoteRank);
            curOffset = curSize;
        }
        sendDeque_.pop_front();
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::CalcRecvSlicesSmall()
{
    while (!recvDeque_.empty()) {
        HcclSendRecvItem* sendRecvItem = recvDeque_.front();
        HCCL_INFO("[CollBatchSendRecvGroupExecutor][CalcRecvSlicesSmall] tag[%s], remoteRank[%u], buf[%p], count[%llu],"\
            "dataType[%s], sendRecvType[%d].", tag_.c_str(), sendRecvItem ->remoteRank, sendRecvItem ->buf, sendRecvItem->count,
            GetDataTypeEnumStr(sendRecvItem->dataType).c_str(), sendRecvItem->sendRecvType);
        u8 *curOutputPtr = static_cast<u8*>(sendRecvItem->buf);
        CHK_PTR_NULL(curOutputPtr);
        u32 unitSize = SIZE_TABLE[sendRecvItem->dataType];
        u64 maxCountPerLoop = CalcRecvLoopMaxCount(unitSize);

        for (u64 countLeft = sendRecvItem->count, curCount = 0, curOffset = 0; countLeft > 0;
            countLeft -= curCount) {
            curOutputPtr += curOffset;
            curCount = (countLeft > maxCountPerLoop) ? maxCountPerLoop : countLeft;
            u64 curSize = curCount * unitSize; // 单位：字节
            recvDataSilces_.emplace_back(curOutputPtr, curSize, sendRecvItem->remoteRank);
            HCCL_INFO("[CollBatchSendRecvGroupExecutor][CalcRecvSlicesSmall] slice userAddr[%p], slice size[%llu], remoteRank[%u]", curOutputPtr, curSize, sendRecvItem->remoteRank);
            curOffset = curSize;
        }
        recvDeque_.pop_front();
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::SubNotifyMain(Stream& stream, u32 streamId) const
{
    CHK_RET(LocalNotify::Post(stream, dispatcher_, algResResp_->notifiesMain[streamId], PROF_STAGE_0));
    CHK_RET(LocalNotify::Wait(stream, dispatcher_, algResResp_->notifiesAux[streamId], PROF_STAGE_0));
    return HCCL_SUCCESS;
}

 HcclResult CollBatchSendRecvGroupExecutor::ProcessSendStreamDataSlice(Stream& stream, bool needStreamSync, 
 	bool retryEnable, bool isSendStream, u32 sendStreamId)
{
    SendRecvSlice& slice = isSendStream ? sendDataSilcesBySendStream_[sendStreamId].front() : sendDataSilces_.front();
    
    u64 offset = bufferSliceSize_ * (slice.remoteRank % sendStreamNum_);
    DeviceMem inCommMem = algResResp_->cclInputMem.range(offset, slice.size);
    HCCL_INFO("[ProcessSendStreamDataSlice] inCommMem ptr[%p], size[%llu]", inCommMem.ptr(), inCommMem.size());
    DeviceMem inMem(slice.addr, slice.size);
    CHK_RET(HcclD2DMemcpyAsync(dispatcher_, inCommMem, inMem, stream));
    if (needStreamSync) {
        if (isSendStream) {
            CHK_RET(SubNotifyMain(stream, sendStreamId));
        } else {
            CHK_RET(SubNotifyMain(stream, slice.remoteRank % sendStreamNum_));
        }
    }

    ExecMem execMem;
    execMem.inputMem = inCommMem;
    HcclResult ret = SendKernelRun(stream, execMem, slice.remoteRank, retryEnable);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[CollBatchSendRecvGroupExecutor][ProcessSendStreamDataSlice]errNo[0x%016llx]kernel run error, tag[%s], " \
        "input_ptr[%p], size[%llu]", HCCL_ERROR_CODE(ret), tag_.c_str(), execMem.inputMem.ptr(),
        slice.size), ret);
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::ProcessDataSliceSmall(OpParam& param)
{
    CHK_RET(MainPostSubWaitSmall(param.stream, algResResp_->slaveStreams[STREAM_INDEX_0]));
    while (!sendDataSilces_.empty() || !recvDataSilces_.empty()) {
        if(!sendDataSilces_.empty()) {
            CHK_RET(ProcessSendStreamDataSlice(param.stream, false, false));
            sendDataSilces_.pop_front();
        }
        if(!recvDataSilces_.empty()) {
            CHK_RET(ProcessRecvStreamDataSlice(algResResp_->slaveStreams[STREAM_INDEX_0], false, false));
            recvDataSilces_.pop_front();
        }
    }
    CHK_RET(MainWaitSubPostSmall(param.stream, algResResp_->slaveStreams[STREAM_INDEX_0]));
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::MainPostSubWaitSmall(Stream& mainStream, Stream& subStream) const
{
    CHK_RET(LocalNotify::Post(mainStream, dispatcher_, algResResp_->notifiesAux[STREAM_INDEX_0], PROF_STAGE_0));
    CHK_RET(LocalNotify::Wait(subStream, dispatcher_,
        algResResp_->notifiesAux[STREAM_INDEX_0], PROF_STAGE_0));
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::MainWaitSubPostSmall(Stream& mainStream, Stream& subStream) const
{
    CHK_RET(LocalNotify::Post(subStream, dispatcher_,
        algResResp_->notifiesMain[STREAM_INDEX_0], PROF_STAGE_0));

    CHK_RET(LocalNotify::Wait(mainStream, dispatcher_, algResResp_->notifiesMain[STREAM_INDEX_0],
        PROF_STAGE_0));
    return HCCL_SUCCESS;
}

// 主流通知RDMA控制流启动
HcclResult CollBatchSendRecvGroupExecutor::MainNotifyRdmaControlStart(Stream& mainStream)
{
    u32 rdmaControlStreamIdx = sendStreamNum_ + recvStreamNum_ + RDMA_STREAM_NUM;
    CHK_RET(LocalNotify::Post(mainStream, dispatcher_,
        algResResp_->notifiesAux[rdmaControlStreamIdx], PROF_STAGE_0));
    CHK_RET(LocalNotify::Wait(algResResp_->slaveStreams[rdmaControlStreamIdx], dispatcher_,
        algResResp_->notifiesAux[rdmaControlStreamIdx], PROF_STAGE_0));
    return HCCL_SUCCESS;
}

// RDMA控制流通知主流任务完成
HcclResult CollBatchSendRecvGroupExecutor::RdmaControlNotifyMainFinish(Stream& mainStream)
{
    u32 rdmaControlStreamIdx = sendStreamNum_ + recvStreamNum_ + RDMA_STREAM_NUM;
    CHK_RET(LocalNotify::Post(algResResp_->slaveStreams[rdmaControlStreamIdx], dispatcher_,
        algResResp_->notifiesMain[rdmaControlStreamIdx], PROF_STAGE_0));
    CHK_RET(LocalNotify::Wait(mainStream, dispatcher_,
        algResResp_->notifiesMain[rdmaControlStreamIdx], PROF_STAGE_0));
    return HCCL_SUCCESS;
}

// RDMA控制流通知从流启动任务
HcclResult CollBatchSendRecvGroupExecutor::RdmaControlNotifySubStart()
{
    u32 rdmaControlStreamIdx = sendStreamNum_ + recvStreamNum_ + RDMA_STREAM_NUM;
    Stream& rdmaControlStream = algResResp_->slaveStreams[rdmaControlStreamIdx];
    u32 rdmaSendStreamIdx = sendStreamNum_ + recvStreamNum_;
    u32 rdmaRecvStreamIdx = sendStreamNum_ + recvStreamNum_ + 1;

    // 控制流通知RDMA send从流
    CHK_RET(LocalNotify::Post(rdmaControlStream, dispatcher_,
        algResResp_->notifiesAux[rdmaSendStreamIdx], PROF_STAGE_0));
    CHK_RET(LocalNotify::Wait(algResResp_->slaveStreams[rdmaSendStreamIdx], dispatcher_,
        algResResp_->notifiesAux[rdmaSendStreamIdx], PROF_STAGE_0));

    // 控制流通知RDMA recv从流
    CHK_RET(LocalNotify::Post(rdmaControlStream, dispatcher_,
        algResResp_->notifiesAux[rdmaRecvStreamIdx], PROF_STAGE_0));
    CHK_RET(LocalNotify::Wait(algResResp_->slaveStreams[rdmaRecvStreamIdx], dispatcher_,
        algResResp_->notifiesAux[rdmaRecvStreamIdx], PROF_STAGE_0));

    return HCCL_SUCCESS;
}

// 从流通知RDMA控制流任务结束
HcclResult CollBatchSendRecvGroupExecutor::SubNotifyRdmaControlFinish()
{
    u32 rdmaControlStreamIdx = sendStreamNum_ + recvStreamNum_ + RDMA_STREAM_NUM;
    Stream& rdmaControlStream = algResResp_->slaveStreams[rdmaControlStreamIdx];
    u32 rdmaSendStreamIdx = sendStreamNum_ + recvStreamNum_;
    u32 rdmaRecvStreamIdx = sendStreamNum_ + recvStreamNum_ + 1;

    // RDMA send从流通知控制流
    CHK_RET(LocalNotify::Post(algResResp_->slaveStreams[rdmaSendStreamIdx], dispatcher_,
        algResResp_->notifiesMain[rdmaSendStreamIdx], PROF_STAGE_0));
    CHK_RET(LocalNotify::Wait(rdmaControlStream, dispatcher_,
        algResResp_->notifiesMain[rdmaSendStreamIdx], PROF_STAGE_0));

    // RDMA recv从流通知控制流
    CHK_RET(LocalNotify::Post(algResResp_->slaveStreams[rdmaRecvStreamIdx], dispatcher_,
        algResResp_->notifiesMain[rdmaRecvStreamIdx], PROF_STAGE_0));
    CHK_RET(LocalNotify::Wait(rdmaControlStream, dispatcher_,
        algResResp_->notifiesMain[rdmaRecvStreamIdx], PROF_STAGE_0));

    return HCCL_SUCCESS;
}

 HcclResult CollBatchSendRecvGroupExecutor::ProcessRecvStreamDataSlice(Stream& stream, bool needStreamSync, bool retryEnable, bool isRecvStream, u32 recvStreamId)
{
 	SendRecvSlice& slice = isRecvStream ? recvDataSilcesByRecvStream_[recvStreamId].front() :recvDataSilces_.front();
    
    ExecMem execMem;
    if (needStreamSync) {
        if (isRecvStream) {
            CHK_RET(SubNotifyMain(stream, recvStreamId + sendStreamNum_));
        } else {
            CHK_RET(SubNotifyMain(stream, slice.remoteRank % recvStreamNum_ + sendStreamNum_));
        }
    }
    LINK targetLink;
    CHK_RET(GetRecvTargetLink(slice.remoteRank, targetLink));
    if (topoAttr_.isDiffDeviceType || topoAttr_.superPodNum > 1 || 
            (topoAttr_.moduleNum > 1 && static_cast<bool>(topoMatcher_->GetExternalInputInterHccsDisable())) ||
            (topoAttr_.deviceType == DevType::DEV_TYPE_910B && targetLink->GetLinkType() == LinkType::LINK_ROCE)) {
        u64 offset = bufferSliceSize_ * (slice.remoteRank % recvStreamNum_);
        execMem.outputMem = algResResp_->cclOutputMem.range(offset, slice.size);
        HcclResult ret = RecvKernelRun(stream, execMem, slice.remoteRank, retryEnable);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[CollBatchSendRecvGroupExecutor][ProcessRecvStreamDataSlice]errNo[0x%016llx]kernel run error, tag[%s], " \
            "output_ptr[%p], size[%llu]", HCCL_ERROR_CODE(ret), tag_.c_str(), execMem.outputMem.ptr(),
            slice.size), ret);

        DeviceMem outMem(slice.addr, slice.size);
        DeviceMem outCommMem = execMem.outputMem;
        HCCL_INFO("[ProcessRecvStreamDataSlice] outMem ptr[%p], size[%llu]", outMem.ptr(), outMem.size());
        HCCL_INFO("[ProcessRecvStreamDataSlice] outCommMem ptr[%p], size[%llu]", outCommMem.ptr(), outCommMem.size());
        CHK_RET(HcclD2DMemcpyAsync(dispatcher_, outMem, outCommMem, stream));
    } else {
        DeviceMem outMem(slice.addr, slice.size);
        execMem.outputMem = outMem;
        HCCL_INFO("[ProcessRecvStreamDataSlice] DMA Reduce, outMem ptr[%p], size[%llu]", outMem.ptr(), outMem.size());
        HcclResult ret = RecvKernelRun(stream, execMem, slice.remoteRank, retryEnable);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[CollBatchSendRecvGroupExecutor][ProcessRecvStreamDataSlice]errNo[0x%016llx]kernel run error, tag[%s], " \
            "input_ptr[%p], size[%llu]", HCCL_ERROR_CODE(ret), tag_.c_str(), execMem.inputMem.ptr(),
            slice.size), ret);
    }
    return HCCL_SUCCESS;
}


u64 CollBatchSendRecvGroupExecutor::CalcSendLoopMaxCount(const u32 unitSize) const
{
    // 中转内存单次最多能够接受的input count
    u64 maxCountPerLoop = bufferSliceSize_ / unitSize;
    HCCL_WARNING("[CollBatchSendRecvGroupExecutor][CalcSendLoopMaxCount]" \
        "using default maxCountPerLoop[%llu] as CCLBuffSize / unitSize.", maxCountPerLoop);
    return maxCountPerLoop;
}

u64 CollBatchSendRecvGroupExecutor::CalcRecvLoopMaxCount(const u32 unitSize) const
{
    // 中转内存单次最多能够接受的output count
    u64 maxCountPerLoop = bufferSliceSize_ / unitSize;
    HCCL_WARNING("[CollBatchSendRecvGroupExecutor][CalcRecvLoopMaxCount]" \
        "using default maxCountPerLoop[%llu] as CCLBuffSize / unitSize.", maxCountPerLoop);
    return maxCountPerLoop;
}

HcclResult CollBatchSendRecvGroupExecutor::CalcStreamNum(u32& streamNum)
{
    if (topoAttr_.userRankSize == 1) {
        sendStreamNum_ = 0;
        recvStreamNum_ = 0;
        streamNum = 0;
        HCCL_INFO("[CollBatchSendRecvGroupExecutor] Only one rank, do not need substream, streamNum[%u]", streamNum);
        return HCCL_SUCCESS;
    }
    sendStreamNum_ = GROUP_MAX_CONCURRENT;
    recvStreamNum_ = GROUP_MAX_CONCURRENT;
    streamNum = sendStreamNum_ + recvStreamNum_ + RDMA_STREAM_NUM + RDMA_CONTROL_STREAM_NUM; // SDMA streams + RDMA work streams + RDMA control stream
    HCCL_INFO("[CollBatchSendRecvGroupExecutor][CalcStreamNum] tag_[%s], streamNum[%u].", tag_.c_str(), streamNum);
    return HCCL_SUCCESS;
}

REGISTER_EXEC("BatchSendRecvGroup", BatchSendRecvGroupExecutor, CollBatchSendRecvGroupExecutor);
} // namespace hccl