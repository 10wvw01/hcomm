/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "base_thread_cqe_monitor.h"
#include "exception_callback_mgr.h"
#include "aicpu_thread_process.h"
#include "dev_cq_monitor_registry.h"
#include "stream_lite.h"
#include "securec.h"
#include "log.h"

namespace hcomm {

constexpr uint8_t UB_SQE_TYPE = 9;

BaseThreadCqeMonitor &BaseThreadCqeMonitor::GetInstance()
{
    static BaseThreadCqeMonitor instance;
    return instance;
}

void BaseThreadCqeMonitor::Init(u32 devId, unsigned int hostPid, unsigned int vfId)
{
    devId_ = devId;
    hostPid_ = hostPid;
    vfId_ = vfId;
    externalStop_ = false;
    HCCL_INFO("[BaseThreadCqeMonitor][Init] devId[%u], hostPid[%u], vfId[%u]", devId, hostPid, vfId);
}

void BaseThreadCqeMonitor::Stop()
{
    externalStop_ = true;
    HCCL_INFO("[BaseThreadCqeMonitor][Stop] externalStop set, monitor will skip on next call");
}

void BaseThreadCqeMonitor::Resume()
{
    externalStop_ = false;
    HCCL_INFO("[BaseThreadCqeMonitor][Resume] externalStop cleared, monitor resumed");
}

void BaseThreadCqeMonitor::Call()
{
    if (stopCall_ || externalStop_) {
        return;
    }
    HandleExceptionCqe();
    HandleChannelCqe();
}

void BaseThreadCqeMonitor::HandleExceptionCqe()
{
    std::vector<std::shared_ptr<hccl::Thread>> threads = AicpuThreadProcess::GetAllThreads();
    for (auto &thread : threads) {
        if (thread == nullptr) {
            continue;
        }
        Hccl::StreamLite *streamLite = static_cast<Hccl::StreamLite *>(thread->GetStreamLitePtr());
        if (streamLite == nullptr) {
            continue;
        }

        constexpr u32 reportSize = MAX_REPORT_CNT;
        rtLogicCqReport_t streamReport[reportSize];

        dfx::CqeQueryInput cqeQueryInput;
        cqeQueryInput.devId = devId_;
        cqeQueryInput.streamId = streamLite->GetId();
        cqeQueryInput.sqId = streamLite->GetSqId();
        cqeQueryInput.cqId = streamLite->GetCqId();
        cqeQueryInput.type = static_cast<uint32_t>(DRV_LOGIC_TYPE);
        cqeQueryInput.cqeAddr = reinterpret_cast<uint8_t *>(streamReport);

        rtLogicCqReport_t cqeException;
        dfx::CqeStatus cqeStatus = CqReportRecv(cqeQueryInput, cqeException);
        if (cqeStatus == dfx::CqeStatus::kCqeInnerError) {
            HCCL_ERROR("[BaseThreadCqeMonitor][HandleExceptionCqe] CqReportRecv fail, %s",
                cqeQueryInput.ToString().c_str());
            stopCall_ = true;
            return;
        }
        if (cqeStatus != dfx::CqeStatus::kDefault) {
            uint64_t threadHandle = reinterpret_cast<uint64_t>(thread.get());
            ProcessCqe(cqeException, cqeStatus, threadHandle);
        }
    }
}

void BaseThreadCqeMonitor::ProcessCqe(const rtLogicCqReport_t &exceptionInfo, const dfx::CqeStatus &cqeStatus,
    uint64_t threadHandle)
{
    HCCL_ERROR("[BaseThreadCqeMonitor][ProcessCqe] cqeStatus[%d], sqId[%u], taskId[%u], streamId[%u], "
        "sqeType[%u], errorType[%u], errorCode[0x%x]",
        static_cast<int>(cqeStatus), exceptionInfo.sqId, exceptionInfo.taskId, exceptionInfo.streamId,
        exceptionInfo.sqeType, exceptionInfo.errorType, exceptionInfo.errorCode);

    HcommExceptionInfo exInfo{};
    FillExceptionInfo(exInfo, exceptionInfo, threadHandle);
    ExceptionCallbackMgr::GetInstance().NotifyAll(exInfo);
}

void BaseThreadCqeMonitor::FillExceptionInfo(HcommExceptionInfo &exInfo, const rtLogicCqReport_t &cqeReport,
    uint64_t threadHandle)
{
    exInfo.taskId = cqeReport.taskId;
    exInfo.thread = threadHandle;
    exInfo.channel = 0;
    exInfo.retCode = cqeReport.errorCode;

    if (cqeReport.sqeType == UB_SQE_TYPE) {
        exInfo.expandIfo.type = HCOMM_EXCEPTION_UB_DEVICE;
    } else {
        exInfo.expandIfo.type = HCOMM_EXCEPTION_STARS;
    }

    exInfo.expandIfo.detail.starsInfo.seqType = cqeReport.sqeType;
    exInfo.expandIfo.detail.starsInfo.statusMerged = cqeReport.errorType;
    exInfo.expandIfo.detail.starsInfo.starsErrcode = cqeReport.errorCode;
}

HcclResult BaseThreadCqeMonitor::MapKindToExpandType(hcomm::HcommChannelKind kind,
    HcommExceptionExpandType &type) const
{
    switch (kind) {
        case hcomm::HcommChannelKind::AICPU_TS_ROCE:
        case hcomm::HcommChannelKind::AICPU_TS_ROCE_V2:
            type = HCOMM_EXCEPTION_ROCE_DEVICE;
            break;
        case hcomm::HcommChannelKind::AICPU_TS_URMA:
        case hcomm::HcommChannelKind::AICPU_TS_UBOE:
            type = HCOMM_EXCEPTION_UB_DEVICE;
            break;
        default:
            HCCL_WARNING("[BaseThreadCqeMonitor][MapKindToExpandType] unsupported kind[%u]",
                static_cast<uint32_t>(kind));
            return HCCL_E_NOT_SUPPORT;
    }
    return HCCL_SUCCESS;
}

void BaseThreadCqeMonitor::ReportChannelException(const DevCqEntry &entry, const uint8_t *cqeData,
    uint32_t cqeSize, uint32_t status)
{
    HcommExceptionInfo exInfo{};
    exInfo.taskId = 0;
    exInfo.thread = 0;
    exInfo.channel = entry.channelHandle;
    exInfo.retCode = status;

    HcommExceptionExpandType expandType;
    if (MapKindToExpandType(entry.channelKind, expandType) != HCCL_SUCCESS) {
        return;
    }
    exInfo.expandIfo.type = expandType;

    uint32_t copySize = std::min(cqeSize, static_cast<uint32_t>(sizeof(RoCEExDetailInfo)));
    if (expandType == HCOMM_EXCEPTION_UB_DEVICE) {
        copySize = std::min(cqeSize, static_cast<uint32_t>(sizeof(UBExDetailInfo)));
        errno_t sret = memcpy_s(exInfo.expandIfo.detail.ubInfo.crStatus, sizeof(UBExDetailInfo),
            cqeData, copySize);
        if (sret != EOK) {
            HCCL_ERROR("[BaseThreadCqeMonitor][ReportChannelException] memcpy_s ub cqe fail, "
                "channel[0x%llx], status[%u]", entry.channelHandle, status);
        }
    } else {
        errno_t sret = memcpy_s(exInfo.expandIfo.detail.roceInfo.wc, sizeof(RoCEExDetailInfo),
            cqeData, copySize);
        if (sret != EOK) {
            HCCL_ERROR("[BaseThreadCqeMonitor][ReportChannelException] memcpy_s roce cqe fail, "
                "channel[0x%llx], status[%u]", entry.channelHandle, status);
        }
    }

    HCCL_ERROR("[BaseThreadCqeMonitor][ReportChannelException] channel[0x%llx], kind[%u], cqn[%u], "
        "status[%u], expandType[%d]", entry.channelHandle, static_cast<uint32_t>(entry.channelKind),
        entry.cqn, status, static_cast<int>(expandType));
    ExceptionCallbackMgr::GetInstance().NotifyAll(exInfo);
}

void BaseThreadCqeMonitor::HandleChannelCqe()
{
    std::vector<DevCqEntry> entries = DevCqMonitorRegistry::GetInstance().GetAll();
    for (const auto &entry : entries) {
        if (entry.cqVa == 0 || entry.headAddr == 0 || entry.tailAddr == 0 || entry.cqeSize == 0) {
            continue;
        }

        uint32_t head = 0;
        uint32_t tail = 0;
        errno_t ret = memcpy_s(&head, sizeof(head), reinterpret_cast<void *>(entry.headAddr), sizeof(head));
        if (ret != EOK) {
            HCCL_ERROR("[BaseThreadCqeMonitor][HandleChannelCqe] read head fail, channel[0x%llx]",
                entry.channelHandle);
            continue;
        }
        ret = memcpy_s(&tail, sizeof(tail), reinterpret_cast<void *>(entry.tailAddr), sizeof(tail));
        if (ret != EOK) {
            HCCL_ERROR("[BaseThreadCqeMonitor][HandleChannelCqe] read tail fail, channel[0x%llx]",
                entry.channelHandle);
            continue;
        }

        if (head == tail) {
            continue;
        }

        uint32_t cqMask = entry.cqDepth - 1;
        uint64_t cqeAddr = entry.cqVa + static_cast<uint64_t>(head & cqMask) * entry.cqeSize;

        std::vector<uint8_t> cqeBuf(entry.cqeSize);
        ret = memcpy_s(cqeBuf.data(), cqeBuf.size(), reinterpret_cast<void *>(cqeAddr), entry.cqeSize);
        if (ret != EOK) {
            HCCL_ERROR("[BaseThreadCqeMonitor][HandleChannelCqe] read cqe fail, channel[0x%llx], "
                "cqeAddr[0x%llx]", entry.channelHandle, cqeAddr);
            continue;
        }

        uint32_t status = *reinterpret_cast<uint32_t *>(cqeBuf.data());
        if (status != 0) {
            ReportChannelException(entry, cqeBuf.data(), entry.cqeSize, status);
        }

        uint32_t newHead = (head + 1) & cqMask;
        ret = memcpy_s(reinterpret_cast<void *>(entry.headAddr), sizeof(newHead), &newHead, sizeof(newHead));
        if (ret != EOK) {
            HCCL_ERROR("[BaseThreadCqeMonitor][HandleChannelCqe] update head fail, channel[0x%llx]",
                entry.channelHandle);
        }
    }
}

}
