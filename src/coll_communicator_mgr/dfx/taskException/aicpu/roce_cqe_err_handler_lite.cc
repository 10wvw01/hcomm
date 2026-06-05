/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "roce_cqe_err_handler_lite.h"
#include "aicpu_indop_process.h"
#include "coll_comm_aicpu.h"
#include "coll_comm_aicpu_mgr.h"
#include "read_write_lock.h"
#include "kfc.h"
#include "log.h"

namespace hcomm {

RoceCqeErrHandlerLite &RoceCqeErrHandlerLite::GetInstance()
{
    static RoceCqeErrHandlerLite instance;
    return instance;
}

RoceCqeErrHandlerLite::RoceCqeErrHandlerLite()
{
}

RoceCqeErrHandlerLite::~RoceCqeErrHandlerLite()
{
    initFlag_ = false;
}

void RoceCqeErrHandlerLite::Init(u32 devId)
{
    if (initFlag_) {
        HCCL_DEBUG("[%s] already initialized", __func__);
        return;
    }
    initFlag_ = true;
    devId_ = devId;
    HCCL_INFO("[%s] success, devId_[%u]", __func__, devId_);
}

void RoceCqeErrHandlerLite::Call()
{
    if (stopCall_) {
        return;
    }

    HcclResult ret = HandleRoceCqeErr();
    if (ret != HCCL_SUCCESS) {
        stopCall_ = true;
        HCCL_ERROR("[%s] HandleRoceCqeErr fail, set stopCall_[%d]", __func__, stopCall_);
    }
}

HcclResult RoceCqeErrHandlerLite::HandleRoceCqeErr()
{
    ReadWriteLockBase &commAicpuMapMutex = AicpuIndopProcess::AicpuGetCommMutex();
    ReadWriteLock rwlock(commAicpuMapMutex);
    rwlock.readLock();

    std::vector<std::pair<std::string, CollCommAicpuMgr *>> aicpuCommInfo;
    HcclResult ret = AicpuIndopProcess::AicpuGetCommAll(aicpuCommInfo);
    if (ret != HCCL_SUCCESS) {
        rwlock.readUnlock();
        HCCL_ERROR("[%s] AicpuGetCommAll fail, ret[%d]", __func__, ret);
        return ret;
    }

    for (auto &commInfo : aicpuCommInfo) {
        CollCommAicpu *aicpuComm = commInfo.second->GetCollCommAicpu();
        if (aicpuComm == nullptr) {
            continue;
        }

        if (aicpuComm->GetCommmStatus() == HcclCommStatus::HCCL_COMM_STATUS_INVALID) {
            continue;
        }

        u32 localRank = aicpuComm->GetTopoInfo().userRank;
        const std::string &identifier = aicpuComm->GetIdentifier();
        hccl::HcclCommDfxLite *dfx = aicpuComm->GetHcclCommDfxLite();

        const auto &roceTransportMap = aicpuComm->GetRoceTransportMap();
        for (const auto &kv : roceTransportMap) {
            if (kv.second == nullptr) {
                continue;
            }

            // 通过 ChannelHandle 查 remoteRank
            u32 remoteRank = INVALID_UINT;
            if (dfx != nullptr) {
                dfx->GetChannelRemoteRankId(kv.first, remoteRank);
            }

            std::vector<RoceCqeErrInfo> errInfos;
            ret = kv.second->PollErrorCqe(errInfos);
            if (ret != HCCL_SUCCESS) {
                HCCL_ERROR("[%s] PollErrorCqe fail for group[%s], ret[%d]",
                    __func__, identifier.c_str(), ret);
                continue;
            }

            // 仅上报首错误，避免 kfcStatusTransferD2H_ 单槽被覆盖
            if (!errInfos.empty()) {
                ret = ReportErrorToHost(aicpuComm, errInfos[0], localRank, remoteRank);
                if (ret != HCCL_SUCCESS) {
                    HCCL_ERROR("[%s] ReportErrorToHost fail for group[%s]",
                        __func__, identifier.c_str());
                }
            }
        }
    }
    rwlock.readUnlock();
    return HCCL_SUCCESS;
}

HcclResult RoceCqeErrHandlerLite::ReportErrorToHost(CollCommAicpu *aicpuComm,
    const RoceCqeErrInfo &errInfo, u32 localRank, u32 remoteRank)
{
    if (aicpuComm == nullptr) {
        return HCCL_E_PARA;
    }

    if (errInfo.status == 0) {
        return HCCL_SUCCESS;
    }

    // 构造 RoceCqeErrReport 上报结构
    Hccl::RoceCqeErrReport report{};
    report.qpn            = errInfo.qpn;
    report.cqn            = errInfo.cqn;
    report.wrOpcode       = errInfo.wrOpcode;
    report.wcStatus       = errInfo.status;
    report.vendorErr      = errInfo.vendorErr;
    report.length         = errInfo.length;
    report.wcFlags        = errInfo.wcFlags;
    report.sl             = errInfo.sl;
    report.timestamp_sec  = static_cast<u64>(errInfo.time.tv_sec);
    report.timestamp_usec = static_cast<u64>(errInfo.time.tv_usec);
    report.localRank      = localRank;
    report.remoteRank     = remoteRank;

    const std::string &identifier = aicpuComm->GetIdentifier();
    CHK_SAFETY_FUNC_RET(memcpy_s(report.identifier, sizeof(report.identifier),
        identifier.c_str(), identifier.size()));

    HCCL_ERROR("[RoCE][CQE_ERR] group[%s], qpn[%u], cqn[%u], wcStatus[%u], wrOpcode[%u], "
        "vendorErr[%u], length[%u], wcFlags[%u], sl[%u], "
        "localRank[%u], remoteRank[%u], time[%lu.%06lu]",
        identifier.c_str(),
        report.qpn, report.cqn,
        report.wcStatus, report.wrOpcode,
        report.vendorErr, report.length, report.wcFlags,
        report.sl,
        report.localRank, report.remoteRank,
        report.timestamp_sec, report.timestamp_usec);

    // 通过 HDC D2H 通道上报到 Host 端
    HcclResult ret = aicpuComm->SendRoceCqeErrReportToHost(report);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[%s] SendRoceCqeErrReportToHost fail, group[%s], ret[%d]",
            __func__, identifier.c_str(), ret);
        return ret;
    }

    HCCL_RUN_INFO("[%s] RoCE CQE error reported, group[%s], qpn[%u], status[%u]",
        __func__, identifier.c_str(), errInfo.qpn, errInfo.status);
    return HCCL_SUCCESS;
}

} // namespace hcomm
