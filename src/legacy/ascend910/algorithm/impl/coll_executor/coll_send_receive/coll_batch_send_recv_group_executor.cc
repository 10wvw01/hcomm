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

CollBatchSendRecvGroupExecutor::CollBatchSendRecvGroupExecutor(const HcclDispatcher dispatcher,
    std::unique_ptr<TopoMatcher> &topoMatcher)
    : CollBatchSendRecvExecutor(dispatcher, topoMatcher)
{
}

HcclResult CollBatchSendRecvGroupExecutor::CalcPingPongHalfSize()
{
    u32 pingPongSliceNum = GROUP_MAX_CONCURRENT * 2;
    u32 alignSize = HCCL_MIN_SLICE_ALIGN_910B;
    bufferSliceSize_ = algResResp_->cclInputMem.size() / alignSize / pingPongSliceNum * alignSize;
    // RDMA每流slot大小 = CCLOut / 2 / sendStreamNum_，A半区按流分slot
    rdmaDataBlockSize_ = algResResp_->cclOutputMem.size() / alignSize / RDMA_CCLOUT_HALF_NUM / sendStreamNum_ * alignSize;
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

HcclResult CollBatchSendRecvGroupExecutor::CalcPodRange()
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
    podStartRank_ = topoAttr_.userRank - rankIdxInPod;
    podEndRank_ = podStartRank_ + devNumInlocalPod - 1;
    HCCL_INFO("[CalcPodRange] userRank[%u] pod[%u-%u] devNumInlocalPod[%u] rankIdxInPod[%u]",
        topoAttr_.userRank, podStartRank_, podEndRank_, devNumInlocalPod, rankIdxInPod);
    return HCCL_SUCCESS;
}

bool CollBatchSendRecvGroupExecutor::IsRemoteRankRdma(u32 remoteRank) const
{
    // pod内为SDMA，跨pod为RDMA
    return !(remoteRank >= podStartRank_ && remoteRank <= podEndRank_);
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
    CHK_RET(CalcPodRange());
    CHK_RET(CalcPingPongHalfSize()); // ping-pong double buffering + RDMA slot
    CHK_RET(OrganizeSendItemByStream());
    CHK_RET(OrganizeRecvItemByStream());

    CHK_RET(CalcSendSlices());
    CHK_RET(CalcRecvSlices());

    CHK_RET(RunLoop(param));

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

    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::ProcessPreloadedSendSlice(
    u32 streamIdx, u32& pendingSendCount, u32& nonEmptySendStream)
{
    u32 curPhase = sendCurPhase_[streamIdx];
    u32 loadedRank = sendLoadedRemoteRank_[streamIdx];
    u64 loadedSize = sendLoadedSize_[streamIdx];
    u64 kernelOffset = bufferSliceSize_ * (streamIdx * 2 + curPhase);
    u64 phaseOffset = bufferSliceSize_ * curPhase;

    HCCL_INFO("[RunTasks] SendStream[%u](loaded) phase[%u] offset[%llu] size[%llu] rank[%u]",
        streamIdx, curPhase, kernelOffset, loadedSize, loadedRank);

    // Step A.1: Record — notify remote data ready (TxPrepare + TxData)
    LINK sendTargetLink;
    CHK_RET(GetSendTargetLink(loadedRank, sendTargetLink));
    DeviceMem inCommMem = algResResp_->cclInputMem.range(kernelOffset, loadedSize);
    CHK_RET(sendTargetLink->TxPrepare(algResResp_->slaveStreams[streamIdx]));
    CHK_RET(sendTargetLink->TxData(UserMemType::OUTPUT_MEM, phaseOffset,
        inCommMem.ptr(), loadedSize, algResResp_->slaveStreams[streamIdx]));

    sendLoadedSize_[streamIdx] = 0;
    pendingSendCount--;

    // Step A.2: D2D next slice to OTHER half (only if same rank)
    if (!sendDataSilcesBySendStream_[streamIdx].empty()) {
        SendRecvSlice& nextSlice = sendDataSilcesBySendStream_[streamIdx].front();
        if (nextSlice.remoteRank == loadedRank) {
            u32 nextPhase = 1 - curPhase;
            u64 d2dOffset = bufferSliceSize_ * (streamIdx * 2 + nextPhase);
            DeviceMem d2dCommMem = algResResp_->cclInputMem.range(d2dOffset, nextSlice.size);
            DeviceMem inMem(nextSlice.addr, nextSlice.size);
            HCCL_INFO("[RunTasks] SendStream[%u] load next to phase[%u] offset[%llu] size[%llu]",
                streamIdx, nextPhase, d2dOffset, nextSlice.size);
            CHK_RET(HcclD2DMemcpyAsync(dispatcher_, d2dCommMem, inMem,
                algResResp_->slaveStreams[streamIdx]));
            sendLoadedSize_[streamIdx] = nextSlice.size;
            sendLoadedRemoteRank_[streamIdx] = nextSlice.remoteRank;
            sendCurPhase_[streamIdx] = nextPhase;
            sendDataSilcesBySendStream_[streamIdx].pop_front();
            pendingSendCount++;
            if (sendDataSilcesBySendStream_[streamIdx].empty()) {
                nonEmptySendStream--;
                HCCL_INFO("[RunTasks] nonEmptySendStream[%u]", nonEmptySendStream);
            }
        }
    }

    // Step A.3: Wait for remote ack (TxDone)
    CHK_RET(sendTargetLink->TxDone(algResResp_->slaveStreams[streamIdx]));
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::ProcessNewRankSendSlice(
    u32 streamIdx, u32& pendingSendCount, u32& nonEmptySendStream)
{
    SendRecvSlice& firstSlice = sendDataSilcesBySendStream_[streamIdx].front();
    u32 newRank = firstSlice.remoteRank;

    // Step B.1: D2D first slice to half A (phase 0)
    u64 offsetA = bufferSliceSize_ * (streamIdx * 2 + 0);
    DeviceMem commMemA = algResResp_->cclInputMem.range(offsetA, firstSlice.size);
    DeviceMem inMem(firstSlice.addr, firstSlice.size);
    HCCL_INFO("[RunTasks] SendStream[%u] preload rank[%u] to A offset[%llu] size[%llu]",
        streamIdx, newRank, offsetA, firstSlice.size);
    CHK_RET(HcclD2DMemcpyAsync(dispatcher_, commMemA, inMem,
        algResResp_->slaveStreams[streamIdx]));

    sendDataSilcesBySendStream_[streamIdx].pop_front();

    // Step B.2: Record from A
    LINK sendTargetLink;
    CHK_RET(GetSendTargetLink(newRank, sendTargetLink));
    CHK_RET(sendTargetLink->TxPrepare(algResResp_->slaveStreams[streamIdx]));
    CHK_RET(sendTargetLink->TxData(UserMemType::OUTPUT_MEM, 0,
        commMemA.ptr(), firstSlice.size, algResResp_->slaveStreams[streamIdx]));

    // Step B.3: D2D next to B (only if same rank)
    sendLoadedSize_[streamIdx] = 0;
    sendLoadedRemoteRank_[streamIdx] = newRank;
    sendCurPhase_[streamIdx] = 0;
    if (!sendDataSilcesBySendStream_[streamIdx].empty()) {
        SendRecvSlice& nextSlice = sendDataSilcesBySendStream_[streamIdx].front();
        if (nextSlice.remoteRank == newRank) {
            u64 offsetB = bufferSliceSize_ * (streamIdx * 2 + 1);
            DeviceMem commMemB = algResResp_->cclInputMem.range(offsetB, nextSlice.size);
            DeviceMem inMemB(nextSlice.addr, nextSlice.size);
            HCCL_INFO("[RunTasks] SendStream[%u] load next to B offset[%llu] size[%llu]",
                streamIdx, offsetB, nextSlice.size);
            CHK_RET(HcclD2DMemcpyAsync(dispatcher_, commMemB, inMemB,
                algResResp_->slaveStreams[streamIdx]));
            sendLoadedSize_[streamIdx] = nextSlice.size;
            sendLoadedRemoteRank_[streamIdx] = nextSlice.remoteRank;
            sendCurPhase_[streamIdx] = 1;
            sendDataSilcesBySendStream_[streamIdx].pop_front();
            pendingSendCount++;
            if (sendDataSilcesBySendStream_[streamIdx].empty()) {
                nonEmptySendStream--;
                HCCL_INFO("[RunTasks] nonEmptySendStream[%u]", nonEmptySendStream);
            }
        }
    } else {
        nonEmptySendStream--;
        HCCL_INFO("[RunTasks] nonEmptySendStream[%u]", nonEmptySendStream);
    }

    // Step B.4: Wait for remote ack (TxDone)
    CHK_RET(sendTargetLink->TxDone(algResResp_->slaveStreams[streamIdx]));
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::ProcessRecvSlice(
    u32 streamIdx, u32& nonEmptyRecvStream)
{
    SendRecvSlice& slice = recvDataSilcesByRecvStream_[streamIdx].front();

    // Reset phase to 0 when encountering a new rank
    if (slice.remoteRank != recvCurRemoteRank_[streamIdx]) {
        recvCurPhase_[streamIdx] = 0;
        recvCurRemoteRank_[streamIdx] = slice.remoteRank;
    }

    u32 curPhase = recvCurPhase_[streamIdx];
    u64 offset = bufferSliceSize_ * (streamIdx * 2 + curPhase);
    u64 phaseOffset = bufferSliceSize_ * (curPhase + (topoAttr_.userRank % sendStreamNum_) * 2);
    HCCL_INFO("[RunTasks] RecvStream[%u] phase[%u] offset[%llu] phaseOffset[%llu] size[%llu] rank[%u]",
        streamIdx, curPhase, offset, phaseOffset, slice.size, slice.remoteRank);

    LINK recvTargetLink;
    CHK_RET(GetRecvTargetLink(slice.remoteRank, recvTargetLink));

    CHK_RET(recvTargetLink->RxPrepare(algResResp_->slaveStreams[streamIdx + sendStreamNum_]));
    DeviceMem outMem(slice.addr, slice.size);
    CHK_RET(recvTargetLink->RxData(UserMemType::INPUT_MEM, phaseOffset,
        outMem.ptr(), slice.size, algResResp_->slaveStreams[streamIdx + sendStreamNum_]));
    HCCL_INFO("[RunTasks] RecvStream[%u] direct, outMem ptr[%p], size[%llu]",
        streamIdx, outMem.ptr(), outMem.size());
    CHK_RET(recvTargetLink->RxDone(algResResp_->slaveStreams[streamIdx + sendStreamNum_]));

    // Toggle phase for next slice of same rank
    recvCurPhase_[streamIdx] = 1 - curPhase;
    recvDataSilcesByRecvStream_[streamIdx].pop_front();
    if (recvDataSilcesByRecvStream_[streamIdx].empty()) {
        nonEmptyRecvStream--;
        HCCL_INFO("[RunTasks] nonEmptyRecvStream[%u]", nonEmptyRecvStream);
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::RunTasks(OpParam& param)
{
    // sendDataSilcesBySendStream_/recvDataSilcesByRecvStream_已由CalcSendSlices/CalcRecvSlices
    // 统一填充（SDMA+RDMA，按remoteRank % streamNum分发，isRdma区分类型）。
    u32 nonEmptySendStream = 0;
    u32 nonEmptyRecvStream = 0;
    for (u32 i = 0; i < sendStreamNum_; i++) {
        if (!sendDataSilcesBySendStream_[i].empty()) nonEmptySendStream++;
    }
    for (u32 i = 0; i < recvStreamNum_; i++) {
        if (!recvDataSilcesByRecvStream_[i].empty()) nonEmptyRecvStream++;
    }

    CHK_RET(MainPostSubWait(param.stream));

    // Initialize ping-pong state (SDMA only; RDMA不做ping-pong)
    sendCurPhase_.resize(sendStreamNum_, 0);
    sendLoadedSize_.resize(sendStreamNum_, 0);
    sendLoadedRemoteRank_.resize(sendStreamNum_, 0);
    recvCurPhase_.resize(recvStreamNum_, 0);
    recvCurRemoteRank_.resize(recvStreamNum_, 0);

    u32 pendingSendCount = 0;

    while (pendingSendCount > 0 || nonEmptySendStream > 0 || nonEmptyRecvStream > 0) {
        HCCL_INFO("[RunTasks] pending[%u] sendStream[%u] recvStream[%u]",
            pendingSendCount, nonEmptySendStream, nonEmptyRecvStream);

        // ============ SEND streams (SDMA ping-pong / RDMA 直接发送) ============
        for (u32 i = 0; i < sendStreamNum_; i++) {
            if (sendLoadedSize_[i] > 0) {
                // 有预加载的SDMA slice，先发送（ping-pong）
                CHK_RET(ProcessPreloadedSendSlice(i, pendingSendCount, nonEmptySendStream));
            } else if (!sendDataSilcesBySendStream_[i].empty()) {
                SendRecvSlice& slice = sendDataSilcesBySendStream_[i].front();
                if (slice.isRdma) {
                    // RDMA任务：正常发送，无ping-pong，使用CCLOut_A半区
                    CHK_RET(ProcessRdmaSendSlice(i, nonEmptySendStream));
                } else {
                    // SDMA任务：走ping-pong
                    CHK_RET(ProcessNewRankSendSlice(i, pendingSendCount, nonEmptySendStream));
                }
            }
        }

        // ============ RECV streams (SDMA ping-pong / RDMA 直接接收) ============
        for (u32 i = 0; i < recvStreamNum_; i++) {
            if (recvDataSilcesByRecvStream_[i].empty()) {
                continue;
            }
            SendRecvSlice& slice = recvDataSilcesByRecvStream_[i].front();
            if (slice.isRdma) {
                // RDMA任务：直接接收，无ping-pong，使用CCLOut_B半区
                CHK_RET(ProcessRdmaRecvSlice(i, nonEmptyRecvStream));
            } else {
                // SDMA任务：走ping-pong
                CHK_RET(ProcessRecvSlice(i, nonEmptyRecvStream));
            }
        }

        CHK_RET(LaunchTaskExtend(dispatcher_, param.stream, algResResp_->slaveStreams));
    }
    CHK_RET(MainWaitSubPost(param.stream));
    CHK_RET(LaunchTaskExtend(dispatcher_, param.stream, algResResp_->slaveStreams));
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::ProcessRdmaSendSlice(u32 streamIdx, u32& nonEmptySendStream)
{
    SendRecvSlice& slice = sendDataSilcesBySendStream_[streamIdx].front();
    // CCLOut半区A按流分slot：本流send scratch offset = rdmaDataBlockSize_ * streamIdx
    const u64 sendScratchOffset = rdmaDataBlockSize_ * streamIdx;
    DeviceMem sendScratchMem = algResResp_->cclOutputMem.range(sendScratchOffset, slice.size);
    DeviceMem inMem(slice.addr, slice.size);
    HCCL_INFO("[RunTasks] RdmaSendStream[%u] D2D user[%p] -> CCLOut_A[%p] offset[%llu] size[%llu] rank[%u]",
        streamIdx, inMem.ptr(), sendScratchMem.ptr(), sendScratchOffset, slice.size, slice.remoteRank);
    CHK_RET(HcclD2DMemcpyAsync(dispatcher_, sendScratchMem, inMem,
        algResResp_->slaveStreams[streamIdx]));

    // Tx: 本地CCLOut_A slot -> 远端CCLOut_B slot。
    // 远端slot索引 = 本rank在远端对应的recv流索引 = topoAttr_.userRank % recvStreamNum_。
    // 远端CCLOut_B基址 = rdmaDataBlockSize_ * sendStreamNum_ (= CCLOut/2)。
    const u64 remoteRecvBase = rdmaDataBlockSize_ * sendStreamNum_;
    const u64 remoteDstOffset = remoteRecvBase + rdmaDataBlockSize_ * (topoAttr_.userRank % recvStreamNum_);
    LINK sendTargetLink;
    CHK_RET(GetSendTargetLink(slice.remoteRank, sendTargetLink));
    CHK_RET(sendTargetLink->TxPrepare(algResResp_->slaveStreams[streamIdx]));
    CHK_RET(sendTargetLink->TxData(UserMemType::OUTPUT_MEM, remoteDstOffset,
        sendScratchMem.ptr(), slice.size, algResResp_->slaveStreams[streamIdx]));
    CHK_RET(sendTargetLink->TxDone(algResResp_->slaveStreams[streamIdx]));

    sendDataSilcesBySendStream_[streamIdx].pop_front();
    if (sendDataSilcesBySendStream_[streamIdx].empty() && sendLoadedSize_[streamIdx] == 0) {
        nonEmptySendStream--;
        HCCL_INFO("[RunTasks] nonEmptySendStream[%u]", nonEmptySendStream);
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::ProcessRdmaRecvSlice(u32 streamIdx, u32& nonEmptyRecvStream)
{
    SendRecvSlice& slice = recvDataSilcesByRecvStream_[streamIdx].front();
    // CCLOut半区B按流分slot：本流recv scratch offset = CCLOut/2 + rdmaDataBlockSize_ * streamIdx。
    // streamIdx == slice.remoteRank % recvStreamNum_，与发送方写入的远端slot索引一致。
    const u64 remoteRecvBase = rdmaDataBlockSize_ * sendStreamNum_;
    const u64 recvScratchOffset = remoteRecvBase + rdmaDataBlockSize_ * streamIdx;
    DeviceMem recvScratchMem = algResResp_->cclOutputMem.range(recvScratchOffset, slice.size);

    LINK recvTargetLink;
    CHK_RET(GetRecvTargetLink(slice.remoteRank, recvTargetLink));
    CHK_RET(recvTargetLink->RxPrepare(algResResp_->slaveStreams[streamIdx + sendStreamNum_]));
    CHK_RET(recvTargetLink->RxData(UserMemType::OUTPUT_MEM, recvScratchOffset,
        recvScratchMem.ptr(), slice.size, algResResp_->slaveStreams[streamIdx + sendStreamNum_]));
    CHK_RET(recvTargetLink->RxDone(algResResp_->slaveStreams[streamIdx + sendStreamNum_]));

    // D2D: CCLOut_B -> user output
    DeviceMem outMem(slice.addr, slice.size);
    HCCL_INFO("[RunTasks] RdmaRecvStream[%u] D2D CCLOut_B[%p] offset[%llu] -> user[%p] size[%llu] rank[%u]",
        streamIdx, recvScratchMem.ptr(), recvScratchOffset, outMem.ptr(), slice.size, slice.remoteRank);
    CHK_RET(HcclD2DMemcpyAsync(dispatcher_, outMem, recvScratchMem,
        algResResp_->slaveStreams[streamIdx + sendStreamNum_]));

    recvDataSilcesByRecvStream_[streamIdx].pop_front();
    if (recvDataSilcesByRecvStream_[streamIdx].empty()) {
        nonEmptyRecvStream--;
        HCCL_INFO("[RunTasks] nonEmptyRecvStream[%u]", nonEmptyRecvStream);
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::SetNormalModeIfDeviceDirect()
{
    for (const auto& q : sendDataSilcesBySendStream_) {
        for (const auto& slice : q) {
            LINK targetLink;
            CHK_RET(GetSendTargetLink(slice.remoteRank, targetLink));
            if (targetLink->GetTransportType() == TransportType::TRANS_TYPE_DEVICE_DIRECT) {
                CHK_RET(SetNormalMode(dispatcher_));
                HCCL_INFO("[CollBatchSendRecvGroupExecutor]Send Set dispatcher NormalMode");
                return HCCL_SUCCESS;
            }
        }
    }

    for (const auto& q : recvDataSilcesByRecvStream_) {
        for (const auto& slice : q) {
            LINK targetLink;
            CHK_RET(GetRecvTargetLink(slice.remoteRank, targetLink));
            if (targetLink->GetTransportType() == TransportType::TRANS_TYPE_DEVICE_DIRECT) {
                CHK_RET(SetNormalMode(dispatcher_));
                HCCL_INFO("[CollBatchSendRecvGroupExecutor]Recv Set NormalMode dispatcher");
                return HCCL_SUCCESS;
            }
        }
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::RunLoop(OpParam& param)
{
    if (static_cast<bool>(topoMatcher_->GetExternalInputHcclEnableFfts())) {
        auto meta = HcclOpMetaInfo::GetOneForBatchSendRecv();
        CHK_RET(InitTask(dispatcher_, param.stream, meta.isEnableCache, meta.GetCacheKey()));
        // 多流子图前后需加空拷贝
        CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem, param.stream,
            dispatcher_));
    }
    CHK_RET(SetNormalModeIfDeviceDirect());
    CHK_RET(RunTasks(param));
    if (static_cast<bool>(topoMatcher_->GetExternalInputHcclEnableFfts())) {
        // 多流子图前后需加空拷贝
        CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem, param.stream, dispatcher_));
        CHK_RET(LaunchTaskExtend(dispatcher_, param.stream, algResResp_->slaveStreams));
        HCCL_INFO("LaunchTaskExtend!");
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::CalcSendSlices()
{
    // 统一计算SDMA+RDMA slice：按IsRemoteRankRdma判定类型，
    // SDMA用bufferSliceSize_(CCLIn)做ping-pong，RDMA用rdmaDataBlockSize_(CCLOut每流slot)无ping-pong。
    sendDataSilcesBySendStream_.resize(sendStreamNum_);
    for (u32 i = 0; i < sendStreamNum_; i++) {
        auto sendQueueInner = sendQueueBySendstream_[i];
        for (u32 j = 0; j < sendQueueInner.size(); j++) {
            HcclSendRecvItem* sendRecvItem = sendQueueInner[j];
            u32 unitSize = SIZE_TABLE[sendRecvItem->dataType];
            bool isRdma = IsRemoteRankRdma(sendRecvItem->remoteRank);
            u64 maxCountPerLoop = isRdma ? (rdmaDataBlockSize_ / unitSize) : CalcSendLoopMaxCount(unitSize);
            while (sendRecvItem->count > 0) {
                u8 *curInputPtr = static_cast<u8 *>(sendRecvItem->buf);
                CHK_PTR_NULL(curInputPtr);
                u64 curCount = (sendRecvItem->count > maxCountPerLoop) ? maxCountPerLoop : sendRecvItem->count;
                u64 curSize = curCount * unitSize;
                sendDataSilcesBySendStream_[i].emplace_back(curInputPtr, curSize, sendRecvItem->remoteRank, isRdma);
                sendRecvItem->count -= curCount;
                sendRecvItem->buf = static_cast<u8 *>(sendRecvItem->buf) + curSize;
            }
        }
    }
    for (u32 i = 0; i < sendStreamNum_; i++) {
        const auto& sendQueueInner = sendDataSilcesBySendStream_[i];
        for (const auto& slice : sendQueueInner){
            HCCL_INFO("[CalcSendSlices] sendstream[%u] addr[%p] size[%llu] rank[%u] isRdma[%d]",
                i, slice.addr, slice.size, slice.remoteRank, slice.isRdma);
        }
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::CalcRecvSlices()
{
    recvDataSilcesByRecvStream_.resize(recvStreamNum_);
    for (u32 i = 0; i < recvStreamNum_; i++) {
        auto recvQueueInner = recvQueueByRecvstream_[i];
        for (u32 j = 0; j < recvQueueInner.size(); j++) {
            HcclSendRecvItem* sendRecvItem = recvQueueInner[j];
            u32 unitSize = SIZE_TABLE[sendRecvItem->dataType];
            bool isRdma = IsRemoteRankRdma(sendRecvItem->remoteRank);
            u64 maxCountPerLoop = isRdma ? (rdmaDataBlockSize_ / unitSize) : CalcRecvLoopMaxCount(unitSize);
            while (sendRecvItem->count > 0) {
                u8 *curOutputPtr = static_cast<u8 *>(sendRecvItem->buf);
                CHK_PTR_NULL(curOutputPtr);
                u64 curCount = (sendRecvItem->count > maxCountPerLoop) ? maxCountPerLoop : sendRecvItem->count;
                u64 curSize = curCount * unitSize;
                recvDataSilcesByRecvStream_[i].emplace_back(curOutputPtr, curSize, sendRecvItem->remoteRank, isRdma);
                sendRecvItem->count -= curCount;
                sendRecvItem->buf = static_cast<u8 *>(sendRecvItem->buf) + curSize;
            }
        }
    }
    for (u32 i = 0; i < recvStreamNum_; i++) {
        auto recvQueueInner = recvDataSilcesByRecvStream_[i];
        for (auto slice : recvQueueInner){
            HCCL_INFO("[CalcRecvSlices] recvstream[%u] addr[%p] size[%llu] rank[%u] isRdma[%d]",
                i, slice.addr, slice.size, slice.remoteRank, slice.isRdma);
        }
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
    streamNum = sendStreamNum_ + recvStreamNum_; // SDMA与RDMA共享同一批发送/接收从流，不申请额外RDMA流
    HCCL_INFO("[CollBatchSendRecvGroupExecutor][CalcStreamNum] tag_[%s], streamNum[%u].", tag_.c_str(), streamNum);
    return HCCL_SUCCESS;
}

REGISTER_EXEC("BatchSendRecvGroup", BatchSendRecvGroupExecutor, CollBatchSendRecvGroupExecutor);
} // namespace hccl