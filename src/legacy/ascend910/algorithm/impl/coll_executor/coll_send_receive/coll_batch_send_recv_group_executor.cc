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

/* ==================================================================
 * 拓扑信息获取 — 对齐CollRunAlltoAllDirectFullmesh::GetLocalSDMAGroupInfo
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::GetLocalSDMAGroupInfo(const u32 userRank,
    u32& devNumInlocalPod, u32& rankIdxInPod)
{
    (void) userRank;
    bool isA2MultiModule = topoAttr_.deviceType == DevType::DEV_TYPE_910B &&
                            !topoAttr_.isSingleMeshAggregation;
    if (static_cast<bool>(topoMatcher_->GetExternalInputInterHccsDisable()) || isA2MultiModule) {
        CHK_RET(topoMatcher_->GetLocalServerRankSize(topoAttr_.userRank, devNumInlocalPod, rankIdxInPod));
    } else {
        CHK_RET(topoMatcher_->GetLocalSuperPodRankSize(topoAttr_.userRank, devNumInlocalPod, rankIdxInPod));
    }
    CHK_PRT_RET(devNumInlocalPod == INVALID_VALUE_RANKSIZE,
        HCCL_ERROR("[CollBatchSendRecvGroupExecutor][GetLocalSDMAGroupInfo]get local superPod total ranksize failed."),
        HCCL_E_PARA);
    return HCCL_SUCCESS;
}

/* ==================================================================
 * Rank分组 — 将sendDeque_/recvDeque_中的item按remoteRank组织
 * 对应: vector<deque<HcclSendRecvItem*>>, 每个deque对应一个rank
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::OrganizeItemsByRank()
{
    sendItemsByRank_.resize(topoAttr_.userRankSize);
    recvItemsByRank_.resize(topoAttr_.userRankSize);
    sendLengthByRank_.resize(topoAttr_.userRankSize, 0);
    recvLengthByRank_.resize(topoAttr_.userRankSize, 0);
    commRankSet_.clear();

    // 将sendDeque_中的item按remoteRank分组
    while (!sendDeque_.empty()) {
        HcclSendRecvItem* item = sendDeque_.front();
        CHK_PTR_NULL(item);
        u32 rank = item->remoteRank;
        sendItemsByRank_[rank].push_back(item);
        u64 byteSize = item->count * SIZE_TABLE[item->dataType];
        sendLengthByRank_[rank] += byteSize;
        commRankSet_.insert(rank);
        sendDeque_.pop_front();
    }

    // 将recvDeque_中的item按remoteRank分组
    while (!recvDeque_.empty()) {
        HcclSendRecvItem* item = recvDeque_.front();
        CHK_PTR_NULL(item);
        u32 rank = item->remoteRank;
        recvItemsByRank_[rank].push_back(item);
        u64 byteSize = item->count * SIZE_TABLE[item->dataType];
        recvLengthByRank_[rank] += byteSize;
        commRankSet_.insert(rank);
        recvDeque_.pop_front();
    }

    HCCL_INFO("[OrganizeItemsByRank] commRankSet_.size[%zu]", commRankSet_.size());
    for (u32 r = 0; r < topoAttr_.userRankSize; r++) {
        if (sendLengthByRank_[r] > 0 || recvLengthByRank_[r] > 0) {
            HCCL_INFO("[OrganizeItemsByRank] rank[%u] sendLen[%llu] recvLen[%llu] sendItems[%zu] recvItems[%zu]",
                r, sendLengthByRank_[r], recvLengthByRank_[r],
                sendItemsByRank_[r].size(), recvItemsByRank_[r].size());
        }
    }
    return HCCL_SUCCESS;
}

/* ==================================================================
 * 缓冲区参数计算 — 对齐AlltoAllVDirectFullMesh::Prepare
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::PrepareFullMeshBuffers()
{
    podStartRank_ = topoAttr_.userRank - rankIdxInPod_;
    podEndRank_ = podStartRank_ + devNumInlocalPod_ - 1;
    sdmaConcurrentNum_ = (devNumInlocalPod_ > ALLTOALLV_DIRECT_FULLMESH_SDMA_CONCURRENT_SIZE) ?
        (ALLTOALLV_DIRECT_FULLMESH_SDMA_CONCURRENT_SIZE) : (devNumInlocalPod_);

    HCCL_DEBUG("[PrepareFullMeshBuffers] devNumInlocalPod_[%u] podStartRank_[%u] podEndRank_[%u] "
        "sdmaConcurrentNum_[%u]", devNumInlocalPod_, podStartRank_, podEndRank_, sdmaConcurrentNum_);

    // 判断大count
    u64 maxSendLen = CalcMaxSendLen();
    isBigCount_ = (maxSendLen > ALLTOALLV_DIRECT_FULLMESH_BIG_SIZE) ? true : false;

    // 计算sdmaDataBlockSize_
    u32 blockGroup = isBigCount_ ? 2 : 1;
    sdmaDataBlockSize_ = (algResResp_->cclInputMem.size() / std::max(1u, sdmaConcurrentNum_ * blockGroup));
    if (sdmaDataBlockSize_ > HCCL_MIN_SLICE_ALIGN_910B) {
        sdmaDataBlockSize_ = (sdmaDataBlockSize_ / HCCL_MIN_SLICE_ALIGN_910B) * HCCL_MIN_SLICE_ALIGN_910B;
    }
    CHK_PRT_RET(sdmaDataBlockSize_ == 0,
        HCCL_ERROR("[PrepareFullMeshBuffers] sdmaDataBlockSize_ is zero."), HCCL_E_INTERNAL);

    HCCL_DEBUG("[PrepareFullMeshBuffers] sdmaDataBlockSize_[%llu] isBigCount_[%d] maxSendLen[%llu]",
        sdmaDataBlockSize_, isBigCount_, maxSendLen);

    // 计算每个rank的子步数
    for (u32 destRank = podStartRank_; destRank <= podEndRank_; destRank++) {
        if (destRank == topoAttr_.userRank) continue;
        u32 currRankSendSubStep = ((sendLengthByRank_[destRank] + sdmaDataBlockSize_ - 1) / sdmaDataBlockSize_);
        sendNumSubStep_[destRank] = currRankSendSubStep;
        u32 currRankRecvSubStep = ((recvLengthByRank_[destRank] + sdmaDataBlockSize_ - 1) / sdmaDataBlockSize_);
        recvNumSubStep_[destRank] = currRankRecvSubStep;
    }

    // 总通信轮次
    commRounds_ = (devNumInlocalPod_ + sdmaConcurrentNum_ - 1) / sdmaConcurrentNum_;

    return HCCL_SUCCESS;
}

u64 CollBatchSendRecvGroupExecutor::CalcMaxSendLen()
{
    u64 maxSendLen = 0;
    for (u32 r = 0; r < topoAttr_.userRankSize; r++) {
        maxSendLen = std::max(maxSendLen, sendLengthByRank_[r]);
    }
    return maxSendLen;
}

/* ==================================================================
 * 链路表构建 — 对每个通信rank获取transport链路
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::BuildLinkTable()
{
    sendLinks_.resize(topoAttr_.userRankSize);
    recvLinks_.resize(topoAttr_.userRankSize);

    for (u32 rank : commRankSet_) {
        if (rank == topoAttr_.userRank) continue;
        CHK_RET(GetSendTargetLink(rank, sendLinks_[rank]));
        CHK_RET(GetRecvTargetLink(rank, recvLinks_[rank]));
        HCCL_INFO("[BuildLinkTable] rank[%u] sendLink[%p] recvLink[%p]",
            rank, sendLinks_[rank].get(), recvLinks_[rank].get());
    }
    return HCCL_SUCCESS;
}

/* ==================================================================
 * 从流分配 — 对齐AlltoAllVDirectFullMesh::GenerateSubStreamInfo
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::AllocateSubStreams()
{
    u32 totalSubstreamSize = isBigCount_ ? (sdmaConcurrentNum_ * 2) : sdmaConcurrentNum_;
    const auto& slaveStreams = algResResp_->slaveStreams;
    const auto& notifiesMain = algResResp_->notifiesMain;
    const auto& notifiesAux = algResResp_->notifiesAux;

    if (slaveStreams.size() < totalSubstreamSize ||
        notifiesMain.size() < totalSubstreamSize ||
        notifiesAux.size() < totalSubstreamSize) {
        HCCL_ERROR("[AllocateSubStreams] subStreamsSize[%zu] notifiesMainSize[%zu] notifiesAuxSize[%zu] "
            "is smaller than totalSubstreamSize[%u]",
            slaveStreams.size(), notifiesMain.size(), notifiesAux.size(), totalSubstreamSize);
        return HCCL_E_PARA;
    }

    u32 index = 0;
    for (u32 sdmaIdx = 0; sdmaIdx < sdmaConcurrentNum_; sdmaIdx++) {
        sdmaSubStreams_.push_back(slaveStreams[index]);
        sdmaSignalMainToSub_.push_back(notifiesMain[index]);
        sdmaSignalSubToMain_.push_back(notifiesAux[index]);
        index++;
    }

    if (isBigCount_) {
        for (u32 localIdx = 0; localIdx < sdmaConcurrentNum_; localIdx++) {
            localSubStreams_.push_back(slaveStreams[index]);
            localSignalMainToSub_.push_back(notifiesMain[index]);
            localSignalSubToMain_.push_back(notifiesAux[index]);
            index++;
        }
    }

    HCCL_INFO("[AllocateSubStreams] sdmaSubStreams_[%zu] localSubStreams_[%zu]",
        sdmaSubStreams_.size(), localSubStreams_.size());
    return HCCL_SUCCESS;
}

/* ==================================================================
 * CalcStreamNum — 计算需要的从流数量
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::CalcStreamNum(u32& streamNum)
{
    if (topoAttr_.userRankSize == 1) {
        streamNum = 0;
        HCCL_INFO("[CalcStreamNum] Only one rank, streamNum[%u]", streamNum);
        return HCCL_SUCCESS;
    }

    u32 devNumInlocalPod = INVALID_VALUE_RANKSIZE;
    u32 rankIdxInPod = INVALID_VALUE_RANKID;
    CHK_RET(GetLocalSDMAGroupInfo(topoAttr_.userRank, devNumInlocalPod, rankIdxInPod));

    u32 sdmaConcurrent = (devNumInlocalPod > ALLTOALLV_DIRECT_FULLMESH_SDMA_CONCURRENT_SIZE) ?
        (ALLTOALLV_DIRECT_FULLMESH_SDMA_CONCURRENT_SIZE) : devNumInlocalPod;

    // SDMA子流 + big-count本地拷贝子流
    streamNum = sdmaConcurrent * 2;

    HCCL_INFO("[CalcStreamNum] tag_[%s] streamNum[%u]", tag_.c_str(), streamNum);
    return HCCL_SUCCESS;
}

/* ==================================================================
 * Rank配对 — 对齐UpdatePartialCommunicationRankSet
 * ================================================================== */
void CollBatchSendRecvGroupExecutor::UpdatePartialCommunicationRankSet(u32 roundIdx, u32 groupRankSize,
    std::vector<std::vector<std::pair<u32,u32>>> &partialCommRankSet)
{
    partialCommRankSet.clear();
    partialCommRankSet.resize(RANK_SET_COMPUTE_CONST + 1);
    u32 pairNumPerRound = sdmaConcurrentNum_ / RANK_SET_COMPUTE_CONST;
    u32 pairSize = (groupRankSize < sdmaConcurrentNum_) ?
        (groupRankSize + RANK_SET_COMPUTE_CONST - 1) / RANK_SET_COMPUTE_CONST : pairNumPerRound;

    u32 podSize = devNumInlocalPod_;
    for (u32 i = roundIdx * pairNumPerRound + 1;
         i < (roundIdx * pairNumPerRound + pairSize + 1); i++) {
        u32 leftRemoteRank = podStartRank_ + (rankIdxInPod_ + podSize - i) % podSize;
        u32 rightRemoteRank = podStartRank_ + (rankIdxInPod_ + i) % podSize;

        if (leftRemoteRank == rightRemoteRank) {
            // 奇数podSize时的中间rank
            if (commRankSet_.find(leftRemoteRank) != commRankSet_.end()) {
                partialCommRankSet[2].push_back(std::make_pair(leftRemoteRank, leftRemoteRank));
            }
        } else {
            if (commRankSet_.find(leftRemoteRank) != commRankSet_.end() ||
                commRankSet_.find(rightRemoteRank) != commRankSet_.end()) {
                partialCommRankSet[0].push_back(std::make_pair(leftRemoteRank, leftRemoteRank));
                partialCommRankSet[1].push_back(std::make_pair(rightRemoteRank, rightRemoteRank));
            }
        }
        HCCL_DEBUG("[UpdatePartialCommunicationRankSet] round[%u] userRank[%u] i[%u] "
            "leftRemoteRank[%u] rightRemoteRank[%u]",
            roundIdx, topoAttr_.userRank, i, leftRemoteRank, rightRemoteRank);
    }
    HCCL_DEBUG("[UpdatePartialCommunicationRankSet] round[%u] partialCommRankSet total size[%zu]",
        roundIdx, partialCommRankSet[0].size() + partialCommRankSet[1].size() + partialCommRankSet[2].size());
}

/* ==================================================================
 * CalcNumSubSteps — 对齐AlltoAllVDirectFullMesh::CalcNumSubStep
 * ================================================================== */
u32 CollBatchSendRecvGroupExecutor::CalcNumSubSteps()
{
    u32 numSubStep = 0;
    for (u32 destRank = podStartRank_; destRank <= podEndRank_; destRank++) {
        if (destRank == topoAttr_.userRank) continue;
        u32 currRankSendSubStep = ((sendLengthByRank_[destRank] + sdmaDataBlockSize_ - 1) / sdmaDataBlockSize_);
        sendNumSubStep_[destRank] = currRankSendSubStep;
        u32 currRankRecvSubStep = ((recvLengthByRank_[destRank] + sdmaDataBlockSize_ - 1) / sdmaDataBlockSize_);
        recvNumSubStep_[destRank] = currRankRecvSubStep;
        numSubStep = std::max(numSubStep, std::max(currRankSendSubStep, currRankRecvSubStep));
    }
    HCCL_DEBUG("[CalcNumSubSteps] userRank[%u] max step[%u]", topoAttr_.userRank, numSubStep);
    return numSubStep;
}

/* ==================================================================
 * UpdateCurrRankSendInfo — 对齐AlltoAllVDirectFullMesh::UpdateCurrRankSendInfo
 * 注意: userInOffset在这里是各rank打包缓冲区内偏移, 在PrepareIntraData中使用
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::UpdateCurrRankSendInfo(u32 step, u32 roundIdx,
    u32 side, u32 destRank, std::vector<SendDataBlock>& sendInfo, u32 maxSendStep)
{
    u64 remainSendLen = sendLengthByRank_[destRank];
    if (remainSendLen == 0) return HCCL_SUCCESS;

    u64 scratchOffset = 0;
    u32 bufferIdx = 0;
    u32 podSize = devNumInlocalPod_;
    u32 pairNum = sdmaConcurrentNum_ / RANK_SET_COMPUTE_CONST;

    if (sdmaConcurrentNum_ == 1) {
        bufferIdx = 0;
    } else if (side == 0) {
        u32 gap = (topoAttr_.userRank - destRank + podSize) % podSize;
        bufferIdx = pairNum - (gap - roundIdx * pairNum);
    } else if (side == 1) {
        u32 gap = (destRank - topoAttr_.userRank + podSize) % podSize;
        bufferIdx = pairNum - 1 + (gap - roundIdx * pairNum);
    } else {
        bufferIdx = 0;
    }

    if (isBigCount_ && (roundIdx % RANK_SET_COMPUTE_CONST != 0)) {
        bufferIdx += sdmaConcurrentNum_;
    }

    scratchOffset = bufferIdx * sdmaDataBlockSize_;

    u64 dataOffset = 0;
    for (u32 sendStepIdx = 0; sendStepIdx < maxSendStep; sendStepIdx++) {
        u64 curDataRemainLen = remainSendLen - dataOffset;
        if (curDataRemainLen == 0) break;
        if (sendStepIdx == step) {
            u64 sendLen = std::min(sdmaDataBlockSize_, curDataRemainLen);
            u64 userInOffset = dataOffset; // 打包缓冲区内偏移
            HCCL_DEBUG("[UpdateCurrRankSendInfo] usrRank[%u] send to destRank[%u] sendStepIdx[%u] "
                "sendLen[%lu] userInOffset[%llu] scratchOffset[%llu]",
                topoAttr_.userRank, destRank, sendStepIdx, sendLen, userInOffset, scratchOffset);
            sendInfo.push_back({sendLen, userInOffset, scratchOffset});
        }
        dataOffset += std::min(sdmaDataBlockSize_, curDataRemainLen);
    }

    return HCCL_SUCCESS;
}

/* ==================================================================
 * UpdateCurrRankRecvInfo — 对齐AlltoAllVDirectFullMesh::UpdateCurrRankRecvInfo
 * 注意: recvOffset在这里指向cclOutputMem中的偏移, 用UnpackRecvDataForRank解包
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::UpdateCurrRankRecvInfo(u32 step, u32 roundIdx,
    u32 side, u32 destRank, std::vector<ReadDataBlock>& readInfo, u32 maxRecvStep)
{
    u64 remainRecvLen = recvLengthByRank_[destRank];
    if (remainRecvLen == 0) return HCCL_SUCCESS;

    u64 scratchOffset = 0;
    u32 bufferIdx = 0;
    u32 podSize = devNumInlocalPod_;
    u32 pairNum = sdmaConcurrentNum_ / RANK_SET_COMPUTE_CONST;

    if (sdmaConcurrentNum_ == 1) {
        bufferIdx = 0;
    } else if (side == 0) {
        u32 gap = (topoAttr_.userRank - destRank + podSize) % podSize;
        bufferIdx = pairNum - (gap - roundIdx * pairNum);
    } else if (side == 1) {
        u32 gap = (destRank - topoAttr_.userRank + podSize) % podSize;
        bufferIdx = pairNum - 1 + (gap - roundIdx * pairNum);
    } else {
        bufferIdx = 0;
    }

    if (isBigCount_ && (roundIdx % RANK_SET_COMPUTE_CONST != 0)) {
        bufferIdx += sdmaConcurrentNum_;
    }

    scratchOffset = bufferIdx * sdmaDataBlockSize_;

    u64 dataOffset = 0;
    for (u32 recvStepIdx = 0; recvStepIdx < maxRecvStep; recvStepIdx++) {
        u64 curDataRemainLen = remainRecvLen - dataOffset;
        if (curDataRemainLen == 0) break;
        if (recvStepIdx == step) {
            u64 recvLen = std::min(sdmaDataBlockSize_, curDataRemainLen);
            // recvOffset = cclOutMem中的偏移, 使用与发送侧相同的bufferIdx方案
            u64 recvScratchOffset = scratchOffset;
            HCCL_DEBUG("[UpdateCurrRankRecvInfo] usrRank[%u] recv from destRank[%u] recvStepIdx[%u] "
                "recvLen[%lu] remoteOffset[%llu] recvOffset[%llu]",
                topoAttr_.userRank, destRank, recvStepIdx, recvLen, scratchOffset, recvScratchOffset);
            readInfo.push_back({recvLen, scratchOffset, recvScratchOffset});
        }
        dataOffset += std::min(sdmaDataBlockSize_, curDataRemainLen);
    }

    return HCCL_SUCCESS;
}

/* ==================================================================
 * UpdateSendRecvInfo / UpdateOpBaseSubStreamInfo — 对齐AlltoAllVDirectFullMesh
 * ================================================================== */
void CollBatchSendRecvGroupExecutor::UpdateSendRecvInfo(u32 step, u32 roundIdx,
    std::unordered_map<u32, std::vector<ReadDataBlock>> &subStreamReadInfo,
    std::unordered_map<u32, std::vector<SendDataBlock>> &subStreamSendInfo,
    const std::vector<std::vector<std::pair<u32,u32>>> &partialCommRankSet)
{
    for (u32 side = 0; side < partialCommRankSet.size(); side++) {
        for (u32 j = 0; j < partialCommRankSet[side].size(); j++) {
            u32 readRemoteRank = partialCommRankSet[side][j].first;
            if (readRemoteRank == topoAttr_.userRank) continue;

            u32 currDestRecvStep = recvNumSubStep_[readRemoteRank];
            std::vector<ReadDataBlock> readInfo;
            UpdateCurrRankRecvInfo(step, roundIdx, side, readRemoteRank, readInfo, currDestRecvStep);
            subStreamReadInfo[readRemoteRank] = readInfo;
        }
    }

    for (u32 side = 0; side < partialCommRankSet.size(); side++) {
        for (u32 j = 0; j < partialCommRankSet[side].size(); j++) {
            u32 sendRemoteRank = partialCommRankSet[side][j].second;
            if (sendRemoteRank == topoAttr_.userRank) continue;

            u32 currDestSendStep = sendNumSubStep_[sendRemoteRank];
            std::vector<SendDataBlock> sendInfo;
            UpdateCurrRankSendInfo(step, roundIdx, side, sendRemoteRank, sendInfo, currDestSendStep);
            subStreamSendInfo[sendRemoteRank] = sendInfo;
        }
    }
}

void CollBatchSendRecvGroupExecutor::UpdateOpBaseSubStreamInfo(u32 step, u32 roundIdx)
{
    if (roundIdx == 0 || !isBigCount_) {
        subStreamReadInfo_.clear();
        subStreamSendInfo_.clear();
        UpdateSendRecvInfo(step, roundIdx, subStreamReadInfo_, subStreamSendInfo_, partialCommRankSet_);
    }
    if (isBigCount_ && (roundIdx < commRounds_ - 1)) {
        nextSubStreamReadInfo_.clear();
        nextSubStreamSendInfo_.clear();
        UpdateSendRecvInfo(step, roundIdx + 1, nextSubStreamReadInfo_, nextSubStreamSendInfo_, nextPartialCommRankSet_);
    }
}

/* ==================================================================
 * PackSendSliceForRank — 将某个rank的多个send item中指定范围的字节拷贝到cclInMem
 * srcDataOffset: 该rank所有items组成的逻辑连续缓冲区内偏移(字节)
 * dstScratchOffset: cclInMem中的目标偏移
 * len: 本次拷贝长度
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::PackSendSliceForRank(u32 rank, u64 dstScratchOffset,
    u64 srcDataOffset, u64 len, Stream& stream)
{
    if (len == 0) return HCCL_SUCCESS;
    u64 itemStart = 0; // 当前item在逻辑缓冲区中的起始偏移
    for (auto* item : sendItemsByRank_[rank]) {
        u64 byteSize = item->count * SIZE_TABLE[item->dataType];
        u64 itemEnd = itemStart + byteSize;
        // 检查此item的字节范围是否与 [srcDataOffset, srcDataOffset+len) 有交集
        if (itemEnd > srcDataOffset && itemStart < srcDataOffset + len) {
            u64 copyStart = std::max(itemStart, srcDataOffset);
            u64 copyEnd = std::min(itemEnd, srcDataOffset + len);
            u64 copyLen = copyEnd - copyStart;
            u64 itemOffset = copyStart - itemStart;           // item内部偏移
            u64 dstOffset = dstScratchOffset + (copyStart - srcDataOffset); // cclInMem偏移
            DeviceMem src(static_cast<u8*>(item->buf) + itemOffset, copyLen);
            DeviceMem dst = algResResp_->cclInputMem.range(dstOffset, copyLen);
            HCCL_DEBUG("[PackSendSliceForRank] rank[%u] src[%p]+%llu dst[%llu] len[%llu]",
                rank, item->buf, itemOffset, dstOffset, copyLen);
            CHK_RET(HcclD2DMemcpyAsync(dispatcher_, dst, src, stream));
        }
        itemStart = itemEnd;
        if (itemStart >= srcDataOffset + len) break;
    }
    return HCCL_SUCCESS;
}

/* ==================================================================
 * UnpackRecvSliceForRank — 将cclOutputMem中的连续区域散布到某个rank的多个recv item
 * srcScratchOffset: cclOutputMem中的源偏移
 * dstDataOffset: 该rank所有items组成的逻辑连续缓冲区内偏移(字节)
 * len: 本次拷贝长度
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::UnpackRecvSliceForRank(u32 rank, u64 srcScratchOffset,
    u64 dstDataOffset, u64 len, Stream& stream)
{
    if (len == 0) return HCCL_SUCCESS;
    u64 itemStart = 0;
    for (auto* item : recvItemsByRank_[rank]) {
        u64 byteSize = item->count * SIZE_TABLE[item->dataType];
        u64 itemEnd = itemStart + byteSize;
        if (itemEnd > dstDataOffset && itemStart < dstDataOffset + len) {
            u64 copyStart = std::max(itemStart, dstDataOffset);
            u64 copyEnd = std::min(itemEnd, dstDataOffset + len);
            u64 copyLen = copyEnd - copyStart;
            u64 itemOffset = copyStart - itemStart;
            u64 srcOffset = srcScratchOffset + (copyStart - dstDataOffset);
            DeviceMem src = algResResp_->cclOutputMem.range(srcOffset, copyLen);
            DeviceMem dst(static_cast<u8*>(item->buf) + itemOffset, copyLen);
            HCCL_DEBUG("[UnpackRecvSliceForRank] rank[%u] src[%llu] dst[%p]+%llu len[%llu]",
                rank, srcOffset, item->buf, itemOffset, copyLen);
            CHK_RET(HcclD2DMemcpyAsync(dispatcher_, dst, src, stream));
        }
        itemStart = itemEnd;
        if (itemStart >= dstDataOffset + len) break;
    }
    return HCCL_SUCCESS;
}

/* ==================================================================
 * PrepareIntraData — 将当前step的send数据切片从user items拷贝到cclInMem
 * SendDataBlock.scratchOffset: cclInMem中目标偏移
 * SendDataBlock.userInOffset: 该rank所有items逻辑缓冲区内的偏移(即 dataOffset = step * sdmaDataBlockSize_)
 * SendDataBlock.sendLen: 本次拷贝长度
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::PrepareIntraData(u32 step)
{
    u32 sendDataIndex = 0;
    for (auto& sdmaInfo : subStreamSendInfo_) {
        u32 sendRank = sdmaInfo.first;
        const std::vector<SendDataBlock>& sendInfo = sdmaInfo.second;

        if (step < sendInfo.size()) {
            u64 dstScratchOffset = sendInfo[step].scratchOffset;
            u64 srcDataOffset = sendInfo[step].userInOffset;
            u64 sendLen = sendInfo[step].sendLen;
            Stream& stream = isBigCount_ ? localSubStreams_[sendDataIndex] : mainStream_;
            CHK_RET(PackSendSliceForRank(sendRank, dstScratchOffset, srcDataOffset, sendLen, stream));
        }
        sendDataIndex++;
    }
    return HCCL_SUCCESS;
}

/* ==================================================================
 * 流同步 — 对齐AlltoAllVDirectFullMesh的Notify/Wait
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::NotifySubStreamStart()
{
    // 计算当前轮次实际活跃的stream数量 (=partialCommRankSet中非self的pair总数)
    u32 activeStreamCount = 0;
    for (auto& sendRecvSide : partialCommRankSet_) {
        for (auto& sendRecvPair : sendRecvSide) {
            if (sendRecvPair.second != topoAttr_.userRank) activeStreamCount++;
        }
    }

    for (u32 streamIndex = 0; streamIndex < activeStreamCount; streamIndex++) {
        CHK_RET(LocalNotify::Post(mainStream_, dispatcher_,
            sdmaSignalSubToMain_[streamIndex], INVALID_VALUE_STAGE));
        CHK_RET(LocalNotify::Wait(sdmaSubStreams_[streamIndex], dispatcher_,
            sdmaSignalSubToMain_[streamIndex], INVALID_VALUE_STAGE));
    }
    for (u32 streamIndex = 0; streamIndex < activeStreamCount; streamIndex++) {
        CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem,
            sdmaSubStreams_[streamIndex], dispatcher_));
    }
    HCCL_DEBUG("[NotifySubStreamStart] userRank[%u] activeStreamCount[%u]",
        topoAttr_.userRank, activeStreamCount);
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::WaitSubStreamFinish()
{
    u32 activeStreamCount = 0;
    for (auto& sendRecvSide : partialCommRankSet_) {
        for (auto& sendRecvPair : sendRecvSide) {
            if (sendRecvPair.second != topoAttr_.userRank) activeStreamCount++;
        }
    }

    for (u32 streamIndex = 0; streamIndex < activeStreamCount; streamIndex++) {
        CHK_RET(LocalNotify::Post(sdmaSubStreams_[streamIndex], dispatcher_,
            sdmaSignalMainToSub_[streamIndex], INVALID_VALUE_STAGE));
        CHK_RET(LocalNotify::Wait(mainStream_, dispatcher_,
            sdmaSignalMainToSub_[streamIndex], INVALID_VALUE_STAGE));
    }
    HCCL_DEBUG("[WaitSubStreamFinish] userRank[%u] activeStreamCount[%u]",
        topoAttr_.userRank, activeStreamCount);
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::NotifyLocalSubStreamStart()
{
    u32 activeSendCount = 0;
    for (auto& sendRecvSide : partialCommRankSet_) {
        for (auto& sendRecvPair : sendRecvSide) {
            if (sendRecvPair.second != topoAttr_.userRank) activeSendCount++;
        }
    }

    for (u32 streamIndex = 0; streamIndex < activeSendCount; streamIndex++) {
        CHK_RET(LocalNotify::Post(mainStream_, dispatcher_,
            localSignalSubToMain_[streamIndex], INVALID_VALUE_STAGE));
        CHK_RET(LocalNotify::Wait(localSubStreams_[streamIndex], dispatcher_,
            localSignalSubToMain_[streamIndex], INVALID_VALUE_STAGE));
    }
    return HCCL_SUCCESS;
}

HcclResult CollBatchSendRecvGroupExecutor::WaitLocalSubStreamFinish()
{
    u32 activeSendCount = 0;
    for (auto& sendRecvSide : partialCommRankSet_) {
        for (auto& sendRecvPair : sendRecvSide) {
            if (sendRecvPair.second != topoAttr_.userRank) activeSendCount++;
        }
    }

    for (u32 streamIndex = 0; streamIndex < activeSendCount; streamIndex++) {
        CHK_RET(LocalNotify::Post(localSubStreams_[streamIndex], dispatcher_,
            localSignalMainToSub_[streamIndex], INVALID_VALUE_STAGE));
        CHK_RET(LocalNotify::Wait(mainStream_, dispatcher_,
            localSignalMainToSub_[streamIndex], INVALID_VALUE_STAGE));
    }
    return HCCL_SUCCESS;
}

/* ==================================================================
 * NotifyRemoteRankStart — 握手阶段: TxAck(通知远端已准备好) + RxAck(等待远端准备好)
 * 对齐AlltoAllVDirectFullMesh::NotifyRemoteRankStart
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::NotifyRemoteRankStart(u32 step)
{
    u32 streamIndex = 0;
    for (auto& sendRecvSide : partialCommRankSet_) {
        for (auto& sendRecvPair : sendRecvSide) {
            u32 recvRank = sendRecvPair.first;
            u32 sendRank = sendRecvPair.second;
            if (sendRank == topoAttr_.userRank) continue;

            const std::vector<ReadDataBlock>& readInfo = subStreamReadInfo_[recvRank];
            const std::vector<SendDataBlock>& sendInfo = subStreamSendInfo_[sendRank];
            Stream& currStream = sdmaSubStreams_[streamIndex];

            // 通知远端: 本端的send数据已在cclInMem中
            if (sendLinks_[sendRank] != nullptr && step < sendInfo.size()) {
                CHK_RET(sendLinks_[sendRank]->TxAck(currStream));
            }

            // 等待远端: 远端数据已准备好
            if (recvLinks_[recvRank] != nullptr && step < readInfo.size()) {
                CHK_RET(recvLinks_[recvRank]->RxAck(currStream));
            }
            streamIndex++;
        }
    }
    HCCL_INFO("[NotifyRemoteRankStart] done");
    return HCCL_SUCCESS;
}

/* ==================================================================
 * SDMAwithRemoteRankAndNotifyEnd — D2D Memcpy (PULL) + 数据完成信号 + recv解包
 * 对齐AlltoAllVDirectFullMesh::SDMAwithRemoteRankAndNotifyEnd
 * 新增: D2D memcpy后将cclOutputMem中的连续数据散布到各recv item缓冲区
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::SDMAwithRemoteRankAndNotifyEnd(u32 step, u32 roundIdx)
{
    (void) roundIdx;
    u32 streamIndex = 0;
    for (auto& sendRecvSide : partialCommRankSet_) {
        for (auto& sendRecvPair : sendRecvSide) {
            u32 recvRank = sendRecvPair.first;
            u32 sendRank = sendRecvPair.second;
            if (sendRank == topoAttr_.userRank) continue;

            const std::vector<ReadDataBlock>& readInfo = subStreamReadInfo_[recvRank];
            const std::vector<SendDataBlock>& sendInfo = subStreamSendInfo_[sendRank];
            Stream& currStream = sdmaSubStreams_[streamIndex];

            // PULL: 从远端cclInMem读取数据到本地cclOutputMem, 然后解包到各recv item
            if (recvLinks_[recvRank] != nullptr && step < readInfo.size()) {
                CHK_PTR_NULL(recvLinks_[recvRank]);
                void* remDMAMemPtr = nullptr;
                CHK_RET(recvLinks_[recvRank]->GetRemoteMem(UserMemType::INPUT_MEM, &remDMAMemPtr));
                DeviceMem remoteCCLInMem = DeviceMem::create(static_cast<u8*>(remDMAMemPtr),
                    algResResp_->cclInputMem.size());
                DeviceMem srcMem = remoteCCLInMem.range(readInfo[step].remoteOffset, readInfo[step].recvLen);
                DeviceMem dstMem = algResResp_->cclOutputMem.range(readInfo[step].recvOffset, readInfo[step].recvLen);
                HCCL_DEBUG("[SDMAwithRemoteRankAndNotifyEnd] userRank[%u] recvRank[%u] sendRank[%u] "
                    "sdma stream[%u] read from remote offset[%llu] len[%lu] to cclOutMem offset[%llu]",
                    topoAttr_.userRank, recvRank, sendRank, streamIndex,
                    readInfo[step].remoteOffset, readInfo[step].recvLen, readInfo[step].recvOffset);
                CHK_RET(HcclD2DMemcpyAsync(dispatcher_, dstMem, srcMem, currStream,
                    recvLinks_[recvRank]->GetRemoteRank(), recvLinks_[recvRank]->GetLinkType()));

                // 解包: 从cclOutputMem散布到各recv item的用户缓冲区
                // dstDataOffset = step * sdmaDataBlockSize_  (该rank recv逻辑缓冲区内的偏移)
                u64 dstDataOffset = step * sdmaDataBlockSize_;
                CHK_RET(UnpackRecvSliceForRank(recvRank, readInfo[step].recvOffset,
                    dstDataOffset, readInfo[step].recvLen, currStream));

                // 通知远端: 本端已读取完远端数据
                CHK_RET(recvLinks_[recvRank]->TxDataSignal(currStream));
            }

            // 等待远端确认: 远端已读取完本端数据
            if (sendLinks_[sendRank] != nullptr && step < sendInfo.size()) {
                CHK_RET(sendLinks_[sendRank]->RxDataSignal(currStream));
            }
            streamIndex++;
        }
    }
    HCCL_INFO("[SDMAwithRemoteRankAndNotifyEnd] done");
    return HCCL_SUCCESS;
}

/* ==================================================================
 * SendRecvData — 单步通信编排
 * 对齐AlltoAllVDirectFullMesh::SendRecvData
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::SendRecvData(u32 step, u32 roundIdx)
{
    HCCL_DEBUG("[SendRecvData] userRank[%u] step[%u] roundIdx[%u]",
        topoAttr_.userRank, step, roundIdx);
    CHK_RET(NotifyRemoteRankStart(step));
    CHK_RET(WaitSubStreamFinish());
    CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem,
        mainStream_, dispatcher_));
    CHK_RET(NotifySubStreamStart());

    if (isBigCount_ && (roundIdx < commRounds_ - 1)) {
        CHK_RET(NotifyLocalSubStreamStart());
        CHK_RET(PrepareIntraData(step));
    }

    CHK_RET(SDMAwithRemoteRankAndNotifyEnd(step, roundIdx));
    return HCCL_SUCCESS;
}

/* ==================================================================
 * LocalCopyBatchSendRecv — self-send/recv已在ProcessSelfSendRecvTasks中处理
 * 此处作为Alltoallv模式中的LocalCopy占位, 由一个标志位保护只执行一次
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::LocalCopyBatchSendRecv()
{
    if (islocalCpyDone_) return HCCL_SUCCESS;

    // self-send/recv items已在ProcessSelfSendRecvTasks中处理
    // 这里仅标记完成, 防止后续重复执行
    HCCL_INFO("[LocalCopyBatchSendRecv] self copy already done by ProcessSelfSendRecvTasks");
    islocalCpyDone_ = true;
    return HCCL_SUCCESS;
}

/* ==================================================================
 * RunGroupFullMesh — 单轮通信
 * 对齐AlltoAllVDirectFullMesh::RunGroupFullMeshAlltoall
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::RunGroupFullMesh(u32 roundIdx, u32 step)
{
    UpdateOpBaseSubStreamInfo(step, roundIdx);

    // 空任务—同步屏障
    CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem,
        mainStream_, dispatcher_));

    // 打包发送数据到cclInMem
    if (isBigCount_ && (roundIdx == 0)) {
        CHK_RET(NotifyLocalSubStreamStart());
        CHK_RET(PrepareIntraData(step));
        CHK_RET(WaitLocalSubStreamFinish());
        CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem,
            mainStream_, dispatcher_));
    } else if (!isBigCount_) {
        CHK_RET(PrepareIntraData(step));
    }

    // 启动SDMA子流
    CHK_RET(NotifySubStreamStart());
    CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem,
        mainStream_, dispatcher_));

    // 核心: 握手 + D2D Memcpy + 数据完成信号
    CHK_RET(SendRecvData(step, roundIdx));

    // 第0步执行self-send/recv (已在Orchestrate开头处理)
    if (step == 0 && !islocalCpyDone_) {
        CHK_RET(LocalCopyBatchSendRecv());
        islocalCpyDone_ = true;
    }

    CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem,
        mainStream_, dispatcher_));
    CHK_RET(WaitSubStreamFinish());

    if (isBigCount_ && (roundIdx < commRounds_ - 1)) {
        CHK_RET(WaitLocalSubStreamFinish());
    }

    CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem,
        mainStream_, dispatcher_));

    return HCCL_SUCCESS;
}

/* ==================================================================
 * RunFullMeshBatchSendRecv — 主通信循环
 * 对齐AlltoAllVDirectFullMesh::RunSDMA
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::RunFullMeshBatchSendRecv()
{
    u32 totalStep = CalcNumSubSteps();
    lastStep_ = totalStep - 1;
    u32 leftRankSize = devNumInlocalPod_ - 1;
    lastRoundIdx_ = std::min((leftRankSize + sdmaConcurrentNum_ - 1) / sdmaConcurrentNum_,
        static_cast<u32>(commRounds_)) - 1;

    HCCL_DEBUG("[RunFullMeshBatchSendRecv] userRank[%u] commRounds_[%llu] totalStep[%u] "
        "lastStep_[%u] lastRoundIdx_[%u] devNumInlocalPod_[%u] sdmaConcurrentNum_[%u]",
        topoAttr_.userRank, commRounds_, totalStep, lastStep_, lastRoundIdx_,
        devNumInlocalPod_, sdmaConcurrentNum_);

    if (totalStep == 0 && !islocalCpyDone_) {
        HCCL_INFO("[RunFullMeshBatchSendRecv] totalStep==0, only local copy needed");
        CHK_RET(LocalCopyBatchSendRecv());
        islocalCpyDone_ = true;
        return HCCL_SUCCESS;
    }

    for (u32 step = 0; step < totalStep; step++) {
        u32 currentLeftRankSize = devNumInlocalPod_ - 1;
        for (u32 roundIdx = 0; roundIdx < commRounds_ && currentLeftRankSize > 0; roundIdx++) {
            CHK_RET(InitTask(dispatcher_, mainStream_, false,
                HcclOpMetaInfo::GetOneForBatchSendRecv().GetCacheKey()));

            u32 groupRankSize = (currentLeftRankSize > sdmaConcurrentNum_) ?
                sdmaConcurrentNum_ : currentLeftRankSize;

            // 当前轮和下一轮的rank配对
            UpdatePartialCommunicationRankSet(roundIdx, groupRankSize, partialCommRankSet_);
            if (isBigCount_ && (roundIdx < commRounds_ - 1)) {
                UpdatePartialCommunicationRankSet(roundIdx + 1,
                    (currentLeftRankSize - groupRankSize > sdmaConcurrentNum_) ?
                        sdmaConcurrentNum_ : (currentLeftRankSize - groupRankSize),
                    nextPartialCommRankSet_);
            }

            CHK_RET(RunGroupFullMesh(roundIdx, step));
            currentLeftRankSize -= groupRankSize;
            CHK_RET(LaunchTaskExtend(dispatcher_, mainStream_, sdmaSubStreams_));
        }
    }

    HCCL_INFO("[RunFullMeshBatchSendRecv] finished.");
    return HCCL_SUCCESS;
}

/* ==================================================================
 * Orchestrate — 重写入口
 * ================================================================== */
HcclResult CollBatchSendRecvGroupExecutor::Orchestrate(OpParam& param, AlgResourceResponse& algResource)
{
    HcclUs startut = TIME_NOW();
    HCCL_CONFIG_INFO(HCCL_ALG, "[CollBatchSendRecvGroupExecutor] groupsendrecv fullmesh starts.");

    algResResp_ = &algResource;
    mainStream_ = param.stream;
    CHK_RET(CheckCommSize(COMM_COMBINE_ORDER, COMM_SIZE_TWO));

    // Step 1: 从param.BatchSendRecvDataDes.sendRecvItemsPtr解析, 排序, 提取self-send/recv
    CHK_RET(GetPairWiseList(param.BatchSendRecvDataDes.sendRecvItemsPtr,
        param.BatchSendRecvDataDes.itemNum));

    // Step 2: 处理self-send/recv (本卡内的D2D拷贝)
    CHK_RET(ProcessSelfSendRecvTasks(param.stream));

    // Step 3: 单rank场景直接返回
    if (topoAttr_.userRankSize == 1) {
        HCCL_INFO("tag[%s] BatchSendRecvGroup Excutor orchestrate success, take time [%lld]us.",
            param.tag.c_str(), DURATION_US(TIME_NOW() - startut));
        return HCCL_SUCCESS;
    }

    // Step 4: 获取pod拓扑信息
    CHK_RET(GetLocalSDMAGroupInfo(topoAttr_.userRank, devNumInlocalPod_, rankIdxInPod_));

    // Step 5: 按rank组织send/recv items -> vector<deque<HcclSendRecvItem*>>
    CHK_RET(OrganizeItemsByRank());

    // Step 6: 计算fullmesh通信参数 (sdmaDataBlockSize_, isBigCount_, commRounds_等)
    CHK_RET(PrepareFullMeshBuffers());

    // Step 7: 构建transport链路表
    CHK_RET(BuildLinkTable());

    // Step 8: 分配SDMA子流和本地拷贝子流
    CHK_RET(AllocateSubStreams());

    // Step 9: FFTS使能时插入空任务
    if (static_cast<bool>(topoMatcher_->GetExternalInputHcclEnableFfts())) {
        auto meta = HcclOpMetaInfo::GetOneForBatchSendRecv();
        CHK_RET(InitTask(dispatcher_, param.stream, meta.isEnableCache, meta.GetCacheKey()));
        CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem,
            param.stream, dispatcher_));
    }

    // Step 10: 检查DEVICE_DIRECT transport, 设置NormalMode
    bool isSetNormalMode = false;
    for (u32 rank : commRankSet_) {
        if (rank == topoAttr_.userRank) continue;
        if (sendLinks_[rank] && sendLinks_[rank]->GetTransportType() == TransportType::TRANS_TYPE_DEVICE_DIRECT) {
            CHK_RET(SetNormalMode(dispatcher_));
            isSetNormalMode = true;
            HCCL_INFO("[Orchestrate] Set NormalMode dispatcher via sendLink to rank[%u]", rank);
            break;
        }
        if (!isSetNormalMode && recvLinks_[rank] &&
            recvLinks_[rank]->GetTransportType() == TransportType::TRANS_TYPE_DEVICE_DIRECT) {
            CHK_RET(SetNormalMode(dispatcher_));
            HCCL_INFO("[Orchestrate] Set NormalMode dispatcher via recvLink to rank[%u]", rank);
            break;
        }
    }

    // Step 11: 执行fullmesh通信
    CHK_RET(RunFullMeshBatchSendRecv());

    // Step 12: FFTS使能时插入空任务
    if (static_cast<bool>(topoMatcher_->GetExternalInputHcclEnableFfts())) {
        CHK_RET(AlgTemplateBase::ExecEmptyTask(algResResp_->cclInputMem, algResResp_->cclOutputMem,
            param.stream, dispatcher_));
        CHK_RET(LaunchTaskExtend(dispatcher_, param.stream, algResResp_->slaveStreams));
        HCCL_INFO("LaunchTaskExtend!");
    }

    HCCL_INFO("tag[%s] BatchSendRecvGroup Excutor orchestrate success, take time [%lld]us.",
        param.tag.c_str(), DURATION_US(TIME_NOW() - startut));
    return HCCL_SUCCESS;
}

REGISTER_EXEC("BatchSendRecvGroup", BatchSendRecvGroupExecutor, CollBatchSendRecvGroupExecutor);
} // namespace hccl
