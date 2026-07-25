/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "exception_callback_daemon.h"
#include "log.h"
#include "thread.h"
#include "stream_lite.h"
#include "aicpu_thread_process.h"
#include "exception_callback_mgr.h"
#include "channel_task_map.h"
#include "ascend_hal.h"

namespace Hcomm {

    constexpr u32 URMA_STARTS_CQE_FAILEDERR = 0x5;
ExceptionCallBackDeamon& ExceptionCallBackDeamon::GetInstance() {
    static ExceptionCallBackDeamon instance;
    return instance;
}

uint32_t ExceptionCallBackDeamon::GetSqeId(uint16_t taskId, uint16_t streamId)
{
    constexpr uint32_t TASK_ID_SHIFT_BITS = 16;
    return (static_cast<uint32_t>(taskId) << TASK_ID_SHIFT_BITS) | static_cast<uint32_t>(streamId);
}

bool ExceptionCallBackDeamon::IsSqValid(uint32_t devId, uint32_t sqId)
{
    u32 head = 0;
    u32 tail = 0;
    halSqCqQueryInfo queryInfo{};

    queryInfo.tsId = 0;
    queryInfo.sqId = sqId;
    queryInfo.cqId = 0;
    queryInfo.type = DRV_NORMAL_TYPE;
    queryInfo.prop = DRV_SQCQ_PROP_SQ_TAIL;
    drvError_t ret = halSqCqQuery(devId, &queryInfo);
    if (ret != 0) {
        return false;
    }
    tail = queryInfo.value[0];

    queryInfo.tsId = 0;
    queryInfo.sqId = sqId;
    queryInfo.cqId = 0;
    queryInfo.type = DRV_NORMAL_TYPE;
    queryInfo.prop = DRV_SQCQ_PROP_SQ_HEAD;
    ret = halSqCqQuery(devId, &queryInfo);
    if (ret != 0) {
        return false;
    }
    head = queryInfo.value[0];
    if (head == tail) {
        return false;
    }
    return true;
}

int32_t ExceptionCallBackDeamon::CheckRepeatBySqeId(Hccl::StreamLite *streamLite, uint32_t devId,
    uint16_t taskId, uint16_t streamId)
{
    if (streamLite == nullptr) {
        HCCL_ERROR("[ExceptionCallBackDeamon][CheckRepeatBySqeId] StreamLite is nullptr");
        return -1;
    }

    const uint32_t sqId = streamLite->GetSqId();
    const uint32_t sqeId = GetSqeId(taskId, streamId);

    auto it = threadsPrinted_.find(sqId);
    if (it != threadsPrinted_.end() && it->second == sqeId) {
        HCCL_RUN_INFO("[TaskException][AICPU]sqId:%u, sqeId:%u has been printed, skip", sqId, sqeId);
        return -1;
    }
    threadsPrinted_[sqId] = sqeId;
    return 0;
}

int32_t ExceptionCallBackDeamon::CheckExceptionCqe(hccl::Thread *thread, uint32_t devId, HcommExceptionInfo &exceptionInfo) {
    if (thread == nullptr) {
        HCCL_ERROR("[ExceptionCallBackDeamon][CheckExceptionCqe] thread is nullptr");
        return -1;
    }

    Hccl::StreamLite *streamLite = static_cast<Hccl::StreamLite *>(thread->GetStreamLitePtr());
    if (streamLite == nullptr) {
        HCCL_ERROR("[ExceptionCallBackDeamon][CheckExceptionCqe] StreamLite is nullptr");
        return -1;
    }

    uint32_t sqId = streamLite->GetSqId();
    if (sqCqeErrorSet_.count(sqId) > 0) {
        return 0;
    }


    constexpr uint32_t REPORT_SIZE = 1;
    rtLogicCqReport_t streamReport[REPORT_SIZE] = {};

    CqeQueryInput cqeQueryInput{};
    cqeQueryInput.devId = devId;
    cqeQueryInput.streamId = streamLite->GetId();
    cqeQueryInput.sqId = streamLite->GetSqId();
    cqeQueryInput.cqId = streamLite->GetCqId();
    cqeQueryInput.type = static_cast<uint32_t>(DRV_LOGIC_TYPE);
    cqeQueryInput.cqeAddr = reinterpret_cast<uint8_t *>(streamReport);

    rtLogicCqReport_t cqeException{};
    dfx::CqeStatus cqeStatus = CqReportRecv(cqeQueryInput, cqeException);
    if (cqeStatus == dfx::CqeStatus::kCqeTimeOut) {
        cqeException.taskId = 0xFFFF;
    }
    
    if(CheckRepeatBySqeId(streamLite, devId, cqeException.taskId, cqeException.streamId) != 0) {
        return 0;
    }

    if (cqeStatus == dfx::CqeStatus::kCqeInnerError) {
        HCCL_ERROR("[ExceptionCallBackDeamon][CheckExceptionCqe] CqReportRecv internal error, "
            "devId[%u], streamId[%u], sqId[%u], skip this sq in future polls", devId, streamLite->GetId(), sqId);
        sqCqeErrorSet_.insert(sqId);
        return -1;
    }

    if (cqeStatus == dfx::CqeStatus::kDefault) {
        return 0;
    }

    if ((cqeException.errorType & RT_STARS_EXIST_ERROR) == 0U) {
        return 0;
    }

    HCCL_ERROR("[ExceptionCallBackDeamon][CheckExceptionCqe] CQE exception detected, "
        "devId[%u], streamId[%u], taskId[%u], errorCode[0x%x], errorType[0x%x]",
        devId, cqeException.streamId, cqeException.taskId, cqeException.errorCode, cqeException.errorType);

    constexpr uint32_t TASK_ID_SHIFT_BITS = 16;
    uint32_t sqeId = (static_cast<uint32_t>(cqeException.taskId) << TASK_ID_SHIFT_BITS)
        | static_cast<uint32_t>(cqeException.streamId);
    uint64_t channel = ChannelTaskMap::GetInstance().Lookup(streamLite->GetSqId(), sqeId);
    FillExceptionInfo(exceptionInfo, thread, channel, cqeException.taskId, cqeException);

    return static_cast<int32_t>(cqeStatus);
}

// 把UB类错误码转换成Ts对应的错误码
uint32_t ExceptionCallBackDeamon::SwitchCqeErrCodeToHcclErrCode(uint32_t cqeErrCode) {
    switch (cqeErrCode) {
        case URMA_STARTS_CQE_FAILEDERR:
            return HCCL_E_INTERNAL;
        default:
            return HCCL_E_ROCE_TRANSFER;
    }
}

void ExceptionCallBackDeamon::FillExceptionInfo(HcommExceptionInfo &exceptionInfo, hccl::Thread *thread,
    uint64_t channel, uint32_t taskId, const rtLogicCqReport_t &cqeException) {
    if (thread == nullptr) {
        HCCL_ERROR("[ExceptionCallBackDeamon][FillExceptionInfo] thread is nullptr");
        return;
    }

    exceptionInfo.thread = reinterpret_cast<uint64_t>(thread);
    exceptionInfo.channel = channel;
    exceptionInfo.taskId = taskId;
    exceptionInfo.retCode = SwitchCqeErrCodeToHcclErrCode(cqeException.errorCode & 0xFF);

    exceptionInfo.expandInfo.type = HCOMM_EXCEPTION_STARS;
    exceptionInfo.expandInfo.detail.starsInfo.starsErrcode = cqeException.errorType;
    exceptionInfo.expandInfo.detail.starsInfo.seqType = cqeException.sqeType;
    exceptionInfo.expandInfo.detail.starsInfo.statusMerged = cqeException.errorCode & 0xFF;
}

int32_t ExceptionCallBackDeamon::HandleExceptionCqe() {
    std::shared_lock<std::shared_mutex> rwlock(AicpuThreadProcess::GetMutex());
    std::vector<std::shared_ptr<hccl::Thread>> threads = AicpuThreadProcess::GetThreads();
    int32_t exceptionCount = 0;

    for (auto &thread : threads) {
        if (thread == nullptr) {
            continue;
        }
        Hccl::StreamLite *streamLite = static_cast<Hccl::StreamLite *>(thread->GetStreamLitePtr());
        if (streamLite == nullptr) {
            continue;
        }

        uint32_t phyId = streamLite->GetDevPhyId();
        uint32_t localDevId = 0;
        drvError_t drvRet = drvGetLocalDevIDByHostDevID(phyId, &localDevId);
        if (drvRet != DRV_ERROR_NONE) {
            HCCL_ERROR("[ExceptionCallBackDeamon][HandleExceptionCqe] drvGetLocalDevIDByHostDevID failed, "
                       "phyId=%u, ret=%d", phyId, drvRet);
            continue;
        }

        // if (!IsStreamActive(streamLite)) {
        //     continue;
        // }

        HcommExceptionInfo exceptionInfo{};
        int32_t pollRet = CheckExceptionCqe(thread.get(), localDevId, exceptionInfo);
        if (pollRet > 0) {
            exceptionCount++;
            ExceptionCallbackMgr::GetInstance().NotifyAll(exceptionInfo);
        }
    }
    return exceptionCount;
}

bool ExceptionCallBackDeamon::IsStreamActive(Hccl::StreamLite *streamLite)
{
    if (streamLite == nullptr) {
        return false;
    }
    auto *rtsq = streamLite->GetRtsq();
    if (rtsq == nullptr) {
        HCCL_WARNING("[%s]Stream[%u] rtsq is nullptr.", __func__, streamLite->GetId());
        return false;
    }
    u32 sqHead = 0;
    u32 sqTail = 0;
    try {
        sqHead = rtsq->QuerySqHead();
        sqTail = rtsq->QuerySqTail();
    } catch (const std::exception &e) {
        HCCL_WARNING("[%s]QuerySqHead/Tail failed, streamId[%u], err[%s]", __func__, streamLite->GetId(), e.what());
        return false;
    }
    if (sqHead == sqTail) {
        return false;
    }
    return true;
}

void ExceptionCallBackDeamon::Call() {
    // if (stopCall_) {
    //     return;
    // }

    int32_t ret = HandleExceptionCqe();
    if (ret > 0) {
        // stopCall_ = true;
        HCCL_ERROR("[ExceptionCallBackDeamon][Call] HandleExceptionCqe found %d exceptions, stop polling", ret);
    }
}

void ExceptionCallBackDeamon::ClearStreamState(uint32_t sqId)
{
    threadsPrinted_.erase(sqId);
    sqCqeErrorSet_.erase(sqId);
    HCCL_INFO("[ExceptionCallBackDeamon][%s] sqId[%u] state cleared", __func__, sqId);
}

}  // namespace Hcomm
