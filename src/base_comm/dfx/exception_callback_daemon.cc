/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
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

extern "C" {
int drvGetLocalDevIDByHostDevID(uint32_t host_dev_id, uint32_t* local_dev_id);
}

namespace Hcomm {

ExceptionCallBackDeamon& ExceptionCallBackDeamon::GetInstance() {
    static ExceptionCallBackDeamon instance;
    return instance;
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
    if (cqeStatus == dfx::CqeStatus::kCqeInnerError) {
        HCCL_ERROR("[ExceptionCallBackDeamon][CheckExceptionCqe] CqReportRecv internal error, "
            "devId[%u], streamId[%u], sqId[%u]", devId, streamLite->GetId(), streamLite->GetSqId());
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

    FillExceptionInfo(exceptionInfo, thread, streamLite->GetSqId(), cqeException);

    return static_cast<int32_t>(cqeStatus);
}

void ExceptionCallBackDeamon::FillExceptionInfo(HcommExceptionInfo &exceptionInfo, hccl::Thread *thread,
    uint32_t channel, const rtLogicCqReport_t &cqeException) {
    if (thread == nullptr) {
        HCCL_ERROR("[ExceptionCallBackDeamon][FillExceptionInfo] thread is nullptr");
        return;
    }

    exceptionInfo.thread = reinterpret_cast<uint64_t>(thread);
    exceptionInfo.channel = channel;
    exceptionInfo.taskId = cqeException.taskId;
    exceptionInfo.retCode = cqeException.errorCode;

    exceptionInfo.expandInfo.type = HCOMM_EXCEPTION_STARS;
    exceptionInfo.expandInfo.detail.starsInfo.starsErrcode = cqeException.errorCode;
    exceptionInfo.expandInfo.detail.starsInfo.seqType = cqeException.sqeType;
    exceptionInfo.expandInfo.detail.starsInfo.statusMerged = cqeException.errorType;
}

int32_t ExceptionCallBackDeamon::HandleExceptionCqe() {
    int32_t exceptionCount = 0;
    const auto &threads = AicpuThreadProcess::GetThreads();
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
        int32_t drvRet = drvGetLocalDevIDByHostDevID(phyId, &localDevId);
        if (drvRet != 0) {
            HCCL_ERROR("[ExceptionCallBackDeamon][HandleExceptionCqe] drvGetLocalDevIDByHostDevID failed, "
                       "phyId=%u, ret=%d", phyId, drvRet);
            continue;
        }

        HcommExceptionInfo exceptionInfo{};
        int32_t pollRet = CheckExceptionCqe(thread.get(), localDevId, exceptionInfo);
        if (pollRet > 0) {
            exceptionCount++;
            ExceptionCallbackMgr::GetInstance().NotifyAll(exceptionInfo);
        }
    }
    return exceptionCount;
}

void ExceptionCallBackDeamon::Call() {
    if (stopCall_) {
        return;
    }

    int32_t ret = HandleExceptionCqe();
    if (ret > 0) {
        stopCall_ = true;
        HCCL_ERROR("[ExceptionCallBackDeamon][Call] HandleExceptionCqe found %d exceptions, stop polling", ret);
    }
}

}  // namespace Hcomm
