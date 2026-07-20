/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "coll_comm_aicpu_mgr.h"
#include "hcclCommOp.h"
#include "hcclCommDfxLite.h"
#include "profiling_handler_lite.h"
#include "aicpu_daemon_service.h"
#include "hcclCommTaskExceptionLite.h"
#include "aicpu_indop_env.h"
#include "ns_recovery/aicpu/ns_recovery_func_lite.h"
#include "kernel_entrance.h"

namespace {
thread_local CollCommAicpu *g_hcclComm = nullptr;
}

CollCommAicpuMgr& CollCommAicpuMgr::GetInstance()
{
    static CollCommAicpuMgr instance;
    return instance;
}

HcclResult CollCommAicpuMgr::InitComm(CommAicpuParam *commAicpuParam)
{
    CHK_PTR_NULL(commAicpuParam);

    CollCommAicpu *aicpuComm = nullptr;
    std::string group = commAicpuParam->hcomId;
    CHK_RET(AcquireComm(group, &aicpuComm));
    if (aicpuComm == nullptr) {
        HCCL_ERROR("[CollCommAicpuMgr][%s]aicpuComm is null group[%s]", __func__, group.c_str());
        return HCCL_E_PTR;
    }

    HcclResult ret = aicpuComm->InitAicpuIndOp(commAicpuParam);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[CollCommAicpuMgr][%s]errNo[0x%016llx] Failed to init independent op comm group[%s]", __func__,
        HCCL_ERROR_CODE(ret), group.c_str()), ret);

    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuMgr::AcquireComm(const std::string &group, CollCommAicpu **aicpuComm)
{
    ReadWriteLock rwlock(commMapMutex_);
    rwlock.writeLock();

    auto iter = commMap_.find(group);
    if (iter != commMap_.end()) {
        *aicpuComm = iter->second.get();
        HCCL_INFO("[%s]Reuse existing comm group [%s]", __func__, group.c_str());
        rwlock.writeUnlock();
        return HCCL_SUCCESS;
    }

    std::unique_ptr<CollCommAicpu> aicpuCommPtr;
    EXCEPTION_CATCH(aicpuCommPtr = std::make_unique<CollCommAicpu>(), return HCCL_E_PTR);

    *aicpuComm = aicpuCommPtr.get();
    commMap_.insert({group, std::move(aicpuCommPtr)});
    HCCL_RUN_INFO("[%s]Created new comm group [%s]", __func__, group.c_str());
    rwlock.writeUnlock();
    return HCCL_SUCCESS;
}

CollCommAicpu* CollCommAicpuMgr::GetCommByGroup(const std::string &group)
{
    HCCL_INFO("[CollCommAicpuMgr][%s]start, group[%s]", __func__, group.c_str());
    auto startTime = std::chrono::steady_clock::now();
    constexpr u32 pollIntervalUs = 10;
    constexpr u32 pollTimeoutMs = 10000;
    auto waitPollTimeOutMs = std::chrono::milliseconds(pollTimeoutMs);
    ReadWriteLock rwlock(commMapMutex_);

    while (true) {
        rwlock.readLock();
        auto iter = commMap_.find(group);
        if (iter == commMap_.end()) {
            HCCL_ERROR("[CollCommAicpuMgr] exist group size is [%u]", commMap_.size());
            auto curIter = commMap_.begin();
            int i = 0;
            while (curIter != commMap_.end()) {
                HCCL_ERROR("[CollCommAicpuMgr] exist group idx is [%d] key[%s]", i, curIter->first.c_str());
                curIter++;
            }
            rwlock.readUnlock();
            return nullptr;
        }
        if (iter->second->IsUsed()) {
            if ((std::chrono::steady_clock::now() - startTime) >= waitPollTimeOutMs) {
                HCCL_ERROR("[CollCommAicpuMgr][%s]poll timeout, comm group [%s] has been used", __func__, group.c_str());
                rwlock.readUnlock();
                return nullptr;
            }
            rwlock.readUnlock();
            usleep(pollIntervalUs);
            continue;
        }
        g_hcclComm = iter->second.get();
        iter->second->SetUsed(true);
        HCCL_INFO("[CollCommAicpuMgr][%s]success, group[%s]", __func__, group.c_str());
        rwlock.readUnlock();
        return iter->second.get();
    }
    return nullptr;
}

void CollCommAicpuMgr::ReleaseCommByGroup(const std::string &group)
{
    ReadWriteLock rwlock(commMapMutex_);
    rwlock.readLock();
    auto iter = commMap_.find(group);
    if (iter == commMap_.end()) {
        rwlock.readUnlock();
        return;
    }
    g_hcclComm = nullptr;
    iter->second->SetUsed(false);
    rwlock.readUnlock();
}

CollCommAicpu* CollCommAicpuMgr::GetComm(const std::string &group)
{
    if (group.empty()) {
        HCCL_ERROR("[CollCommAicpuMgr][%s] comm group is empty", __func__);
        return nullptr;
    }
    if (g_hcclComm == nullptr) {
        HCCL_ERROR("[CollCommAicpuMgr][%s] g_hcclComm is nullptr", __func__);
        return nullptr;
    }

    if (g_hcclComm->GetIdentifier() != group) {
        HCCL_ERROR("[CollCommAicpuMgr][%s] comm group[%s] is not current comm group", __func__, group.c_str());
        return nullptr;
    }
    return g_hcclComm;
}

ReadWriteLockBase& CollCommAicpuMgr::GetCommMutex()
{
    return commMapMutex_;
}

HcclResult CollCommAicpuMgr::GetCommAll(std::vector<std::pair<std::string, CollCommAicpu*>> &aicpuCommInfo)
{
    for (auto &kv : commMap_) {
        aicpuCommInfo.push_back({kv.first, kv.second.get()});
    }
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuMgr::DestroyCommByGroup(const std::string &group)
{
    ReadWriteLock rwlock(commMapMutex_);
    rwlock.writeLock();
    auto iter = commMap_.find(group);
    if (iter == commMap_.end()) {
        HCCL_ERROR("[CollCommAicpuMgr][%s]group[%s] is not exist", __func__, group.c_str());
        return HCCL_E_PARA;
    }

    CollCommAicpu* aicpuComm = iter->second.get();
    CHK_PTR_NULL(aicpuComm);
    aicpuComm->SetCommmStatus(HcclCommStatus::HCCL_COMM_STATUS_INVALID);

    if (iter->second->IsUsed()) {
        HCCL_RUN_WARNING("[CollCommAicpuMgr][%s]comm group [%s] has been used, skip erase", __func__, group.c_str());
        return HCCL_SUCCESS;
    }

    commMap_.erase(group);
    HCCL_RUN_INFO("[CollCommAicpuMgr][%s]Destroy comm group [%s] success.", __func__, group.c_str());
    rwlock.writeUnlock();
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuMgr::ChannelInit(HcclChannelUrmaRes *commParam)
{
    CHK_PTR_NULL(commParam);

    HCCL_INFO("[CollCommAicpuMgr][%s] commParam->channelList[%p], commParam->listNum[%u], commParam->uniqueIdAddr[%p], "
        "commParam->uniqueIdSize[%u]", __func__, commParam->channelList, commParam->listNum, commParam->uniqueIdAddr,
        commParam->uniqueIdSize);

    std::string group = commParam->hcomId;
    CollCommAicpu *aicpuComm = GetCommByGroup(group);
    CHK_PRT_RET(aicpuComm == nullptr, HCCL_ERROR("%s aicpuComm is null, group[%s]", __func__, group.c_str()), HCCL_E_PTR);

    ChannelAicpuMgr* channelMgr = aicpuComm->GetChannelMgr();
    CHK_PTR_NULL(channelMgr);
    HcclResult ret = channelMgr->AllocChannelResource(commParam);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[CollCommAicpuMgr][%s]errNo[0x%016llx] Failed to init channels group[%s]",
        HCCL_ERROR_CODE(ret), group.c_str()), ret);

    ReleaseCommByGroup(group);
    HCCL_INFO("[CollCommAicpuMgr][%s] aicpuTask End.", __func__);

    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuMgr::ChannelUpdate(HcclChannelUrmaRes *commParam)
{
    CHK_PTR_NULL(commParam);
    HCCL_INFO("[CollCommAicpuMgr][%s] commParam->channelList[%p], commParam->listNum[%u], commParam->uniqueIdAddr[%p], "
        "commParam->uniqueIdSize[%u]", __func__, commParam->channelList, commParam->listNum, commParam->uniqueIdAddr,
        commParam->uniqueIdSize);

    std::string group = commParam->hcomId;
    CollCommAicpu *aicpuComm = GetCommByGroup(group);
    CHK_PRT_RET(aicpuComm == nullptr, HCCL_ERROR("%s aicpuComm is null, group[%s]", __func__, group.c_str()), HCCL_E_PTR);

    ChannelAicpuMgr* channelMgr = aicpuComm->GetChannelMgr();
    CHK_PTR_NULL(channelMgr);
    HcclResult ret = channelMgr->Resume(commParam);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[CollCommAicpuMgr][%s]errNo[0x%016llx] Failed to update channels group[%s]",
        HCCL_ERROR_CODE(ret), group.c_str()), ret);

    aicpuComm->GetNsRecoveryLitePtr()->SetNeedClean(false);
    aicpuComm->SetErrorReported(false);
    aicpuComm->SetCommmStatus(HcclCommStatus::HCCL_COMM_STATUS_READY);

    ReleaseCommByGroup(group);
    HCCL_INFO("[CollCommAicpuMgr][%s] aicpuTask End.", __func__);

    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuMgr::ThreadInit(ThreadMgrAicpuParam *param)
{
    CHK_PTR_NULL(param);

    std::string group = param->hcomId;
    HCCL_INFO("[%s]group[%s]", __func__, group.c_str());
    CollCommAicpu *aicpuComm = GetCommByGroup(group);
    CHK_PRT_RET(aicpuComm == nullptr, HCCL_ERROR("%s aicpuComm is null, group[%s]", __func__, group.c_str()), HCCL_E_PTR);
    CommEngineResAicpuMgr* engineResMgr = aicpuComm->GetCommEngineResMgr();
    CHK_PTR_NULL(engineResMgr);
    HcclResult ret = engineResMgr->InitThreads(param);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[CollCommAicpuMgr][%s]errNo[0x%016llx] Failed to init threads group[%s]",
        HCCL_ERROR_CODE(ret), group.c_str()), ret);
    ReleaseCommByGroup(group);
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuMgr::NotifyInit(NotifyMgrAicpuParam *param)
{
    CHK_PTR_NULL(param);

    std::string group = param->hcomId;
    HCCL_INFO("[%s]group[%s]", __func__, group.c_str());
    CollCommAicpu *aicpuComm = GetCommByGroup(group);
    CHK_PRT_RET(aicpuComm == nullptr, HCCL_ERROR("%s aicpuComm is null, group[%s]", __func__, group.c_str()), HCCL_E_PTR);

    CommEngineResAicpuMgr* engineResMgr = aicpuComm->GetCommEngineResMgr();
    CHK_PTR_NULL(engineResMgr);
    HcclResult ret = HCCL_E_INTERNAL;
    if (param->freeFlag) {
        ret = engineResMgr->NotifyFree(param);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[CollCommAicpuMgr][%s]errNo[0x%016llx] Failed to free notifys group[%s]",
            __func__, HCCL_ERROR_CODE(ret), group.c_str()), ret);
    } else {
        ret = engineResMgr->NotifyAlloc(param);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[CollCommAicpuMgr][%s]errNo[0x%016llx] Failed to alloc notifys group[%s]",
            __func__, HCCL_ERROR_CODE(ret), group.c_str()), ret);
    }

    HCCL_INFO("[CollCommAicpuMgr][%s] comm identifier[%s], notify op[%u] success, num[%u]",
        __func__, group.c_str(), param->freeFlag, param->notifyNum);
    ReleaseCommByGroup(group);
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuMgr::DfxOpInfoInit(HcclDfxOpInfo *aicpuDfxInfo, const std::string& commTag)
{
    HCCL_INFO("[%s]group[%s], algTag[%s], profiling L0[%d], L1[%d]", __func__, commTag.c_str(), aicpuDfxInfo->algTag,
        Hccl::ProfilingHandlerLite::GetInstance().GetProfL0State(),
        Hccl::ProfilingHandlerLite::GetInstance().GetProfL1State());

    CHK_PRT_RET(g_hcclComm == nullptr, HCCL_ERROR("%s g_hcclComm is null, commTag[%s]", __func__, commTag.c_str()), HCCL_E_PTR);
    CollCommAicpu* collComm = g_hcclComm;

    std::shared_ptr<Hccl::DfxOpInfo> dfxOpInfoOnce = ConvertToDfxOpInfo(*aicpuDfxInfo);
    dfxOpInfoOnce->opIndex_ = collComm->UpdateIndex();
    dfxOpInfoOnce->comm_ = reinterpret_cast<void *>(collComm);
    dfxOpInfoOnce->isIndop_ = true;
    dfxOpInfoOnce->rankSize_ = collComm->GetTopoInfo().userRankSize;
    dfxOpInfoOnce->op_.myRank = static_cast<Hccl::RankId>(collComm->GetTopoInfo().userRank);

    HcclCommDfxLite* hcclCommDfxLite = collComm->GetHcclCommDfxLite();
    CHK_PTR_NULL(hcclCommDfxLite);
    CHK_RET(hcclCommDfxLite->SetCurrDfxOpInfo(dfxOpInfoOnce));
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuMgr::ProfilingReportDeviceOp()
{
    CHK_PTR_NULL(g_hcclComm);
    CollCommAicpu* collCommAicpu = g_hcclComm;
    HcclCommDfxLite* hcclCommDfxLite = collCommAicpu->GetHcclCommDfxLite();
    Hccl::MirrorTaskManagerLite* mirrorTaskMgrLite = hcclCommDfxLite->GetMirrorTaskManagerLite();
    auto currDfxOpInfo = mirrorTaskMgrLite->GetCurrDfxOpInfo();
    if (currDfxOpInfo == nullptr) {
        HCCL_WARNING("[%s] no op info registered , skip ProfilingReportDeviceOp.", __func__);
        return HCCL_SUCCESS;
    }

    CHK_RET(hcclCommDfxLite->ReportAllTasks());
    EXCEPTION_CATCH(Hccl::ProfilingHandlerLite::GetInstance().ReportHcclOpInfo(*currDfxOpInfo),
        return HCCL_E_INTERNAL);
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuMgr::UpdateTask(const std::string &group)
{
    CHK_PTR_NULL(g_hcclComm);
    CollCommAicpu* collCommAicpu = g_hcclComm;
    HcclCommDfxLite* hcclCommDfxLite = collCommAicpu->GetHcclCommDfxLite();
    CHK_RET(hcclCommDfxLite->UpdateProfStat());
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuMgr::ProcessPendingDestroys()
{
    ReadWriteLock rwlock(commMapMutex_);
    rwlock.readLock();

    std::vector<std::pair<std::string, CollCommAicpu*>> aicpuCommInfo;
    CHK_RET(GetCommAll(aicpuCommInfo));
    std::vector<std::string> destroyComm;

    for (auto &commInfo : aicpuCommInfo) {
        CollCommAicpu *aicpuComm = commInfo.second;
        CHK_PTR_NULL(aicpuComm);

        if (aicpuComm->GetCommmStatus() == HcclCommStatus::HCCL_COMM_STATUS_INVALID) {
            continue;
        }

        Hccl::KfcCommand cmd = Hccl::KfcCommand::NONE;
        CHK_RET(aicpuComm->BackGroundGetCmd(cmd));
        if (cmd != Hccl::KfcCommand::DESTROY_AICPU_COMM) {
            continue;
        }
        destroyComm.push_back(aicpuComm->GetIdentifier());
        CHK_RET(aicpuComm->BackGroundSetStatus(Hccl::KfcStatus::DESTROY_AICPU_COMM_DONE));

        {
            std::lock_guard<std::mutex> lock(g_taskExpDevMemMapMutex);
            auto it = g_taskExpDevMemMap.find(aicpuComm->GetIdentifier());
            if (it != g_taskExpDevMemMap.end()) {
                g_taskExpDevMemMap.erase(aicpuComm->GetIdentifier());
            }
        }

        HCCL_RUN_INFO("[%s]group[%s] Recv DESTROY_AICPU_COMM cmd and set DESTROY_AICPU_COMM_DONE",
            __func__, aicpuComm->GetIdentifier().c_str());
    }
    rwlock.readUnlock();

    for (std::string& groupName : destroyComm) {
        (void)(DestroyCommByGroup(groupName));
    }
    return HCCL_SUCCESS;
}

void CollCommAicpuMgr::DestroyFunc::Call()
{
    if (stopCall_ == true) {
        return;
    }

    HcclResult ret = CollCommAicpuMgr::GetInstance().ProcessPendingDestroys();
    if (ret != HCCL_SUCCESS) {
        stopCall_ = true;
        HCCL_ERROR("[%s]ProcessPendingDestroys fail, set stopCall_[%d] ret[%d]", __func__, stopCall_, ret);
    }
}

void CollCommAicpuMgr::SetOldA5Comm(const std::string &group, void *oldA5Comm)
{
    if (oldA5CommMap_.find(group) == oldA5CommMap_.end()) {
        oldA5CommMap_[group] = oldA5Comm;
    }
}

void CollCommAicpuMgr::InitBackGroundThread(u32 devId)
{
    static auto commandToBackGroud = Hccl::CommandToBackGroud::Default;
    static auto daemonServiceRun = [](void *info) {
        Hccl::AicpuDaemonService::GetInstance().ServiceRun(info);
    };
    static auto daemonServiceStop = [](void *info) {
        Hccl::AicpuDaemonService::GetInstance().ServiceStop(info);
    };

    hcomm::HcclCommTaskExceptionLite::GetInstance().Init(devId);
    Hccl::AicpuDaemonService::GetInstance().Register(&hcomm::HcclCommTaskExceptionLite::GetInstance());
    Hccl::AicpuDaemonService::GetInstance().Register(&destroyFunc_);
    Hccl::AicpuDaemonService::GetInstance().Register(&NsRecoveryFuncLite::GetInstance());

    if (Hccl::StartMC2MaintenanceThread != nullptr) {
        Hccl::StartMC2MaintenanceThread(daemonServiceRun, &commandToBackGroud, daemonServiceStop, &commandToBackGroud);
        HCCL_RUN_INFO("[%s]start BackGround thread success.", __func__);
    } else {
        HCCL_WARNING("[%s]StartMC2MaintenanceThread func is nullptr", __func__);
    }
}

void CollCommAicpuMgr::InitIndopEnv(CommAicpuParam *commAicpuParam)
{
    hcomm::SetTaskExceptionEnable(commAicpuParam->commConfig.taskExceptionEnable);
    HCCL_RUN_INFO("[%s]Env: taskExceptionEnable[%d], notifyWaitTimeout[%u]",
        __func__, commAicpuParam->commConfig.taskExceptionEnable, commAicpuParam->commConfig.notifyWaitTimeout);
}
