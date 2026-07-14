/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "roce_transport_lite_impl.h"
#include "binary_stream.h"
#include "log.h"
#include "profiling_handler_lite.h"
#include "sal.h"

namespace Hccl {

RoceTransportLiteImpl::RoceTransportLiteImpl(std::vector<char> &uniqueId)
{
    Init(uniqueId);
}

RoceTransportLiteImpl::~RoceTransportLiteImpl()
{
}

void RoceTransportLiteImpl::Init(std::vector<char> &uniqueId)
{
    BinaryStream binaryStream(uniqueId);
    u32 type;
    binaryStream >> type;
    binaryStream >> notifyNum_;
    binaryStream >> bufferNum_;
    binaryStream >> connNum_;

    std::vector<char> locNotifyUniqueIds;
    binaryStream >> locNotifyUniqueIds;
    ParseLocNotifyVec(locNotifyUniqueIds);

    std::vector<char> rmtNotifyUniqueIds;
    binaryStream >> rmtNotifyUniqueIds;
    ParseRmtNotifyVec(rmtNotifyUniqueIds);

    std::vector<char> notifyValueBufferUniqueIds;
    binaryStream >> notifyValueBufferUniqueIds;
    ParseNotifyValueBuffer(notifyValueBufferUniqueIds);

    std::vector<char> locBufferUniqueIds;
    binaryStream >> locBufferUniqueIds;
    ParseLocBufferVec(locBufferUniqueIds);

    std::vector<char> rmtBufferUniqueIds;
    binaryStream >> rmtBufferUniqueIds;
    ParseRmtBufferVec(rmtBufferUniqueIds);

    std::vector<char> connUniqueIds;
    binaryStream >> connUniqueIds;
    ParseConnVec(connUniqueIds);
}

void RoceTransportLiteImpl::ParseLocNotifyVec(std::vector<char> &data)
{
    if (notifyNum_ == 0) {
        HCCL_WARNING("[RoceTransportLiteImpl::%s] notifyNum is 0", __func__);
        return;
    }

    u32 notifySizePerDto = data.size() / notifyNum_;

    for (u32 idx = 0; idx < notifyNum_; idx++) {
        auto              start = data.begin() + idx * notifySizePerDto;
        auto              end   = start + notifySizePerDto;
        std::vector<char> dto(start, end);
        localNotifies_.push_back(std::make_unique<NotifyLite>(dto));
        HCCL_INFO("locNotify idx=%u, %s", idx, localNotifies_.back()->Describe().c_str());
    }
}

void RoceTransportLiteImpl::ParseRmtNotifyVec(std::vector<char> &data)
{
    if (notifyNum_ == 0) {
        HCCL_WARNING("[RoceTransportLiteImpl::%s] notifyNum is 0", __func__);
        return;
    }

    u32 rmtBufferSizePerDto = data.size() / notifyNum_;
    HCCL_INFO("[RoceTransportLiteImpl::%s] Parse remote notify num=%u, sizePerDto=%u",
        __func__, notifyNum_, rmtBufferSizePerDto);

    BinaryStream binaryStream(data);
    remoteNotifies_.clear();
    u64 addr;
    u64 size;
    u32 rkey;
    for (u32 idx = 0; idx < notifyNum_; idx++) {
        binaryStream >> addr;
        binaryStream >> size;
        binaryStream >> rkey;
        RmtRmaBufferLite rdmaBufLite(addr, size, rkey);
        HCCL_INFO("idx=%u, %s", idx, rdmaBufLite.Describe().c_str());
        remoteNotifies_.emplace_back(rdmaBufLite);
    }
}

void RoceTransportLiteImpl::ParseNotifyValueBuffer(std::vector<char> &data)
{
    HCCL_INFO("[RoceTransportLiteImpl::%s] Parse notify value buffer", __func__);

    BinaryStream binaryStream(data);
    u64 addr;
    u64 size;
    u32 lkey;
    binaryStream >> addr;
    binaryStream >> size;
    binaryStream >> lkey;
    notifyValueBuffer_ = std::make_unique<RmaBufferLite>(addr, size, lkey);
}

void RoceTransportLiteImpl::ParseLocBufferVec(std::vector<char> &data)
{
    if (bufferNum_ == 0) {
        HCCL_WARNING("[RoceTransportLiteImpl::%s] bufferNum is 0", __func__);
        return;
    }

    u32 locBufferSizePerDto = data.size() / bufferNum_;
    HCCL_INFO("[RoceTransportLiteImpl::%s] Parse local buffer num=%u, sizePerDto=%u",
        __func__, bufferNum_, locBufferSizePerDto);

    BinaryStream binaryStream(data);
    locBufferVec_.clear();
    u64 addr;
    u64 size;
    u32 lkey;
    for (u32 idx = 0; idx < bufferNum_; idx++) {
        binaryStream >> addr;
        binaryStream >> size;
        binaryStream >> lkey;
        RmaBufferLite rdmaBufLite(addr, size, lkey);
        HCCL_INFO("idx=%u, %s", idx, rdmaBufLite.Describe().c_str());
        locBufferVec_.emplace_back(rdmaBufLite);
    }
}

void RoceTransportLiteImpl::ParseRmtBufferVec(std::vector<char> &data)
{
    if (bufferNum_ == 0) {
        HCCL_WARNING("[RoceTransportLiteImpl::%s] bufferNum is 0", __func__);
        return;
    }

    u32 rmtBufferSizePerDto = data.size() / bufferNum_;
    HCCL_INFO("[RoceTransportLiteImpl::%s] Parse remote buffer num=%u, sizePerDto=%u",
        __func__, bufferNum_, rmtBufferSizePerDto);

    BinaryStream binaryStream(data);
    rmtBufferVec_.clear();
    u64 addr;
    u64 size;
    u32 rkey;
    for (u32 idx = 0; idx < bufferNum_; idx++) {
        binaryStream >> addr;
        binaryStream >> size;
        binaryStream >> rkey;
        RmtRmaBufferLite rdmaBufLite(addr, size, rkey);
        HCCL_INFO("idx=%u, %s", idx, rdmaBufLite.Describe().c_str());
        rmtBufferVec_.emplace_back(rdmaBufLite);
    }
}

void RoceTransportLiteImpl::ParseConnVec(std::vector<char> &data)
{
    if (connNum_ == 0) {
        HCCL_WARNING("[RoceTransportLiteImpl::%s] connNum is 0", __func__);
        return;
    }

    u32 connSizePerDto = data.size() / connNum_;
    HCCL_INFO("[RoceTransportLiteImpl::%s] Parse conn num=%u, sizePerDto=%u",
        __func__, connNum_, connSizePerDto);
    for (u32 idx = 0; idx < connNum_; idx++) {
        auto              start = data.begin() + idx * connSizePerDto;
        auto              end   = start + connSizePerDto;
        std::vector<char> connUniqueId(start, end);
        connUniqueIdVec_.emplace_back(connUniqueId);
        std::unique_ptr<RdmaConnLiteV2> connLite;
        connLite = std::make_unique<RdmaConnLiteV2>(connUniqueId);
        HCCL_INFO("[RoceTransportLiteImpl::%s] idx=%u, %s", __func__, idx, connLite->Describe().c_str());
        connVec_.emplace_back(std::move(connLite));
    }
}

RmaBufSliceLite RoceTransportLiteImpl::GetRmaBufSlicelite(const RmaBufferLite &lite) const
{
    return RmaBufSliceLite(lite.GetAddr(), lite.GetSize(), lite.GetLkey(), 0);
}

RmaBufSliceLite RoceTransportLiteImpl::GetNotifySlicelite(u32 index) const
{
    (void)index;
    return RmaBufSliceLite(
        notifyValueBuffer_->GetAddr(), 
        notifyValueBuffer_->GetSize(), 
        notifyValueBuffer_->GetLkey(), 0);
}

RmtRmaBufSliceLite RoceTransportLiteImpl::GetRmtRmaBufSliceLite(const Buffer &rmtBuf) const
{
    for (auto &it : rmtBufferVec_) {
        Buffer buf(it.GetAddr(), it.GetSize());
        if (buf.Contains(rmtBuf.GetAddr(), rmtBuf.GetSize())) {
            return RmtRmaBufSliceLite(rmtBuf.GetAddr(), rmtBuf.GetSize(), it.GetRkey(), 0, 0, UINT32_MAX);
        }
    }
    MACRO_THROW(InternalException, StringFormat("%s is not in current transport", rmtBuf.Describe().c_str()));
}

RmtRmaBufSliceLite RoceTransportLiteImpl::GetRmtNotifySliceLite(u32 index) const
{
    auto &lite = remoteNotifies_[index];
    return RmtRmaBufSliceLite(lite.GetAddr(), lite.GetSize(), lite.GetRkey(), 0, 0, UINT32_MAX);
}

std::string RoceTransportLiteImpl::Describe() const
{
    std::string desc = "RoceTransportLiteImpl[";

    u32 idx = 0;
    desc += "localNotifies=[";
    for (auto &it : localNotifies_) {
        desc += StringFormat("idx=%u, %s;", idx, it->Describe().c_str());
        idx++;
    }

    idx = 0;
    desc += "], remoteNotifies=[";
    for (auto &it : remoteNotifies_) {
        desc += StringFormat("idx=%u, %s;", idx, it.Describe().c_str());
        idx++;
    }

    idx = 0;
    desc += "], locBufferVec=[";
    for (auto &it : locBufferVec_) {
        desc += StringFormat("idx=%u, %s;", idx, it.Describe().c_str());
        idx++;
    }

    idx = 0;
    desc += "], rmtBufferVec=[";
    for (auto &it : rmtBufferVec_) {
        desc += StringFormat("idx=%u, %s;", idx, it.Describe().c_str());
        idx++;
    }

    idx = 0;
    desc += "], connVec=[";
    for (auto &it : connVec_) {
        desc += StringFormat("idx=%u, %s;", idx, it->Describe().c_str());
        idx++;
    }

    desc += "]]";
    return desc;
}

HcclResult RoceTransportLiteImpl::BuildLocRmaBufferLite(const uintptr_t addr, const size_t size, RmaBufferLite &rmaBufferLite)
{
    HCCL_INFO("[RoceTransportLiteImpl::%s] start to find addr[0x%llx], size[0x%llx] in locBufferVec, whose size is %zu. ",
        __func__, addr, size, locBufferVec_.size());
    
    if (locBufferVec_.empty()) {
        HCCL_ERROR("[RoceTransportLiteImpl::%s] locBufferVec is empty.", __func__);
        return HCCL_E_INTERNAL;
    }

    bool isAddrInRange = false;
    for (auto &it : locBufferVec_) {
        Buffer iterBuf(it.GetAddr(), it.GetSize());
        if (iterBuf.Contains(addr, size)) {
            rmaBufferLite = RmaBufferLite(addr, size, it.GetLkey());
            isAddrInRange = true;
            break;
        }
    }

    if (!isAddrInRange) {
        HCCL_WARNING("[RoceTransportLiteImpl::%s] addr[0x%llx], size[0x%llx] not in any range of locBufferVec. The token of the first locBuffer is used.",
            __func__, addr, size);
        rmaBufferLite = RmaBufferLite(addr, size, locBufferVec_[0].GetLkey());
        return HCCL_SUCCESS;
    }

    return HCCL_SUCCESS;
}

void RoceTransportLiteImpl::Read(const RmaBufferLite &loc, const Buffer &rmt, const StreamLite &stream)
{
    u64 dbAddr = 0;
    u64 dbValue = 0;
    // 获取Profiling任务ID
    auto taskId = stream.GetRtsq()->GetTaskId();

    // 获取本端和远端Buffer切片
    auto locRmaBufSliceLite = GetRmaBufSlicelite(loc);
    auto rmtRmaBufSliceLite = GetRmtRmaBufSliceLite(rmt);

    // Post Wqe && return dbValue
    connVec_[0]->Read(locRmaBufSliceLite, rmtRmaBufSliceLite, dbAddr, dbValue);

    // Ring Doorbell
    BuildRdmaDbSendTask(stream, dbAddr, dbValue);

    // 上报Profiling任务
    ProfilingProcess(
        reinterpret_cast<const void *>(locRmaBufSliceLite.GetAddr()),
        reinterpret_cast<const void *>(rmtRmaBufSliceLite.GetAddr()), locRmaBufSliceLite.GetSize(), stream,
        DmaOp::HCCL_DMA_READ, taskId);

    // Poll Cq
    std::vector<int32_t> errList = {};
    connVec_[0]->PollCq(1, 5, errList, dbAddr, dbValue);
}

void RoceTransportLiteImpl::Write(const RmaBufferLite &loc, const Buffer &rmt, const StreamLite &stream)
{
    u64 dbAddr = 0;
    u64 dbValue = 0;
    // 获取Profiling任务ID
    auto taskId = stream.GetRtsq()->GetTaskId();

    // 获取本端和远端Buffer切片
    auto locRmaBufSliceLite = GetRmaBufSlicelite(loc);
    auto rmtRmaBufSliceLite = GetRmtRmaBufSliceLite(rmt);

    // Post Wqe && return dbValue
    connVec_[0]->Write(locRmaBufSliceLite, rmtRmaBufSliceLite, dbAddr, dbValue);

    // Ring Doorbell
    BuildRdmaDbSendTask(stream, dbAddr, dbValue);

    // 上报Profiling任务
    ProfilingProcess(
        reinterpret_cast<const void *>(locRmaBufSliceLite.GetAddr()),
        reinterpret_cast<const void *>(rmtRmaBufSliceLite.GetAddr()), locRmaBufSliceLite.GetSize(), stream,
        DmaOp::HCCL_DMA_WRITE, taskId);

    // Poll Cq
    std::vector<int32_t> errList = {};
    connVec_[0]->PollCq(1, 5, errList, dbAddr, dbValue);
}

void RoceTransportLiteImpl::WriteReduce(const RmaBufferLite &loc, const Buffer &rmt, const ReduceIn &reduceIn,
                                        const StreamLite &stream)
{
    u64 dbAddr = 0;
    u64 dbValue = 0;
    auto taskId = stream.GetRtsq()->GetTaskId();

    auto locRmaBufSliceLite = GetRmaBufSlicelite(loc);
    auto rmtRmaBufSliceLite = GetRmtRmaBufSliceLite(rmt);

    // Post Wqe && return dbValue
    connVec_[0]->WriteReduce(
        locRmaBufSliceLite, rmtRmaBufSliceLite, reduceIn.dataType, reduceIn.reduceOp, dbAddr, dbValue);

    // Ring Doorbell
    BuildRdmaDbSendTask(stream, dbAddr, dbValue);

    // 上报Profiling任务
    ReduceProfilingProcess(
        reinterpret_cast<const void *>(locRmaBufSliceLite.GetAddr()),
        reinterpret_cast<const void *>(rmtRmaBufSliceLite.GetAddr()), locRmaBufSliceLite.GetSize(), reduceIn, stream,
        taskId);

    // Poll Cq
    std::vector<int32_t> errList = {};
    connVec_[0]->PollCq(1, 5, errList, dbAddr, dbValue);
}

void RoceTransportLiteImpl::WriteWithNotify(const RmaBufferLite &loc, const Buffer &rmt,
                                            const WithNotifyIn &withNotify, const StreamLite &stream)
{
    u64 dbAddr = 0;
    u64 dbValue = 0;
    u32 notifyIdx = withNotify.index_;
    auto taskId = stream.GetRtsq()->GetTaskId();

    auto locRmaBufSliceLite = GetRmaBufSlicelite(loc);
    auto rmtRmaBufSliceLite = GetRmtRmaBufSliceLite(rmt);
    auto locNotifySliceLite = GetNotifySlicelite(notifyIdx);
    auto rmtNotifySliceLite = GetRmtNotifySliceLite(notifyIdx);

    // Post Wqe && return dbValue
    connVec_[0]->WriteWithNotify(locRmaBufSliceLite, rmtRmaBufSliceLite, locNotifySliceLite, rmtNotifySliceLite,
                                 dbAddr, dbValue);

    // Ring Doorbell
    BuildRdmaDbSendTask(stream, dbAddr, dbValue);

    // 上报Profiling任务
    WriteWithNotifyProfilingProcess(
        reinterpret_cast<const void *>(locRmaBufSliceLite.GetAddr()),
        reinterpret_cast<const void *>(rmtRmaBufSliceLite.GetAddr()), locRmaBufSliceLite.GetSize(), stream, taskId,
        rmtNotifySliceLite.GetNotifyId());

    // Poll Cq
    std::vector<int32_t> errList = {};
    connVec_[0]->PollCq(2, 5, errList, dbAddr, dbValue);
}

void RoceTransportLiteImpl::WriteReduceWithNotify(const RmaBufferLite &loc, const Buffer &rmt, const ReduceIn &reduceIn,
                                                   const WithNotifyIn &withNotify, const StreamLite &stream)
{
    u64 dbAddr = 0;
    u64 dbValue = 0;
    u32 notifyIdx = withNotify.index_;
    auto taskId = stream.GetRtsq()->GetTaskId();

    auto locRmaBufSliceLite = GetRmaBufSlicelite(loc);
    auto rmtRmaBufSliceLite = GetRmtRmaBufSliceLite(rmt);
    auto locNotifySliceLite = GetNotifySlicelite(notifyIdx);
    auto rmtNotifySliceLite = GetRmtNotifySliceLite(notifyIdx);

    // Post Wqe && return dbValue
    connVec_[0]->WriteReduceWithNotify(locRmaBufSliceLite, rmtRmaBufSliceLite, locNotifySliceLite,
                                       rmtNotifySliceLite, reduceIn.dataType, reduceIn.reduceOp, dbAddr, dbValue);

    // Ring Doorbell
    BuildRdmaDbSendTask(stream, dbAddr, dbValue);

    // 上报Profiling任务
    WriteReduceWithNotifyProfilingProcess(
        reinterpret_cast<const void *>(locRmaBufSliceLite.GetAddr()),
        reinterpret_cast<const void *>(rmtRmaBufSliceLite.GetAddr()), locRmaBufSliceLite.GetSize(), reduceIn, stream,
        taskId, rmtNotifySliceLite.GetNotifyId());

    // Poll Cq
    std::vector<int32_t> errList = {};
    connVec_[0]->PollCq(2, 5, errList, dbAddr, dbValue);
}

HcclResult RoceTransportLiteImpl::Fence()
{
    fence_ = true;
    HCCL_INFO("[%s] SUCCESS. fence[%d]", __func__, fence_);
    return HCCL_SUCCESS;
}

void RoceTransportLiteImpl::Post(u32 index, const StreamLite &stream)
{
    u64 dbAddr = 0;
    u64 dbValue = 0;
    auto taskId = stream.GetRtsq()->GetTaskId();

    auto locNotifySliceLite = GetNotifySlicelite(index);
    auto rmtNotifySliceLite = GetRmtNotifySliceLite(index);

    // Post Wqe && return dbValue
    connVec_[0]->Write(locNotifySliceLite, rmtNotifySliceLite, dbAddr, dbValue);

    // Ring Doorbell
    BuildRdmaDbSendTask(stream, dbAddr, dbValue);

    // 上报Profiling任务
    NotifyRecordProfilingProcess(
        reinterpret_cast<const void *>(locNotifySliceLite.GetAddr()),
        reinterpret_cast<const void *>(rmtNotifySliceLite.GetAddr()), locNotifySliceLite.GetSize(), stream, taskId,
        rmtNotifySliceLite.GetNotifyId());

    // Poll Cq
    std::vector<int32_t> errList = {};
    connVec_[0]->PollCq(1, 5, errList, dbAddr, dbValue);
}

HcclResult RoceTransportLiteImpl::PollCq(
    int32_t numEntries, int32_t timeOut, std::vector<int32_t> &errList, const StreamLite &stream)
{
    u64 dbAddr = 0;
    u64 cqDbValue = 0;
    HcclResult ret = HCCL_SUCCESS;

    // Poll numEntries个Cqe, 返回异常的status, 同时返回cq的db
    ret = connVec_[0]->PollCq(numEntries, timeOut, errList, dbAddr, cqDbValue);

    return ret;
}

void RoceTransportLiteImpl::WaitWithTimeout(u32 index, const StreamLite &stream, u32 timeout)
{
    auto taskId = stream.GetRtsq()->GetTaskId();
    auto notifyId = localNotifies_[index]->GetId();
    BuildNotifyWaitTask(notifyId, stream, timeout);

    // 上报Profiling任务
    NotifyWaitProfilingProcess(notifyId, stream, taskId);
}

// 下发Rtsq sqe, 敲DB
void RoceTransportLiteImpl::BuildRdmaDbSendTask(const StreamLite &stream, u64 remoteAddr, u64 dbValue) const
{
    stream.GetRtsq()->RdmaDbSend(remoteAddr, dbValue);
    stream.GetRtsq()->LaunchTask();
    HCCL_INFO("[RoceTransportLiteImpl::%s] Rtsq RdmaDbSend Sqe LaunchTask Immediately. ", __func__);
}

// 下发Rtsq sqe, NotifyWait
void RoceTransportLiteImpl::BuildNotifyWaitTask(u32 notifyId, const StreamLite &stream, u32 timeout) const
{
    stream.GetRtsq()->NotifyWait(notifyId, timeout);
    stream.GetRtsq()->LaunchTask();
    HCCL_INFO("[RoceTransportLiteImpl::%s] Rtsq NotifyWait Sqe LaunchTask Immediately. ", __func__);
}

void RoceTransportLiteImpl::ProfilingProcess(const void *src, const void *dst, u64 size, const StreamLite &stream,
                                             DmaOp dmaOp, u32 taskId)
{
    // 未开启任务上报时直接返回
    if (!IsReportTask()) {
        return;
    }

    // 填充RDMA任务信息
    TaskParam taskParam{};
    taskParam.taskType                 = TaskParamType::TASK_RDMA;
    taskParam.beginTime                = ProfGetCurCpuTimestamp();
    taskParam.taskPara.DMA.src         = src;
    taskParam.taskPara.DMA.dst         = dst;
    taskParam.taskPara.DMA.size        = size;
    taskParam.taskPara.DMA.notifyID    = INVALID_VALUE_NOTIFYID;
    taskParam.taskPara.DMA.notifyValue = 0xffffffff;
    taskParam.taskPara.DMA.linkType    = DfxLinkType::ROCE;
    taskParam.taskPara.DMA.dmaOp       = dmaOp;

    HCCL_INFO("[RoceTransportLiteImpl::%s][ProfilingTaskParam] sqId[%u], taskId[%u], taskType[%s], "
              "beginTime[%llu], src[%p], dst[%p], size[%zu], notifyId[%llu], notifyValue[%u], linkType[%s], "
              "dmaOp[%s]",
              __func__, stream.GetSqId(), taskId, taskParam.taskType.Describe().c_str(), taskParam.beginTime,
              taskParam.taskPara.DMA.src, taskParam.taskPara.DMA.dst, taskParam.taskPara.DMA.size,
              taskParam.taskPara.DMA.notifyID, taskParam.taskPara.DMA.notifyValue,
              taskParam.taskPara.DMA.linkType.Describe().c_str(), taskParam.taskPara.DMA.dmaOp.Describe().c_str());

    // 保存任务信息
    newCallback_(stream.GetSqId(), taskId, taskParam, reinterpret_cast<u64>(this));
}

void RoceTransportLiteImpl::ReduceProfilingProcess(const void *src, const void *dst, u64 size,
                                                   const ReduceIn &reduceIn, const StreamLite &stream, u32 taskId)
{
    // 未开启任务上报时直接返回
    if (!IsReportTask()) {
        return;
    }

    // 填充Reduce任务信息
    TaskParam taskParam{};
    taskParam.taskType                       = TaskParamType::TASK_REDUCE_INLINE;
    taskParam.beginTime                      = ProfGetCurCpuTimestamp();
    taskParam.taskPara.Reduce.src            = src;
    taskParam.taskPara.Reduce.dst            = dst;
    taskParam.taskPara.Reduce.size           = size;
    taskParam.taskPara.Reduce.notifyID       = INVALID_VALUE_NOTIFYID;
    taskParam.taskPara.Reduce.notifyValue    = 0xffffffff;
    taskParam.taskPara.Reduce.linkType       = DfxLinkType::ROCE;
    taskParam.taskPara.Reduce.reduceOp       = ConvertReduceOpToHcclReduceOp(reduceIn.reduceOp);
    taskParam.taskPara.Reduce.dataType       = DataTypeToHcclDataType(reduceIn.dataType);

    HCCL_INFO("[RoceTransportLiteImpl::%s][ProfilingTaskParam] sqId[%u], taskId[%u], taskType[%s], "
              "beginTime[%llu], src[%p], dst[%p], size[%zu], notifyId[%llu], notifyValue[%u], linkType[%s], "
              "dataType[%d], reduceOp[%d]",
              __func__, stream.GetSqId(), taskId, taskParam.taskType.Describe().c_str(), taskParam.beginTime,
              taskParam.taskPara.Reduce.src, taskParam.taskPara.Reduce.dst, taskParam.taskPara.Reduce.size,
              taskParam.taskPara.Reduce.notifyID, taskParam.taskPara.Reduce.notifyValue,
              taskParam.taskPara.Reduce.linkType.Describe().c_str(),
              static_cast<int>(taskParam.taskPara.Reduce.dataType),
              static_cast<int>(taskParam.taskPara.Reduce.reduceOp));

    // 保存任务信息
    newCallback_(stream.GetSqId(), taskId, taskParam, reinterpret_cast<u64>(this));
}

void RoceTransportLiteImpl::WriteWithNotifyProfilingProcess(const void *src, const void *dst, u64 size,
                                                            const StreamLite &stream, u32 taskId, u64 notifyId)
{
    // 未开启任务上报时直接返回
    if (!IsReportTask()) {
        return;
    }

    // 填充WriteWithNotify任务信息
    TaskParam taskParam{};
    taskParam.taskType                 = TaskParamType::TASK_WRITE_WITH_NOTIFY;
    taskParam.beginTime                = ProfGetCurCpuTimestamp();
    taskParam.taskPara.DMA.src         = src;
    taskParam.taskPara.DMA.dst         = dst;
    taskParam.taskPara.DMA.size        = size;
    taskParam.taskPara.DMA.notifyID    = notifyId;
    taskParam.taskPara.DMA.notifyValue = 1;
    taskParam.taskPara.DMA.linkType    = DfxLinkType::ROCE;
    taskParam.taskPara.DMA.dmaOp       = DmaOp::HCCL_DMA_WRITE;

    HCCL_INFO("[RoceTransportLiteImpl::%s][ProfilingTaskParam] sqId[%u], taskId[%u], taskType[%s], "
              "beginTime[%llu], src[%p], dst[%p], size[%zu], notifyId[%llu], notifyValue[%u], linkType[%s], "
              "dmaOp[%s]",
              __func__, stream.GetSqId(), taskId, taskParam.taskType.Describe().c_str(), taskParam.beginTime,
              taskParam.taskPara.DMA.src, taskParam.taskPara.DMA.dst, taskParam.taskPara.DMA.size,
              taskParam.taskPara.DMA.notifyID, taskParam.taskPara.DMA.notifyValue,
              taskParam.taskPara.DMA.linkType.Describe().c_str(), taskParam.taskPara.DMA.dmaOp.Describe().c_str());

    // 保存任务信息
    newCallback_(stream.GetSqId(), taskId, taskParam, reinterpret_cast<u64>(this));
}

void RoceTransportLiteImpl::WriteReduceWithNotifyProfilingProcess(const void *src, const void *dst, u64 size,
                                                                  const ReduceIn &reduceIn,
                                                                  const StreamLite &stream, u32 taskId,
                                                                  u64 notifyId)
{
    // 未开启任务上报时直接返回
    if (!IsReportTask()) {
        return;
    }

    // 填充WriteReduceWithNotify任务信息
    TaskParam taskParam{};
    taskParam.taskType                       = TaskParamType::TASK_WRITE_REDUCE_WITH_NOTIFY;
    taskParam.beginTime                      = ProfGetCurCpuTimestamp();
    taskParam.taskPara.Reduce.src            = src;
    taskParam.taskPara.Reduce.dst            = dst;
    taskParam.taskPara.Reduce.size           = size;
    taskParam.taskPara.Reduce.notifyID       = notifyId;
    taskParam.taskPara.Reduce.notifyValue    = 1;
    taskParam.taskPara.Reduce.linkType       = DfxLinkType::ROCE;
    taskParam.taskPara.Reduce.reduceOp       = ConvertReduceOpToHcclReduceOp(reduceIn.reduceOp);
    taskParam.taskPara.Reduce.dataType       = DataTypeToHcclDataType(reduceIn.dataType);

    HCCL_INFO("[RoceTransportLiteImpl::%s][ProfilingTaskParam] sqId[%u], taskId[%u], taskType[%s], "
              "beginTime[%llu], src[%p], dst[%p], size[%zu], notifyId[%llu], notifyValue[%u], linkType[%s], "
              "dataType[%d], reduceOp[%d]",
              __func__, stream.GetSqId(), taskId, taskParam.taskType.Describe().c_str(), taskParam.beginTime,
              taskParam.taskPara.Reduce.src, taskParam.taskPara.Reduce.dst, taskParam.taskPara.Reduce.size,
              taskParam.taskPara.Reduce.notifyID, taskParam.taskPara.Reduce.notifyValue,
              taskParam.taskPara.Reduce.linkType.Describe().c_str(),
              static_cast<int>(taskParam.taskPara.Reduce.dataType),
              static_cast<int>(taskParam.taskPara.Reduce.reduceOp));

    // 保存任务信息
    newCallback_(stream.GetSqId(), taskId, taskParam, reinterpret_cast<u64>(this));
}

void RoceTransportLiteImpl::NotifyRecordProfilingProcess(const void *src, const void *dst, u64 size,
                                                         const StreamLite &stream, u32 taskId, u64 notifyId)
{
    // 未开启任务上报时直接返回
    if (!IsReportTask()) {
        return;
    }

    // 填充Post任务信息
    TaskParam taskParam{};
    taskParam.taskType                 = TaskParamType::TASK_RDMA;
    taskParam.beginTime                = ProfGetCurCpuTimestamp();
    taskParam.taskPara.DMA.src         = src;
    taskParam.taskPara.DMA.dst         = dst;
    taskParam.taskPara.DMA.size        = size;
    taskParam.taskPara.DMA.notifyID    = notifyId;
    taskParam.taskPara.DMA.notifyValue = 1;
    taskParam.taskPara.DMA.linkType    = DfxLinkType::ROCE;
    taskParam.taskPara.DMA.dmaOp       = DmaOp::HCCL_DMA_WRITE;

    HCCL_INFO("[RoceTransportLiteImpl::%s][ProfilingTaskParam] sqId[%u], taskId[%u], taskType[%s], "
              "beginTime[%llu], src[%p], dst[%p], size[%zu], notifyId[%llu], notifyValue[%u], linkType[%s], "
              "dmaOp[%s]",
              __func__, stream.GetSqId(), taskId, taskParam.taskType.Describe().c_str(), taskParam.beginTime,
              taskParam.taskPara.DMA.src, taskParam.taskPara.DMA.dst, taskParam.taskPara.DMA.size,
              taskParam.taskPara.DMA.notifyID, taskParam.taskPara.DMA.notifyValue,
              taskParam.taskPara.DMA.linkType.Describe().c_str(), taskParam.taskPara.DMA.dmaOp.Describe().c_str());

    // 保存任务信息
    newCallback_(stream.GetSqId(), taskId, taskParam, reinterpret_cast<u64>(this));
}

void RoceTransportLiteImpl::NotifyWaitProfilingProcess(u64 notifyId, const StreamLite &stream, u32 taskId)
{
    // 未开启任务上报时直接返回
    if (!IsReportTask()) {
        return;
    }

    // 填充Wait任务信息
    TaskParam taskParam{};
    taskParam.taskType                 = TaskParamType::TASK_NOTIFY_WAIT;
    taskParam.beginTime                = ProfGetCurCpuTimestamp();
    taskParam.taskPara.Notify.notifyID = notifyId;
    taskParam.taskPara.Notify.value    = 1;

    HCCL_INFO("[RoceTransportLiteImpl::%s][ProfilingTaskParam] sqId[%u], taskId[%u], taskType[%s], "
              "beginTime[%llu], notifyId[%llu], notifyValue[%u]",
              __func__, stream.GetSqId(), taskId, taskParam.taskType.Describe().c_str(), taskParam.beginTime,
              taskParam.taskPara.Notify.notifyID, taskParam.taskPara.Notify.value);

    // 保存任务信息
    newCallback_(stream.GetSqId(), taskId, taskParam, reinterpret_cast<u64>(this));
}

bool RoceTransportLiteImpl::IsReportTask()
{
    // TaskException或Profiling开启且Callback已注册时，允许上报
    return (taskExceptionEnable_ || ProfilingHandlerLite::GetInstance().GetProfL1State()) && newCallback_ != nullptr;
}

} // namespace Hccl
