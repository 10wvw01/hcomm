/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "aicpu_async_unfolder.h"

#include "aicpu_operator_pub.h"
#include "dispatcher_aicpu_pub.h"

namespace hccl {

    void MainSlaveStreamInfo::Clear() {
        isBackup = false;
        opBaseOpIdx = 0;
        mainTailSqeTaskId = 0;
        mainFlipNum = 0;
        slaveTailSqeTaskIds.clear();
        slaveFlipNums.clear();
        return;
    }

    HcclResult AicpuAsyncUnfolder::GetAsyncUnfoldKey(const OpParam &param, AsyncUnfoldKey& asyncUnfoldKey)
    {
        // TODOSSY: 性能打点
        // FUNCTION_TRACE;
        
        const HcclCMDType opType = param.opType;
        HcclDataType dataType = HcclDataType::HCCL_DATA_TYPE_RESERVED;
        if (opType == HcclCMDType::HCCL_CMD_ALLTOALL || opType == HcclCMDType::HCCL_CMD_ALLTOALLV ||
            opType == HcclCMDType::HCCL_CMD_ALLTOALLVC) { // alltoall类算子
            dataType = param.All2AllDataDes.sendType;
        } else { // 普通算子
            dataType = param.DataDes.dataType;
        }
        CHK_RET(asyncUnfoldKey.Init(param.opBaseOpIdx, opType, dataType));
        return HCCL_SUCCESS;
    }

    HcclResult AicpuAsyncUnfolder::ParseInputSize(const OpParam &param, const HcclTopoInfo& topoinfo, uint64_t& inputSize)
    {
        const HcclCMDType opType = param.opType;
        const uint32_t rankSize = topoinfo.userRankSize;

        // 解析inputSize
        // NOTE: 非V类算子 (DataRes), V类算子 (VDataDes), All2All类算子 (All2AllDataDes), batch类算子 (BatchSendRecvDataDes/BatchWriteDataDes)
        if (opType == HcclCMDType::HCCL_CMD_ALLTOALL) { // alltoall算子
            // 注意: 对于alltoall算子, 不能直接使用param.inputSize, alltoall算子不会设置该字段
            inputSize = param.All2AllDataDes.sendCount * rankSize * SIZE_TABLE[param.All2AllDataDes.sendType];
        } else if (opType == HcclCMDType::HCCL_CMD_ALLTOALLV || opType == HcclCMDType::HCCL_CMD_ALLTOALLVC) { // alltoallv类算子
            // 注意: 对于alltoallv算子, 不能直接使用param.inputSize, alltoallv算子不会设置该字段
            // 参考coll_all_to_all_v_direct_fullmesh_executor.cc下的CollRunAlltoAllDirectFullmesh::GetLocalSendRecvInfoforAlltoallV
            inputSize = 0;
            if (opType == HcclCMDType::HCCL_CMD_ALLTOALLV) { // alltoallv算子
                HCCL_INFO("[AicpuAsyncUnfolder][ParseInputSize] sum %u send counts for input size", rankSize);
                for (uint32_t tmpRank = 0; tmpRank < rankSize; ++tmpRank) {
                    // curRank发送到tmpRank的数据量
                    const uint64_t curSendCounts = *(static_cast<const u64 *>(param.All2AllDataDes.sendCounts) + tmpRank);
                    const uint64_t curSendLength = curSendCounts * SIZE_TABLE[param.All2AllDataDes.sendType];
                    inputSize += curSendLength;
                }
            } else if (opType == HcclCMDType::HCCL_CMD_ALLTOALLVC) { // alltoallvc算子
                const uint32_t curRank = topoinfo.userRank;
                HCCL_INFO("[AicpuAsyncUnfolder][ParseInputSize] sum %u-size sendCountMatrix for input size", rankSize);
                for (uint32_t tmpRank = 0; tmpRank < rankSize; ++tmpRank) {
                    // curRank发送到tmpRank的数据量
                    const uint64_t curSendCounts = *(static_cast<const u64 *>(param.All2AllDataDes.sendCountMatrix)
                        + curRank * rankSize + tmpRank); // sendCountMatrix[curRank][tmpRank]
                    const uint64_t curSendLength = curSendCounts * SIZE_TABLE[param.All2AllDataDes.sendType];
                    inputSize += curSendLength;
                }
            } else {
                HCCL_ERROR("[AicpuAsyncUnfolder][ParseInputSize] invalid opType[%u] for alltoallv", opType);
                return HCCL_E_INTERNAL;
            }
        } else { // 非V类算子
            inputSize = param.inputSize;
        }

        HCCL_INFO("[AicpuAsyncUnfolder][ParseInputSize] opType[%u] rankSize[%u] inputSize[%u]",
            opType, rankSize, inputSize);

        return HCCL_SUCCESS;
    }

    AicpuAsyncUnfolder::AicpuAsyncUnfolder() {}

    AicpuAsyncUnfolder::~AicpuAsyncUnfolder()
    {
        // TODOSSY: 性能打点
        HCCL_ERROR("[AicpuAsyncUnfolder::~AicpuAsyncUnfolder]");
        #ifdef ENABLE_ASYNC_UNFOLD_BREAKDOWN
        HCCL_ERROR("[AicpuAsyncUnfolder::~AicpuAsyncUnfolder] dump timer logs");
        HcclTimer::DumpTimerLogs();
        #endif
    }

    HcclResult AicpuAsyncUnfolder::Init(const hccl::HDCommunicateParams& tailH2DParams,
        const hccl::HDCommunicateParams& headD2HParams, const hccl::HDCommunicateParams* opH2DRingBufferParams,
        const size_t opH2DRingBufferSize) {
        // 注意: HDCommunicate中的head/tailCnt是用于保证读写一致性, 而AicpuAsyncUnfolder中的head/tail是为了维护ring buffer

        // 反序列化tailH2D
        bool initTailH2D = false;
        if (tailH2DParams.buffLen == 0) {
            asyncUnfoldEnable_ = false;
            HCCL_RUN_INFO("[AicpuAsyncUnfolder][Init] tailH2DParams.buffLen == 0 -> disable async unfold");
            return HCCL_SUCCESS;
        } else if (tailH2D_ == nullptr) {
            EXCEPTION_CATCH((tailH2D_ = std::make_shared<hccl::HDCommunicate>()), return HCCL_E_PTR);
            CHK_SMART_PTR_NULL(tailH2D_);
            CHK_RET(tailH2D_->InitDevice(tailH2DParams));
            initTailH2D = true;
        }
        
        // 反序列化headD2H
        bool initHeadD2H = false;
        if (headD2HParams.buffLen == 0) {
            asyncUnfoldEnable_ = false;
            HCCL_RUN_INFO("[AicpuAsyncUnfolder][Init] headD2HParams.buffLen == 0 -> disable async unfold");
            return HCCL_SUCCESS;
        } else if (headD2H_ == nullptr) {
            EXCEPTION_CATCH((headD2H_ = std::make_shared<hccl::HDCommunicate>()), return HCCL_E_PTR);
            CHK_SMART_PTR_NULL(headD2H_);
            CHK_RET(headD2H_->InitDevice(headD2HParams));
            initHeadD2H = true;
        }

        // 逐一反序列化opH2D
        CHK_PRT_RET(opH2DRingBufferSize == 0,
            HCCL_ERROR("[AicpuAsyncUnfolder][Init] ringBufferSize[%u] should be larger than zero", opH2DRingBufferSize),
            HCCL_E_INTERNAL);
        CHK_PTR_NULL(opH2DRingBufferParams);
        uint32_t initOpH2DCnt = 0;
        opH2DRingBuffer_.resize(opH2DRingBufferSize, nullptr);
        for (size_t i = 0; i < opH2DRingBufferSize; ++i) {
            const hccl::HDCommunicateParams& opH2DParams = opH2DRingBufferParams[i];

            if (opH2DParams.buffLen == 0) {
                asyncUnfoldEnable_ = false;
                HCCL_RUN_INFO("[AicpuAsyncUnfolder][Init] opH2DRingBufferParams[%u].buffLen == 0 -> disable async unfold", i);
                return HCCL_SUCCESS;
            } else if (opH2DRingBuffer_[i] == nullptr) {
                EXCEPTION_CATCH((opH2DRingBuffer_[i] = std::make_shared<hccl::HDCommunicate>()), return HCCL_E_PTR);
                CHK_SMART_PTR_NULL(opH2DRingBuffer_[i]);
                CHK_RET(opH2DRingBuffer_[i]->InitDevice(opH2DParams));
                ++initOpH2DCnt;
            }
        }

        HCCL_RUN_INFO("[AicpuAsyncUnfolder][Init] initTailH2D[%u] initHeadD2H[%u] initOpH2DCnt[%u] "
                "opH2DRingBufferSize[%u] asyncUnfoldEnable_[%d]",
            initTailH2D, initHeadD2H, initOpH2DCnt, opH2DRingBufferSize, asyncUnfoldEnable_);
        
        return HCCL_SUCCESS;
    }

    HcclResult AicpuAsyncUnfolder::UpdateAsyncUnfoldFlag(const HcclWorkflowMode workflowMode, const OpParam &param,
        const bool isUseRdma, const bool isDeviceMode, const bool isZeroCopy, const bool isSymmetricMemory)
    {
        // TODOSSY: 性能打点
        // FUNCTION_TRACE;

        // 注意: 需要与hccl_communicator_host.cc::UpdateAsyncUnfoldFlag保持一致

        // 检查约束条件, 确认是否需要关闭局部重执行
        // 注意: 如果已经关闭局部重执行, 则无需检查约束
        if (!asyncUnfoldEnable_) {
            HCCL_RUN_INFO("[AicpuAsyncUnfolder][UpdateAsyncUnfoldFlag] asyncUnfoldEnable_[%d]: disable async unfold",
                asyncUnfoldEnable_);
            return HCCL_SUCCESS;
        }

        // 检查MC2
        if (isDeviceMode) {
            asyncUnfoldEnable_ = false;
            HCCL_RUN_INFO("[AicpuAsyncUnfolder][UpdateAsyncUnfoldFlag] isDeviceMode[%d]: disable async unfold",
                isDeviceMode);
            return HCCL_SUCCESS;
        }

        // 检查零拷贝
        if (isZeroCopy) {
            asyncUnfoldEnable_ = false;
            HCCL_RUN_INFO("[AicpuAsyncUnfolder][UpdateAsyncUnfoldFlag] isZeroCopy[%d]: disable async unfold",
                isZeroCopy);
            return HCCL_SUCCESS;
        }

        // 检查对称内存
        if (isSymmetricMemory) {
            asyncUnfoldEnable_ = false;
            HCCL_RUN_INFO("[AicpuAsyncUnfolder][UpdateAsyncUnfoldFlag] isSymmetricMemory[%d]: disable async unfold",
                isSymmetricMemory);
            return HCCL_SUCCESS;
        }

        // 检查图模式 (GE静态图)
        if (workflowMode == HcclWorkflowMode::HCCL_WORKFLOW_MODE_OPS_KERNEL_INFO_LIB) {
            asyncUnfoldEnable_ = false;
            HCCL_RUN_INFO("[AicpuAsyncUnfolder][UpdateAsyncUnfoldFlag] workflowMode[%d]: disable async unfold",
                workflowMode);
            return HCCL_SUCCESS;
        }

        // 检查图下沉 (aclgraph)
        if (param.isCapture) {
            asyncUnfoldEnable_ = false;
            HCCL_RUN_INFO("[AicpuAsyncUnfolder][UpdateAsyncUnfoldFlag] isCapture[%d]: disable async unfold",
                param.isCapture);
            return HCCL_SUCCESS;
        }

        // 检查RDMA
        if (isUseRdma) {
            asyncUnfoldEnable_ = false;
            HCCL_RUN_INFO("[AicpuAsyncUnfolder][UpdateAsyncUnfoldFlag] isUseRdma[%d]: disable async unfold", isUseRdma);
            return HCCL_SUCCESS;
        }

        CHK_PRT_RET(!asyncUnfoldEnable_,
            HCCL_ERROR("[AicpuAsyncUnfolder][UpdateAsyncUnfoldFlag] asyncUnfoldEnable_ is false."),
            HCCL_E_INTERNAL);
        return HCCL_SUCCESS;
    }

    HcclResult AicpuAsyncUnfolder::GetOpAsyncUnfoldInfo(bool& isValid, OpAsyncUnfoldInfo& opAsyncUnfoldInfo)
    {
        // TODOSSY: 性能打点
        // FUNCTION_TRACE;

        // 读取tail
        CHK_SMART_PTR_NULL(tailH2D_);
        uint64_t tail;
        CHK_RET(tailH2D_->Get(0, sizeof(uint64_t), reinterpret_cast<uint8_t *>(&tail)));

        // 校验tail
        const size_t opH2DRingBufferSize = opH2DRingBuffer_.size();
        CHK_PRT_RET(tail >= opH2DRingBufferSize,
            HCCL_ERROR("[AicpuAsyncUnfolder][GetOpAsyncUnfoldInfo] tail[%llu] should < opH2DRingBufferSize[%u]",
                tail, opH2DRingBufferSize),
            HCCL_E_INTERNAL);
        
        // 校验head
        CHK_PRT_RET(head_ >= opH2DRingBufferSize,
            HCCL_ERROR("[AicpuAsyncUnfolder][GetOpAsyncUnfoldInfo] head_[%llu] should < opH2DRingBufferSize[%u]",
                head_, opH2DRingBufferSize),
            HCCL_E_INTERNAL);
        
        HCCL_INFO("[AicpuAsyncUnfolder][GetOpAsyncUnfoldInfo] tail[%llu] head[%llu] opH2DRingBufferSize[%u]",
            tail, head_, opH2DRingBufferSize);
        
        // 判断是否存在尚未异步展开的OpAsyncUnfoldInfo
        if (head_ == tail) { // OpRingBuffer为空
            // 注意: isValid设置为false后, HcclCommAicpu不会再使用opAsyncUnfoldInfo, 因此无需memset
            isValid = false;
            return HCCL_SUCCESS;
        } else { // 至少存在一个OpAsyncUnfoldInfo
            isValid = true;
            CHK_SAFETY_FUNC_RET(memset_s(&opAsyncUnfoldInfo, sizeof(OpAsyncUnfoldInfo), 0, sizeof(OpAsyncUnfoldInfo)));
        }

        // 获取head位置的OpAsyncUnfoldInfo
        std::shared_ptr<hccl::HDCommunicate>& opH2D = opH2DRingBuffer_[head_];
        CHK_SMART_PTR_NULL(opH2D);
        CHK_RET(opH2D->Get(0, sizeof(OpAsyncUnfoldInfo), reinterpret_cast<uint8_t *>(&opAsyncUnfoldInfo)));

        // 校验获取的OpAsyncUnfoldInfo
        OpTilingData* tilingDataPtr = reinterpret_cast<OpTilingData*>(&opAsyncUnfoldInfo);
        CHK_PTR_NULL(tilingDataPtr);
        CHK_PRT_RET(static_cast<HcclWorkflowMode>(tilingDataPtr->workflowMode) != HcclWorkflowMode::HCCL_WORKFLOW_MODE_OP_BASE ||
            tilingDataPtr->isZeroCopy || tilingDataPtr->isSymmetricMemory || tilingDataPtr->isCapture,
            HCCL_ERROR("[AicpuAsyncUnfolder][GetOpAsyncUnfoldInfo] invalid tilingData for async unfold: "
                "workflowMode[%d] isZeroCopy[%d] isSymmetricMemory[%d] isCapture[%d]",
                tilingDataPtr->workflowMode, tilingDataPtr->isZeroCopy, tilingDataPtr->isSymmetricMemory,
                tilingDataPtr->isCapture),
            HCCL_E_INTERNAL);
        
        return HCCL_SUCCESS;
    }

    HcclResult AicpuAsyncUnfolder::ConsumeOpAsyncUnfoldInfo()
    {
        // TODOSSY: 性能打点
        // FUNCTION_TRACE;

        HCCL_INFO("[AicpuAsyncUnfolder][ConsumeOpAsyncUnfoldInfo] consume head[%llu]", head_);

        // 更新head
        // 注意: 先更新head_, 避免device重复消费OpAsyncUnfoldInfo
        head_ = (head_ + 1) % opH2DRingBuffer_.size();

        // 校验head
        CHK_PRT_RET(head_ >= opH2DRingBuffer_.size(),
            HCCL_ERROR("[AicpuAsyncUnfolder][ConsumeOpAsyncUnfoldInfo] head_[%llu] should < opH2DRingBuffer_.size[%u]",
                head_, opH2DRingBuffer_.size()),
            HCCL_E_INTERNAL);

        // 写入更新后的head
        // 注意: head_更新后, 确保device不会再消费原head位置的算子信息后, host再感知该消费并生产新的OpAsyncUnfoldInfo
        CHK_SMART_PTR_NULL(headD2H_);
        CHK_RET(headD2H_->Put(0, sizeof(uint64_t), reinterpret_cast<uint8_t *>(&head_)));

        return HCCL_SUCCESS;
    }

    HcclResult AicpuAsyncUnfolder::BackupStreamInfo(const uint64_t opBaseOpIdx,
        Stream &mainStream, std::vector<Stream> &slaveStreams)
    {
        // TODOSSY: 性能打点
        // FUNCTION_TRACE;

        // 异步展开op(n)之前, 备份op(n-1)的算子索引
        mainSlaveStreamInfo_.isBackup = true;
        mainSlaveStreamInfo_.opBaseOpIdx = opBaseOpIdx;

        // 备份main stream的tailSqeTaskId
        HcclSqeContext* mainSqeContextPtr = mainStream.GetSqeContextPtr();
        CHK_PTR_NULL(mainSqeContextPtr);
        mainSlaveStreamInfo_.mainTailSqeTaskId = mainSqeContextPtr->buffer.tailSqeTaskId;
        mainSlaveStreamInfo_.mainFlipNum = mainSqeContextPtr->buffer.filpNum;

        // 备份每个slave stream的tailSqeTaskId
        const size_t slaveStreamCnt = slaveStreams.size();
        mainSlaveStreamInfo_.slaveTailSqeTaskIds.resize(slaveStreamCnt, 0);
        mainSlaveStreamInfo_.slaveFlipNums.resize(slaveStreamCnt, 0);
        for (size_t i = 0; i < slaveStreamCnt; ++i) {
            Stream& curSlaveStream = slaveStreams[i];
            HcclSqeContext* slaveSqeContextPtr = curSlaveStream.GetSqeContextPtr();
            CHK_PTR_NULL(slaveSqeContextPtr);
            mainSlaveStreamInfo_.slaveTailSqeTaskIds[i] = slaveSqeContextPtr->buffer.tailSqeTaskId;
            mainSlaveStreamInfo_.slaveFlipNums[i] = slaveSqeContextPtr->buffer.filpNum;
        }

        HCCL_INFO("[AicpuAsyncUnfolder][BackupStreamInfo] isBackup[%d] opBaseOpIdx[%llu] mainTailSqeTaskId[%u] "
            "mainFlipNum[%u] slaveStreamCnt[%u]",
            mainSlaveStreamInfo_.isBackup, opBaseOpIdx, mainSlaveStreamInfo_.mainTailSqeTaskId,
            mainSlaveStreamInfo_.mainFlipNum, slaveStreamCnt);

        return HCCL_SUCCESS;
    }

    HcclResult AicpuAsyncUnfolder::ClearAsyncUnfoldInfo(const uint64_t opBaseOpIdx, Stream &mainStream,
        std::vector<Stream> &slaveStreams, void* dispatcherPtr)
    {
        HCCL_INFO("[AicpuAsyncUnfolder][ClearAsyncUnfoldInfo] opBaseOpIdx[%llu]", opBaseOpIdx);

        // (1) 恢复各stream异步展开备份的tailSqeTaskId和flipNum (if any)
        CHK_RET(RestoreStreamInfo_(opBaseOpIdx, mainStream, slaveStreams));

        // (2) 清理DispatcherAicpu异步展开的上下文
        CHK_PTR_NULL(dispatcherPtr);
        CHK_RET((reinterpret_cast<DispatcherAiCpu *>(dispatcherPtr))->ClearLaunchAsyncContext());

        // (3) 清空AsyncUnfoldCache
        CHK_RET(asyncUnfoldCache_.ClearAll());

        return HCCL_SUCCESS;
    }

    HcclResult AicpuAsyncUnfolder::RestoreStreamInfo_(const uint64_t opBaseOpIdx,
        Stream &mainStream, std::vector<Stream> &slaveStreams) {
        // 检查是否需要恢复备份信息
        if (!mainSlaveStreamInfo_.isBackup || mainSlaveStreamInfo_.opBaseOpIdx != opBaseOpIdx) {
            HCCL_INFO("[AicpuAsyncUnfolder][RestoreStreamInfo_] isBackup[%d] or "
                "mainSlaveStreamInfo_.opBaseOpIdx[%llu] != opBaseOpIdx[%llu] -> no need to restore stream info",
                mainSlaveStreamInfo_.isBackup, mainSlaveStreamInfo_.opBaseOpIdx, opBaseOpIdx);
            return HCCL_SUCCESS;
        }

        // 恢复主流信息
        HcclSqeContext* mainSqeContextPtr = mainStream.GetSqeContextPtr();
        CHK_PTR_NULL(mainSqeContextPtr);
        mainSqeContextPtr->buffer.tailSqeTaskId = mainSlaveStreamInfo_.mainTailSqeTaskId;
        mainSqeContextPtr->buffer.filpNum = mainSlaveStreamInfo_.mainFlipNum;

        // 恢复从流信息
        const size_t slaveStreamCnt = slaveStreams.size();
        CHK_PRT_RET(mainSlaveStreamInfo_.slaveTailSqeTaskIds.size() != slaveStreamCnt,
            HCCL_ERROR("[AicpuAsyncUnfolder][RestoreStreamInfo_] slaveTailSqeTaskIds.size[%u] != slaveStreamCnt[%u]",
                mainSlaveStreamInfo_.slaveTailSqeTaskIds.size(), slaveStreamCnt),
            HCCL_E_INTERNAL);
        CHK_PRT_RET(mainSlaveStreamInfo_.slaveFlipNums.size() != slaveStreamCnt,
            HCCL_ERROR("[AicpuAsyncUnfolder][RestoreStreamInfo_] slaveFlipNums.size[%u] != slaveStreamCnt[%u]",
                mainSlaveStreamInfo_.slaveFlipNums.size(), slaveStreamCnt),
            HCCL_E_INTERNAL);
        for (size_t i = 0; i < slaveStreamCnt; ++i) {
            Stream& curSlaveStream = slaveStreams[i];
            HcclSqeContext* slaveSqeContextPtr = curSlaveStream.GetSqeContextPtr();
            CHK_PTR_NULL(slaveSqeContextPtr);
            slaveSqeContextPtr->buffer.tailSqeTaskId = mainSlaveStreamInfo_.slaveTailSqeTaskIds[i];
            slaveSqeContextPtr->buffer.filpNum = mainSlaveStreamInfo_.slaveFlipNums[i];
        }

        HCCL_INFO("[AicpuAsyncUnfolder][RestoreStreamInfo_] isBackup[%d] opBaseOpIdx[%llu] mainTailSqeTaskId[%u] "
            "mainFlipNum[%u] slaveStreamCnt[%u]",
            mainSlaveStreamInfo_.isBackup, opBaseOpIdx, mainSlaveStreamInfo_.mainTailSqeTaskId,
            mainSlaveStreamInfo_.mainFlipNum, slaveStreamCnt);

        // 重置备份信息
        mainSlaveStreamInfo_.Clear();

        return HCCL_SUCCESS;
    }

} // namespace hccl