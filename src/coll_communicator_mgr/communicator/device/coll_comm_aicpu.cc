/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "coll_comm_aicpu.h"
#include "adapter_hal_pub.h"
#include "aicpu_ts_thread.h"
#include "dlhal_function_v2.h"
#include "profiling_command_handle_lite.h"
#include "aicpu_daemon_service.h"
#include "hcclCommTaskExceptionLite.h"
#include "coll_comm_aicpu_destroy_func.h"
#include "aicpu_indop_env.h"
#include "ns_recovery/aicpu/ns_recovery_func_lite.h"
#include "notify_manager.h"

CollCommAicpu::~CollCommAicpu()
{
    if (commEngineResAicpuMgr_ != nullptr) {
        ReadWriteLock rwLock(commEngineResAicpuMgr_->GetThreadMutex());
        rwLock.writeLock();
        for (auto& thread : commEngineResAicpuMgr_->GetAllThread()) {
            HcommThreadRegisterCheckExecStatus(reinterpret_cast<ThreadHandle>(thread.get()), nullptr);
        }
        rwLock.writeUnlock();
    }
    HCCL_RUN_INFO("[CollCommAicpu][%s]Group[%s] destroy success", __func__, identifier_.c_str());
}

HcclResult CollCommAicpu::InitManagers()
{
    // 初始化 CommEngineResAicpuMgr（管理 Thread + Notify）
    EXCEPTION_CATCH(commEngineResAicpuMgr_ = std::make_unique<CommEngineResAicpuMgr>(), return HCCL_E_PTR);
    CHK_RET(commEngineResAicpuMgr_->Init(dfx_.GetCallback(),
        [this](bool isTimeout) { return this->CheckIndOpExecStatus(isTimeout); }));

    // 初始化 ChannelAicpuMgr（管理 Channel/Transport）
    EXCEPTION_CATCH(channelAicpuMgr_ = std::make_unique<ChannelAicpuMgr>(), return HCCL_E_PTR);
    channelAicpuMgr_->SetDfxCallback(dfx_.GetCallback());
    channelAicpuMgr_->SetAddChannelRemoteRankIdCallback(
        [this](u64 handle, u32 remoteRankId) { dfx_.AddChannelRemoteRankId(handle, remoteRankId); });

    HCCL_INFO("[CollCommAicpu][%s] managers init success", __func__);
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpu::InitAicpuIndOp(CommAicpuParam *commAicpuParam)
{
    if (commStatus_ == HcclCommStatus::HCCL_COMM_STATUS_READY) {
        HCCL_RUN_INFO("[CollCommAicpu][%s]Group[%s] already initialized, skip reinit", __func__,
            identifier_.c_str());
        return HCCL_SUCCESS;
    }
    CHK_PTR_NULL(commAicpuParam);
    topoInfo_.deviceLogicId = commAicpuParam->deviceLogicId;
    topoInfo_.devicePhyId = commAicpuParam->devicePhyId;
    topoInfo_.deviceType = static_cast<DevType>(commAicpuParam->deviceType);
    identifier_ = std::string(commAicpuParam->hcomId);
    topoInfo_.userRankSize = commAicpuParam->userRankSize;
    topoInfo_.userRank = commAicpuParam->userRank;

    CHK_RET(hrtSetWorkModeAicpu(true));
    CHK_RET(hrtSetlocalDevice(topoInfo_.deviceLogicId));
    CHK_RET(hrtSetlocalDeviceType(topoInfo_.deviceType));
    CHK_RET(hrtDrvGetLocalDevIDByHostDevID(topoInfo_.devicePhyId, &devId_));
    CHK_RET(dfx_.Init(devId_, identifier_, topoInfo_.userRankSize));
    CHK_RET(RegisterProfCallBack());
    CHK_RET(InitHDCommunicate(commAicpuParam));

    EXCEPTION_CATCH(nsRecoveryLitePtr_ = std::make_shared<NsRecoveryLite>(), return HCCL_E_PTR);
    nsRecoveryLitePtr_->Init(kfcControlTransferH2D_, kfcStatusTransferD2H_);

    CHK_RET(Hccl::DlHalFunctionV2::GetInstance().DlHalFunctionInit());

    // 初始化资源管理器
    CHK_RET(InitManagers());

    commStatus_ = HcclCommStatus::HCCL_COMM_STATUS_READY;

    static std::once_flag initBackGround;
    std::call_once(initBackGround, [this]() { this->InitBackGroundThread();} );

    static std::once_flag initEnv;
    std::call_once(initEnv, [this, commAicpuParam]() { this->InitIndopEnv(commAicpuParam);} );
    HCCL_RUN_INFO("[%s]success, group[%s], deviceLogicId[%u], devicePhyId[%u], deviceType[%u], rankSize[%u] "\
        "userRank[%u], devId[%u]", __func__, identifier_.c_str(), topoInfo_.deviceLogicId, topoInfo_.devicePhyId,
        topoInfo_.deviceType, topoInfo_.userRankSize, topoInfo_.userRank, devId_);
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpu::InitHDCommunicate(CommAicpuParam *commAicpuParam)
{
    if (commAicpuParam->kfcControlTransferH2DParams.buffLen != 0 && kfcControlTransferH2D_ == nullptr) {
        EXCEPTION_CATCH((kfcControlTransferH2D_ = std::make_shared<hccl::HDCommunicate>()), return HCCL_E_PTR);
        CHK_SMART_PTR_NULL(kfcControlTransferH2D_);
        CHK_RET(kfcControlTransferH2D_->InitDevice(commAicpuParam->kfcControlTransferH2DParams));
    }
    if (commAicpuParam->kfcStatusTransferD2HParams.buffLen != 0 && kfcStatusTransferD2H_ == nullptr) {
        EXCEPTION_CATCH((kfcStatusTransferD2H_ = std::make_shared<hccl::HDCommunicate>()), return HCCL_E_PTR);
        CHK_SMART_PTR_NULL(kfcStatusTransferD2H_);
        CHK_RET(kfcStatusTransferD2H_->InitDevice(commAicpuParam->kfcStatusTransferD2HParams));
    }
    return HCCL_SUCCESS;
}

void CollCommAicpu::InitIndopEnv(CommAicpuParam *commAicpuParam)
{
    hcomm::SetTaskExceptionEnable(commAicpuParam->commConfig.taskExceptionEnable);
    HCCL_RUN_INFO("[%s]Env: taskExceptionEnable[%d], notifyWaitTimeout[%u]",
        __func__, commAicpuParam->commConfig.taskExceptionEnable, commAicpuParam->commConfig.notifyWaitTimeout);
}

void CollCommAicpu::SetCommmStatus(HcclCommStatus status)
{
    HCCL_INFO("[%s]group[%s], flag[%d]", __func__, identifier_.c_str(), static_cast<int>(status));
    commStatus_ = status;
}

HcclResult CollCommAicpu::InitThreads(ThreadMgrAicpuParam *param)
{
    CHK_PTR_NULL(commEngineResAicpuMgr_);
    return commEngineResAicpuMgr_->InitThreads(param);
}

const std::vector<std::shared_ptr<Thread>>& CollCommAicpu::GetAllThread()
{
    return commEngineResAicpuMgr_->GetAllThread();
}

ReadWriteLockBase& CollCommAicpu::GetThreadMutex()
{
    return commEngineResAicpuMgr_->GetThreadMutex();
}

HcclResult CollCommAicpu::AllocChannelResource(HcclChannelUrmaRes *commParam)
{
    HCCL_INFO("[CollCommAicpu][%s] deviceLogicId[%d], devicePhyId[%u], deviceType[%d], commParam->channelList[%p], "
              "commParam->listNum[%u], commParam->uniqueIdAddr[%p], commParam->uniqueIdSize[%u]",
              __func__, topoInfo_.deviceLogicId, topoInfo_.devicePhyId, topoInfo_.deviceType, commParam->channelList,
              commParam->listNum, commParam->uniqueIdAddr, commParam->uniqueIdSize);
    CHK_PTR_NULL(channelAicpuMgr_);
    return channelAicpuMgr_->AllocChannelResource(commParam);
}

HcclResult CollCommAicpu::Resume(HcclChannelUrmaRes *commParam)
{
    CHK_PTR_NULL(commParam);
    CHK_PTR_NULL(channelAicpuMgr_);
    CHK_RET(channelAicpuMgr_->Resume(commParam));
    nsRecoveryLitePtr_->SetNeedClean(false);

    SetErrorReported(false);
    commStatus_ = HcclCommStatus::HCCL_COMM_STATUS_READY;

    return HCCL_SUCCESS;
}

HcclResult CollCommAicpu::NotifyFree(NotifyMgrAicpuParam *param)
{
    CHK_PTR_NULL(commEngineResAicpuMgr_);
    return commEngineResAicpuMgr_->NotifyFree(param);
}

HcclResult CollCommAicpu::NotifyAlloc(NotifyMgrAicpuParam *param)
{
    CHK_PTR_NULL(commEngineResAicpuMgr_);
    return commEngineResAicpuMgr_->NotifyAlloc(param);
}

hccl::NsRecoveryLitePtr CollCommAicpu::GetNsRecoveryLitePtr()
{
    return nsRecoveryLitePtr_;
}

HcclResult CollCommAicpu::Clean()
{
    CHK_PTR_NULL(channelAicpuMgr_);
    CHK_RET(channelAicpuMgr_->Clean());
    HCCL_INFO("CollCommAicpu::Clean() finished");
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpu::CheckIndOpExecStatus(bool timeout)
{
    if (timeout) {
        HCCL_ERROR("[%s]comm[%s] op launch timeout, print taskException", __func__, identifier_.c_str());
        // 先打印本通信域的taskException，再打印其他通信域的taskException
        hcomm::HcclCommTaskExceptionLite::GetInstance().PrintCommTaskException(this);
        hcomm::HcclCommTaskExceptionLite::GetInstance().PrintAllCommTaskException();
        return HCCL_E_INTERNAL;
    } else if (commStatus_ == HCCL_COMM_STATUS_SUSPENDING) {
        HCCL_WARNING("[%s]comm[%s] commStatus[%d] is suspending", __func__, identifier_.c_str(), commStatus_);
        return HCCL_E_SUSPENDING;
    } else if (commStatus_ != HCCL_COMM_STATUS_READY) {
        HCCL_ERROR("[%s]comm[%s] commStatus[%d] is not ready, return fail", __func__, identifier_.c_str(), commStatus_);
        return HCCL_E_INTERNAL;
    }
    return HCCL_SUCCESS;
}

void CollCommAicpu::InitBackGroundThread()
{
    static auto commandToBackGroud = Hccl::CommandToBackGroud::Default;
    static auto daemonServiceRun = [](void *info) {
        Hccl::AicpuDaemonService::GetInstance().ServiceRun(info);
    };
    static auto daemonServiceStop = [](void *info) {
        Hccl::AicpuDaemonService::GetInstance().ServiceStop(info);
    };

    // 注册守护进程函数
    hcomm::HcclCommTaskExceptionLite::GetInstance().Init(devId_);
    Hccl::AicpuDaemonService::GetInstance().Register(&hcomm::HcclCommTaskExceptionLite::GetInstance());
    Hccl::AicpuDaemonService::GetInstance().Register(&hccl::CollCommAicpuDestroyFunc::GetInstance());
    Hccl::AicpuDaemonService::GetInstance().Register(&NsRecoveryFuncLite::GetInstance());

    // 启动背景线程
    if (Hccl::StartMC2MaintenanceThread != nullptr) {
        Hccl::StartMC2MaintenanceThread(daemonServiceRun, &commandToBackGroud, daemonServiceStop, &commandToBackGroud);
        HCCL_RUN_INFO("[%s]start BackGround thread success.", __func__);
    } else {
        HCCL_WARNING("[%s]StartMC2MaintenanceThread func is nullptr", __func__);
    }
}

HcclResult CollCommAicpu::BackGroundGetCmd(Hccl::KfcCommand &cmd)
{
    CHK_SMART_PTR_NULL(kfcControlTransferH2D_);
    HcclResult ret = kfcControlTransferH2D_->Get(0, sizeof(Hccl::KfcCommand), reinterpret_cast<uint8_t *>(&cmd));
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[%s]fail, group[%s]", __func__, identifier_.c_str()), ret);
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpu::BackGroundSetStatus(Hccl::KfcStatus state)
{
    Hccl::KfcExecStatus status;
    status.kfcStatus = state;
    HCCL_INFO("[%s]group[%s], state[%u]", __func__, identifier_.c_str(), state);
    HcclResult ret = kfcStatusTransferD2H_->Put(0, sizeof(status.kfcStatus), reinterpret_cast<uint8_t *>(&status));
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[%s]fail, group[%s]", __func__, identifier_.c_str()), ret);
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpu::SendErrorMessageReportToHost(Hccl::ErrorMessageReport& errMsgInfo)
{
    CHK_SMART_PTR_NULL(kfcStatusTransferD2H_);
    CHK_RET(kfcStatusTransferD2H_->Put(sizeof(Hccl::KfcStatus) + sizeof(Hccl::KfcErrType), sizeof(errMsgInfo),
        reinterpret_cast<uint8_t *>(&errMsgInfo)));
    return HCCL_SUCCESS;
}

HcclResult CollCommAicpu::RegisterProfCallBack()
{
    if (MsprofRegisterCallback != nullptr) {
        HCCL_INFO("RegisterProfCallBack not null");
        int32_t ret = MsprofRegisterCallback(AICPU, &Hccl::DeviceCommandHandle);
        CHK_PRT_RET((ret != 0), HCCL_ERROR("[%s] failed. ret = [%d]", __func__, ret), HCCL_E_PARA);
    } else {
        HCCL_INFO("RegisterProfCallBack is null");
    }
    return HCCL_SUCCESS;
}

u32 CollCommAicpu::UpdateIndex()
{
    return index_+=1;
}
