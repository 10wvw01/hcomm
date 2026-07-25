/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "coll_comm_aicpu_kernel_adpt.h"
#include "coll_comm_aicpu_mgr.h"
#include "coll_comm_aicpu.h"
#include "hcclCommDfxLite.h"
#include "hcclCommOp.h"
#include "profiling_handler_lite.h"
#include "ns_recovery/aicpu/ns_recovery_lite.h"

HcclResult CollCommAicpuChannelInit(HcclChannelUrmaRes *commParam)
{
    CHK_PTR_NULL(commParam);

    HCCL_INFO("[CollCommAicpuChannelInit] commParam->channelList[%p], commParam->listNum[%u], "
        "commParam->uniqueIdAddr[%p], commParam->uniqueIdSize[%u]", __func__, commParam->channelList,
        commParam->listNum, commParam->uniqueIdAddr, commParam->uniqueIdSize);

    std::string group = commParam->hcomId;
    CollCommAicpu *aicpuComm = CollCommAicpuMgr::GetInstance().GetCommByGroup(group);
    CHK_PRT_RET(aicpuComm == nullptr, HCCL_ERROR("%s aicpuComm is null, group[%s]", __func__, group.c_str()), HCCL_E_PTR);

    ChannelAicpuMgr* channelMgr = aicpuComm->GetChannelMgr();
    CHK_PTR_NULL(channelMgr);
    HcclResult ret = channelMgr->AllocChannelResource(commParam);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[CollCommAicpuChannelInit]errNo[0x%016llx] Failed to init channels group[%s]",
        HCCL_ERROR_CODE(ret), group.c_str()), ret);

    CollCommAicpuMgr::GetInstance().ReleaseCommByGroup(group);
    HCCL_INFO("[CollCommAicpuChannelInit] aicpuTask End.");

    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuChannelUpdate(HcclChannelUrmaRes *commParam)
{
    CHK_PTR_NULL(commParam);
    HCCL_INFO("[CollCommAicpuChannelUpdate] commParam->channelList[%p], commParam->listNum[%u], "
        "commParam->uniqueIdAddr[%p], commParam->uniqueIdSize[%u]", __func__, commParam->channelList,
        commParam->listNum, commParam->uniqueIdAddr, commParam->uniqueIdSize);

    std::string group = commParam->hcomId;
    CollCommAicpu *aicpuComm = CollCommAicpuMgr::GetInstance().GetCommByGroup(group);
    CHK_PRT_RET(aicpuComm == nullptr, HCCL_ERROR("%s aicpuComm is null, group[%s]", __func__, group.c_str()), HCCL_E_PTR);

    ChannelAicpuMgr* channelMgr = aicpuComm->GetChannelMgr();
    CHK_PTR_NULL(channelMgr);
    HcclResult ret = channelMgr->Resume(commParam);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[CollCommAicpuChannelUpdate]errNo[0x%016llx] Failed to update channels group[%s]",
        HCCL_ERROR_CODE(ret), group.c_str()), ret);

    aicpuComm->GetNsRecoveryLitePtr()->SetNeedClean(false);
    aicpuComm->SetErrorReported(false);
    aicpuComm->SetCommmStatus(HcclCommStatus::HCCL_COMM_STATUS_READY);

    CollCommAicpuMgr::GetInstance().ReleaseCommByGroup(group);
    HCCL_INFO("[CollCommAicpuChannelUpdate] aicpuTask End.");

    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuThreadInit(ThreadMgrAicpuParam *param)
{
    CHK_PTR_NULL(param);

    std::string group = param->hcomId;
    HCCL_INFO("[CollCommAicpuThreadInit]group[%s]", __func__, group.c_str());
    CollCommAicpu *aicpuComm = CollCommAicpuMgr::GetInstance().GetCommByGroup(group);
    CHK_PRT_RET(aicpuComm == nullptr, HCCL_ERROR("%s aicpuComm is null, group[%s]", __func__, group.c_str()), HCCL_E_PTR);
    CommEngineResAicpuMgr* engineResMgr = aicpuComm->GetCommEngineResMgr();
    CHK_PTR_NULL(engineResMgr);
    HcclResult ret = engineResMgr->InitThreads(param);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[CollCommAicpuThreadInit]errNo[0x%016llx] Failed to init threads group[%s]",
        HCCL_ERROR_CODE(ret), group.c_str()), ret);
    CollCommAicpuMgr::GetInstance().ReleaseCommByGroup(group);
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuNotifyInit(NotifyMgrAicpuParam *param)
{
    CHK_PTR_NULL(param);

    std::string group = param->hcomId;
    HCCL_INFO("[CollCommAicpuNotifyInit]group[%s]", __func__, group.c_str());
    CollCommAicpu *aicpuComm = CollCommAicpuMgr::GetInstance().GetCommByGroup(group);
    CHK_PRT_RET(aicpuComm == nullptr, HCCL_ERROR("%s aicpuComm is null, group[%s]", __func__, group.c_str()), HCCL_E_PTR);

    CommEngineResAicpuMgr* engineResMgr = aicpuComm->GetCommEngineResMgr();
    CHK_PTR_NULL(engineResMgr);
    HcclResult ret = HCCL_E_INTERNAL;
    if (param->freeFlag) {
        ret = engineResMgr->NotifyFree(param);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[CollCommAicpuNotifyInit]errNo[0x%016llx] Failed to free notifys group[%s]",
            __func__, HCCL_ERROR_CODE(ret), group.c_str()), ret);
    } else {
        ret = engineResMgr->NotifyAlloc(param);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[CollCommAicpuNotifyInit]errNo[0x%016llx] Failed to alloc notifys group[%s]",
            __func__, HCCL_ERROR_CODE(ret), group.c_str()), ret);
    }

    HCCL_INFO("[CollCommAicpuNotifyInit] comm identifier[%s], notify op[%u] success, num[%u]",
        __func__, group.c_str(), param->freeFlag, param->notifyNum);
    CollCommAicpuMgr::GetInstance().ReleaseCommByGroup(group);
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpuDfxOpInfoInit(HcclDfxOpInfo *aicpuDfxInfo, const std::string& commTag)
{
    HCCL_INFO("[CollCommAicpuDfxOpInfoInit]group[%s], algTag[%s], profiling L0[%d], L1[%d]", __func__,
        commTag.c_str(), aicpuDfxInfo->algTag,
        Hccl::ProfilingHandlerLite::GetInstance().GetProfL0State(),
        Hccl::ProfilingHandlerLite::GetInstance().GetProfL1State());

    CHK_PRT_RET(g_aicpuComm == nullptr,
        HCCL_ERROR("%s g_aicpuComm is null, commTag[%s]", __func__, commTag.c_str()), HCCL_E_PTR);
    CollCommAicpu* collComm = g_aicpuComm;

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

