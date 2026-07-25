/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "coll_comm.h"
#include "exception_handler.h"
#include "rank_graph_v2.h"
#include "coll_comm_mgr.h"
#include "kfc.h"
#include "dlhal_function.h"
#include "hcclCommTaskException.h"
#include "symmetric_memory/symmetric_memory.h"

#include <cstdint>
#include <exception>
#include "group_schedule_mgr.h"
#include "launch_aicpu.h"
#include "launch_device.h"

constexpr uint32_t MULTIPLE = 4;               // 用于A5判断TC是否为4的倍数
constexpr uint32_t TC_MAX = 255;               // TC的最大值（不区分芯片类型）
constexpr uint32_t SL_MAX = 7u;                // sl范围的最大值，sl即serviceLevel（不区分芯片类型）
constexpr uint32_t TC_DEFAULT = 0xFFFFFFFFu;   // TC的默认值（不区分芯片类型）
constexpr uint32_t SL_DEFAULT = 0xFFFFFFFFu;   // SL的默认值（不区分芯片类型）

namespace hccl {
void SymmetricMemoryDeleter::operator()(SymmetricMemory *ptr) const
{
    delete ptr;
}

CollComm::CollComm(void * comm, uint32_t rankId, const std::string &commName, const ManagerCallbacks& callbacks,
                   CollCommInitMode initMode)
    : comm_(comm), rankId_(rankId), commId_ (commName), callbacks_(callbacks), initMode_(initMode)
{
    groupScheduleMgr = std::make_shared<GroupScheduleMgr>();
}

CollComm::~CollComm()
{
    if (!IsFullMode()) { // SimpleMode是简化版collComm (A2/A3)，只初始化了myrank、rankgraph未初始化以下资源，不需要析构处理
        return;
    }

    // 释放A5算子重执行相关资源
    if (opRetryManager_ != nullptr) { // TODOAR1: 注销OpRetryManager (if any)
        // OpRetryManager::DeleteLinkInfoByIdentifier(deviceLogicId_, commId_);
        // opRetryManager_->UnRegisterOpRetryManager(commId_);
        opRetryManager_ = nullptr;
    }

    // 先注销TaskException，再销毁通信域资源，防止通信域资源销毁后rts回调TaskException
    hcomm::TaskExceptionHost* handler = hcomm::TaskExceptionHost::GetInstance(deviceLogicId_);
    if (handler != nullptr) {
        (void)handler->UnRegister(reinterpret_cast<u64>(this));
    }

    CHK_PRT(HcclBinaryUnLoad());
    
    // fullMode collComm正常析构，rankgraph_在fullMode下是自己new的，需要释放
    if (rankgraph_ != nullptr) {
        delete rankgraph_;
        rankgraph_ = nullptr;
    }
    CollCommMgr::GetInstance()->UnRegisteCollComm(this); 
    HCCL_INFO("[CollComm][~CollComm] collComm deinit");
    // dpu的兜底上报 - 异常退出时捕获异常避免二次崩溃
    if (hcclCommDfx_ != nullptr) {
        // 析构属于最终阶段，不再存储数据，直接上报
        DECTOR_TRY_CATCH("CollComm", hcclCommDfx_->ReportAllTasks(false));
    }
    (void)DestroyAicpuComm();
}

HcclResult CollComm::ValidateConfig(const HcclCommConfig *config)
{
    if (config == nullptr) {
        return HCCL_SUCCESS;
    }
    u32 tc = config->hcclRdmaTrafficClass;
    CHK_PRT_RET((tc != TC_DEFAULT) && (tc > TC_MAX || (tc % MULTIPLE != 0)),
        HCCL_ERROR("[InitCollComm]errNo[0x%016llx] invalid hcclRdmaTrafficClass[%u], must be 0xFFFFFFFF or in [0,255] "
            "and a multiple of 4",
            HCCL_ERROR_CODE(HCCL_E_PARA), tc),
        HCCL_E_PARA);
    CHK_RET(config_.SetConfigTrafficClass(tc));

    u32 sl = config->hcclRdmaServiceLevel;
    CHK_PRT_RET((sl != SL_DEFAULT) && (sl > SL_MAX),
        HCCL_ERROR("[InitCollComm]errNo[0x%016llx] invalid hcclRdmaServiceLevel[%u], must be 0xFFFFFFFF or in [0,7]",
            HCCL_ERROR_CODE(HCCL_E_PARA), sl),
        HCCL_E_PARA);
    CHK_RET(config_.SetConfigServiceLevel(sl));
    return HCCL_SUCCESS;
}

HcclResult CollComm::ApplyUserCommConfig(HcclCommConfig *config, uint32_t &opExpansionMode)
{
    if (!config) {
        return HCCL_SUCCESS;
    }

    opExpansionMode = config->hcclOpExpansionMode;
    u32 tc = config->hcclRdmaTrafficClass;
    CHK_PRT_RET((tc != TC_DEFAULT) && (tc > TC_MAX || (tc % MULTIPLE != 0)),
        HCCL_ERROR("[InitCollComm]errNo[0x%016llx] invalid hcclRdmaTrafficClass[%u], must be 0xFFFFFFFF or in [0,255] and a multiple of 4",
            HCCL_ERROR_CODE(HCCL_E_PARA), tc),
        HCCL_E_PARA);
    CHK_RET(config_.SetConfigTrafficClass(tc));

    u32 sl = config->hcclRdmaServiceLevel;
    CHK_PRT_RET((sl != SL_DEFAULT) && (sl > SL_MAX),
        HCCL_ERROR("[InitCollComm]errNo[0x%016llx] invalid hcclRdmaServiceLevel[%u], must be 0xFFFFFFFF or in [0,7]",
            HCCL_ERROR_CODE(HCCL_E_PARA), sl),
        HCCL_E_PARA);
    CHK_RET(config_.SetConfigServiceLevel(sl));

    u32 qos = config->hcclQos;
    CHK_PRT_RET((qos != 0xFFFFFFFFu) && (qos > 7u),
        HCCL_ERROR("[InitCollComm]errNo[0x%016llx] invalid hcclQos[%u], must be 0xFFFFFFFF or in [0,7]",
            HCCL_ERROR_CODE(HCCL_E_PARA), qos),
        HCCL_E_PARA);
    CHK_RET(config_.SetConfigHcclQos(qos));
    return HCCL_SUCCESS;
}

HcclResult CollComm::Init(void * rankGraph, aclrtBinHandle binHandle, HcclMem cclBuffer, HcclCommConfig *config)
{
    if (IsFullMode()) { // A5和下一代
        return InitFullMode(rankGraph, binHandle, cclBuffer, config);
    } else { // A2/A3使用简化版CollComm
        return InitSimpleMode(rankGraph, binHandle, cclBuffer, config);
    }
}

HcclResult CollComm::InitSimpleMode(void* rankGraph, aclrtBinHandle binHandle, HcclMem cclBuffer, HcclCommConfig* config)
{
    CHK_PTR_NULL(rankGraph);

    EXCEPTION_HANDLE_BEGIN

    CHK_RET(DlHalFunction::GetInstance().DlHalFunctionInit());

    // SimpleMode: A2/A3的RankGraph是保存在hccl::Communicator中的静态对象裸指针，CollComm不负责释放
    rankgraph_ = static_cast<RankGraph*>(rankGraph);

    uint32_t rankNum = 0;
    CHK_PTR_NULL(rankgraph_);
    CHK_RET(rankgraph_->GetRankSize(&rankNum));

    EXCEPTION_CATCH(
        myRank_ = std::make_shared<MyRank>(binHandle, rankId_, config_, callbacks_, rankgraph_, rankIpPortMap_),
        return HCCL_E_PTR);

    uint32_t opExpansionMode = (config != nullptr) ? config->hcclOpExpansionMode : 0;
    CHK_RET(ValidateConfig(config));
    CHK_RET(myRank_->Init(cclBuffer, opExpansionMode, rankNum));

    commStatus_ = HcclCommStatus::HCCL_COMM_STATUS_READY;

    EXCEPTION_HANDLE_END
    return HCCL_SUCCESS;
}

HcclResult CollComm::InitFullMode(void* rankGraph, aclrtBinHandle binHandle, HcclMem cclBuffer, HcclCommConfig* config)
{
    CHK_PTR_NULL(rankGraph);

    EXCEPTION_HANDLE_BEGIN

    CHK_RET(DlHalFunction::GetInstance().DlHalFunctionInit());
    rankgraph_ = new (std::nothrow) RankGraphV2(rankGraph);
    uint32_t rankNum = 0;
    CHK_PTR_NULL(rankgraph_);
    CHK_RET(rankgraph_->GetRankSize(&rankNum));
    CHK_RET(GetRankIpPortMap());

    u32 threadNum = 0xffffffff;
    u32 notifyNumPerThread = 0xffffffff;
    if (!commEngineResMgr_) {
        EXCEPTION_CATCH(commEngineResMgr_ = std::make_unique<CommEngineResMgr>(),
            return HCCL_E_PTR);
        CHK_PRT(commEngineResMgr_->Init(threadNum, notifyNumPerThread, commId_, binHandle, callbacks_));
    }

    if (!contextMgr_) {
        EXCEPTION_CATCH(contextMgr_ = std::make_unique<ContextManager>(), return HCCL_E_PTR);
    }

    uint32_t opExpansionMode = 0;
    CHK_RET(ApplyUserCommConfig(config, opExpansionMode));

    EXCEPTION_CATCH(
        myRank_ = std::make_shared<MyRank>(binHandle, rankId_, config_, callbacks_, rankgraph_, rankIpPortMap_),
        return HCCL_E_PTR);
    CHK_RET(myRank_->Init(cclBuffer, opExpansionMode, rankNum));
    CHK_RET(hrtGetDevice(&deviceLogicId_));
    CHK_RET(InitSymmetricMemory(config));

    CHK_RET(InitHDCommunicate());

 	if (!hcclCommDfx_) {
        EXCEPTION_CATCH(hcclCommDfx_ = std::make_unique<HcclCommDfx>(), return HCCL_E_PTR);
 	}
 	CHK_RET(hcclCommDfx_->Init(deviceLogicId_, commId_, rankId_));
    CHK_RET(InitTaskExceptionHandler());

    CHK_RET(InitKfcAndRegisterCollComm());

    // 初始化A5重执行相关
    CHK_RET(InitOpRetry());

    EXCEPTION_HANDLE_END
    return HCCL_SUCCESS;
}

HcclResult CollComm::InitSymmetricMemory(const HcclCommConfig *config)
{
    (void)config;
    uint32_t rankSize = GetRankSize();
    HCCL_RUN_INFO("[CollComm][InitSymmetricMemory] commId[%s], rank[%u], rankSize[%u].",
        commId_.c_str(), rankId_, rankSize);

    EXCEPTION_CATCH(symmetricMemory_.reset(new SymmetricMemory(rankId_, rankSize, 0, SymmetricMemoryMode::URMA)),
        return HCCL_E_PTR);
    CHK_SMART_PTR_NULL(symmetricMemory_);
    return HCCL_SUCCESS;
}

HcclResult CollComm::RegisterSymmetricMemoryResource(void* ptr, size_t size, SymmetricMemoryResource &resource)
{
    CHK_PTR_NULL(ptr);
    CHK_PRT_RET(size == 0,
        HCCL_ERROR("[CollComm][RegisterSymmetricMemoryResource] invalid symmetric memory size 0."), HCCL_E_PARA);
    CHK_SMART_PTR_NULL(myRank_);

    CommMems* commMems = myRank_->GetCommMems();
    CHK_PTR_NULL(commMems);

    CommMem commMem{};
    commMem.type = COMM_MEM_TYPE_DEVICE;
    commMem.addr = ptr;
    commMem.size = static_cast<uint64_t>(size);
    resource.memTag = std::string(HCCL_SYMMETRIC_MEMORY_TAG_PREFIX) + commId_ + "_addr_" +
        std::to_string(reinterpret_cast<uintptr_t>(ptr)) + "_size_" + std::to_string(size);
    HcclResult ret = commMems->CommRegMem(resource.memTag, commMem, &resource.memHandle);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[CollComm][RegisterSymmetricMemoryResource] CommRegMem failed, tag[%s], ptr[%p], "
            "size[%zu], ret[%d].", resource.memTag.c_str(), ptr, size, ret), ret);

    HCCL_RUN_INFO("[CollComm][RegisterSymmetricMemoryResource] register symmetric memory success, group[%s], "
        "tag[%s], ptr[%p], size[%zu], memHandle[%p].", commId_.c_str(), resource.memTag.c_str(), ptr, size,
        resource.memHandle);
    return HCCL_SUCCESS;
}

void CollComm::UnregisterSymmetricMemoryResource(const SymmetricMemoryResource &resource)
{
    if (resource.memHandle == nullptr || resource.memTag.empty()) {
        HCCL_WARNING("[CollComm][UnregisterSymmetricMemoryResource] invalid resource, tag[%s], memHandle[%p].",
            resource.memTag.c_str(), resource.memHandle);
        return;
    }
    if (myRank_ == nullptr) {
        HCCL_WARNING("[CollComm][UnregisterSymmetricMemoryResource] myRank is null, skip CommUnregMem, "
            "tag[%s], memHandle[%p].", resource.memTag.c_str(), resource.memHandle);
        return;
    }
    CommMems* commMems = myRank_->GetCommMems();
    if (commMems == nullptr) {
        HCCL_WARNING("[CollComm][UnregisterSymmetricMemoryResource] commMems is null, skip CommUnregMem, "
            "tag[%s], memHandle[%p].", resource.memTag.c_str(), resource.memHandle);
        return;
    }
    HcclResult ret = commMems->CommUnregMem(resource.memTag, resource.memHandle);
    if (ret != HCCL_SUCCESS) {
        HCCL_WARNING("[CollComm][UnregisterSymmetricMemoryResource] CommUnregMem failed, tag[%s], "
            "memHandle[%p], ret[%d].", resource.memTag.c_str(), resource.memHandle, ret);
        return;
    }
    HCCL_INFO("[CollComm][UnregisterSymmetricMemoryResource] unregister symmetric memory success, "
        "tag[%s], memHandle[%p].", resource.memTag.c_str(), resource.memHandle);
}

HcclResult CollComm::RegisterWindow(void* ptr, size_t size, HcclCommSymWindow *winHandle)
{
    CHK_SMART_PTR_NULL(symmetricMemory_);
    return symmetricMemory_->RegisterUrmaSymmetricMem(ptr, size, winHandle);
}

HcclResult CollComm::DeregisterWindow(HcclCommSymWindow winHandle)
{
    CHK_SMART_PTR_NULL(symmetricMemory_);
    SymmetricMemoryResource resource;
    HcclResult getResourceRet = symmetricMemory_->GetRegisteredMemoryResource(winHandle, resource);
    CHK_PRT_RET(getResourceRet != HCCL_SUCCESS && getResourceRet != HCCL_E_NOT_FOUND,
        HCCL_ERROR("[CollComm][DeregisterWindow] get registered symmetric memory resource failed, "
            "winHandle[%p], ret[%d].", winHandle, getResourceRet), getResourceRet);

    HcclResult ret = symmetricMemory_->DeregisterUrmaSymmetricMem(winHandle);
    if (ret == HCCL_SUCCESS && getResourceRet == HCCL_SUCCESS) {
        UnregisterSymmetricMemoryResource(resource);
    }
    return ret;
}

HcclResult CollComm::GetCommSymWin(void* ptr, size_t size, HcclCommSymWindow *winHandle, size_t *offset)
{
    CHK_SMART_PTR_NULL(symmetricMemory_);
    return symmetricMemory_->FindUrmaSymmetricWindow(ptr, size, winHandle, reinterpret_cast<u64*>(offset));
}

HcclResult CollComm::RegisterPendingSymmetricMemHandles(std::vector<HcclMemHandle> &memHandles)
{
    memHandles.clear();
    if (symmetricMemory_ == nullptr) {
        return HCCL_SUCCESS;
    }

    std::vector<SymmetricMemoryRegisterInfo> registerInfos;
    // HcclCommSymWinRegister只记录窗口，真正CommRegMem延迟到ChannelAcquire阶段执行。
    CHK_RET(symmetricMemory_->GetPendingRegisterInfos(registerInfos));
    if (registerInfos.empty()) {
        return HCCL_SUCCESS;
    }

    std::vector<std::pair<void*, SymmetricMemoryResource>> registeredResources;
    for (const SymmetricMemoryRegisterInfo &registerInfo : registerInfos) {
        SymmetricMemoryResource resource;
        HcclResult ret = RegisterSymmetricMemoryResource(registerInfo.userVa, registerInfo.userSize, resource);
        if (ret != HCCL_SUCCESS) {
            HCCL_ERROR("[CollComm][RegisterPendingSymmetricMemHandles] register symmetric memory failed, "
                "win[%p], userVa[%p], size[%zu], ret[%d].", registerInfo.devWin, registerInfo.userVa,
                registerInfo.userSize, ret);
            for (const auto &registeredResource : registeredResources) {
                symmetricMemory_->RemoveRegisteredMemoryResource(registeredResource.first);
                UnregisterSymmetricMemoryResource(registeredResource.second);
            }
            return ret;
        }

        ret = symmetricMemory_->SetRegisteredMemoryResource(registerInfo.devWin, resource);
        if (ret != HCCL_SUCCESS) {
            HCCL_ERROR("[CollComm][RegisterPendingSymmetricMemHandles] save symmetric memory resource failed, "
                "win[%p], userVa[%p], size[%zu], ret[%d].", registerInfo.devWin, registerInfo.userVa,
                registerInfo.userSize, ret);
            UnregisterSymmetricMemoryResource(resource);
            for (const auto &registeredResource : registeredResources) {
                symmetricMemory_->RemoveRegisteredMemoryResource(registeredResource.first);
                UnregisterSymmetricMemoryResource(registeredResource.second);
            }
            return ret;
        }
        registeredResources.emplace_back(registerInfo.devWin, resource);
        // 仅返回本次新注册的memHandle，避免普通URMA重复携带历史对称内存句柄。
        memHandles.emplace_back(static_cast<HcclMemHandle>(resource.memHandle));
    }

    return HCCL_SUCCESS;
}

HcclResult CollComm::UpdateSymmetricRemoteMem(uint32_t remoteRank, const CommMem *remoteMems, char **memTags,
    uint32_t memNum)
{
    if (symmetricMemory_ == nullptr) {
        return HCCL_SUCCESS;
    }
    return symmetricMemory_->UpdateRemoteMem(remoteRank, remoteMems, memTags, memNum);
}

HcclResult CollComm::InitKfcAndRegisterCollComm()
{
    myRank_->SetKfcControlTransfer(kfcControlTransferH2D_, kfcStatusTransferD2H_);
    CollCommMgr::GetInstance()->RegisteCollComm(this); 
    commStatus_ = HcclCommStatus::HCCL_COMM_STATUS_READY;
    return HCCL_SUCCESS;
}

HcclResult CollComm::DestroyAicpuComm()
{
    CHK_PTR_NULL(callbacks_.getAicpuCommState);
    if (callbacks_.getAicpuCommState()) {
        CHK_SMART_PTR_NULL(kfcControlTransferH2D_);
        CHK_SMART_PTR_NULL(kfcStatusTransferD2H_);

        Hccl::KfcCommand opCmd = Hccl::KfcCommand::DESTROY_AICPU_COMM;
        CHK_RET(kfcControlTransferH2D_->Put(0, sizeof(Hccl::KfcCommand), reinterpret_cast<uint8_t *>(&opCmd)));
        HCCL_RUN_INFO("[%s]group[%s] send Hccl::KfcCommand[%d] success", __func__, commId_.c_str(), opCmd);

        Hccl::KfcExecStatus opInfo;
        constexpr u32 WAIT_CMD_TIMEOUT = 10 * 1000; // 最大等待10秒
        auto timeout = std::chrono::milliseconds(WAIT_CMD_TIMEOUT);
        auto startTime = std::chrono::steady_clock::now();

        while (true) {
            CHK_RET(kfcStatusTransferD2H_->Get(0, sizeof(Hccl::KfcExecStatus), reinterpret_cast<uint8_t *>(&opInfo)));
            if (opInfo.kfcStatus == Hccl::KfcStatus::DESTROY_AICPU_COMM_DONE) {
                HCCL_RUN_INFO("[%s]get Hccl::KfcStatus[%d] success", __func__, opInfo.kfcStatus);
                return HCCL_SUCCESS;
            } else if ((std::chrono::steady_clock::now() - startTime) >= timeout) {
                HCCL_ERROR("[%s]timeout, maxTime[%u ms] and get the opExecStatus is [%u].",
                    __func__, WAIT_CMD_TIMEOUT, opInfo.kfcStatus);
                return HCCL_E_TIMEOUT;
            }
            usleep(TEN_MILLISECOND_OF_USLEEP);
        }
    }
    return HCCL_SUCCESS;
}

uint32_t CollComm::GetMyRankId() const
{
    return rankId_;
}

HcclResult CollComm::GetParentRankId(u32& parentRankId) const
{
    Hccl::HcclCommunicator* comV2 = static_cast<Hccl::HcclCommunicator*>(comm_);
    CHK_PTR_NULL(comV2);
    parentRankId = comV2->GetRankInParentComm();
    return HCCL_SUCCESS;
}

HcclResult CollComm::InitHDCommunicate()
{
    // 初始化aicpu进程 host-device 共享内存
    EXCEPTION_CATCH((kfcControlTransferH2D_ = 
        std::make_shared<hccl::HDCommunicate>(deviceLogicId_, HCCL_HDC_TYPE_H2D, sizeof(Hccl::KfcCommand))),
        return HCCL_E_PTR);
    CHK_RET(kfcControlTransferH2D_->InitHost());

    EXCEPTION_CATCH((kfcStatusTransferD2H_ = 
        std::make_shared<hccl::HDCommunicate>(deviceLogicId_, HCCL_HDC_TYPE_D2H, sizeof(Hccl::KfcExecStatus))),
        return HCCL_E_PTR);
    CHK_RET(kfcStatusTransferD2H_->InitHost());

    // 初始化aicpu进程重执行专用 host-device 共享内存
    EXCEPTION_CATCH((opRetryControlTransferH2D_ =
        std::make_shared<hccl::HDCommunicate>(deviceLogicId_, HCCL_HDC_TYPE_H2D, sizeof(Hccl::KfcCommand))),
        return HCCL_E_PTR);
    CHK_RET(opRetryControlTransferH2D_->InitHost());

    EXCEPTION_CATCH((opRetryStatusTransferD2H_ =
        std::make_shared<hccl::HDCommunicate>(deviceLogicId_, HCCL_HDC_TYPE_D2H, sizeof(Hccl::KfcExecStatus))),
        return HCCL_E_PTR);
    CHK_RET(opRetryStatusTransferD2H_->InitHost());

    return HCCL_SUCCESS;
}

HcclResult CollComm::GetHDCommunicate(
    HDCommunicateParams &kfcControlTransferH2DParams, HDCommunicateParams &kfcStatusTransferD2HParams,
    HDCommunicateParams &opRetryControlTransferH2DParams, HDCommunicateParams &opRetryStatusTransferD2HParams)
{
    CHK_SMART_PTR_NULL(kfcControlTransferH2D_);
    CHK_SMART_PTR_NULL(kfcStatusTransferD2H_);
    CHK_SMART_PTR_NULL(opRetryControlTransferH2D_);
    CHK_SMART_PTR_NULL(opRetryStatusTransferD2H_);
    kfcControlTransferH2DParams = kfcControlTransferH2D_->GetCommunicateParams();
    kfcStatusTransferD2HParams = kfcStatusTransferD2H_->GetCommunicateParams();
    opRetryControlTransferH2DParams = opRetryControlTransferH2D_->GetCommunicateParams();
    opRetryStatusTransferD2HParams = opRetryStatusTransferD2H_->GetCommunicateParams();
    HCCL_INFO("%s success, group[%s]", __func__, commId_.c_str());
    return HCCL_SUCCESS;
}

HcclCommStatus CollComm::GetCommStatus() const
{
    return commStatus_;
}

HcclResult CollComm::Suspend()
{
    HCCL_RUN_INFO("[CollComm][Suspend] commId[%s] start to suspend.", commId_.c_str());
    if (commStatus_ == HcclCommStatus::HCCL_COMM_STATUS_SUSPENDING) {
        HCCL_WARNING("[CollComm][Suspend] The current communication has been suspended, no need to suspend again.");
        return HcclResult::HCCL_SUCCESS;
    }

    CHK_SMART_PTR_NULL(myRank_);

    commStatus_ = HcclCommStatus::HCCL_COMM_STATUS_SUSPENDING;

    return myRank_->StopLaunch();
}

HcclResult CollComm::Clean()
{
    HCCL_RUN_INFO("[CollComm][Clean] commId[%s] start to clean.", commId_.c_str());
    if (commStatus_ != HcclCommStatus::HCCL_COMM_STATUS_SUSPENDING) {
        HCCL_ERROR("[CollComm][Clean] The current communication is not suspended, cannot clean, status is [%u]", 
            static_cast<uint32_t>(commStatus_));
        return HcclResult::HCCL_E_NOT_SUPPORT;
    }
    if (isCleaned_) {
        HCCL_WARNING("[CollComm][Clean] The current communication has been cleaned, no need to clean again.");
        return HcclResult::HCCL_SUCCESS;
    }

    CHK_SMART_PTR_NULL(myRank_);

    isCleaned_ = true;

    // 先清理Host
    return myRank_->Clean();
}

HcclResult CollComm::Resume()
{
    if (commStatus_ == HcclCommStatus::HCCL_COMM_STATUS_INVALID) {
        HCCL_ERROR("[CollComm][Resume] Comm has been error, can not resume now!");
        return HcclResult::HCCL_E_INTERNAL;
    }
    if (commStatus_ != HcclCommStatus::HCCL_COMM_STATUS_SUSPENDING) {
        HCCL_WARNING("[CollComm][Resume] The current communication is normal, no need to resume, status is [%u]",
            static_cast<uint32_t>(commStatus_));
        return HcclResult::HCCL_SUCCESS;
    }
    
    HCCL_INFO("[CollComm][Resume] start to Resume.");
    CHK_SMART_PTR_NULL(myRank_);
    auto ret = myRank_->Resume();
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[CollComm][Resume] %s failed, ret = 0x%016llx", __func__, HCCL_ERROR_CODE(ret));
        return ret;
    }

    commStatus_ = HcclCommStatus::HCCL_COMM_STATUS_READY;
    isCleaned_ = false;
    HCCL_INFO("[CollComm][Resume] commId[%s] resume success.", commId_.c_str());
    return HcclResult::HCCL_SUCCESS;
}

HcclResult CollComm::InitTaskExceptionHandler()
{
    hcomm::TaskExceptionHost* handler = hcomm::TaskExceptionHost::GetInstance(deviceLogicId_);
    CHK_PTR_NULL(handler);
    CHK_RET(handler->Register(reinterpret_cast<u64>(this)));
    return HCCL_SUCCESS;
}

Hccl::ErrorMessageReport CollComm::GetAicpuTaskException()
{
    Hccl::ErrorMessageReport errorMessage;
    CHK_PRT_RET(kfcStatusTransferD2H_ == nullptr, HCCL_ERROR("[%s]fail, d2h is nullptr", __func__), errorMessage);
    
    HcclResult ret = kfcStatusTransferD2H_->Get(sizeof(Hccl::KfcStatus) + sizeof(Hccl::KfcErrType),
       sizeof(errorMessage),reinterpret_cast<uint8_t *>(&errorMessage));
   
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[%s]fail, group [%s], ret[%u]", __func__, commId_.c_str() ,ret), errorMessage);
    HCCL_INFO("[%s]group[%s] success", __func__, commId_.c_str());
   return errorMessage;
}

uint32_t CollComm::UpdateIndex()
{
    return index_ += 1;
}

HcclResult CollComm::GetRankIpPortMap()
{
    Hccl::HcclCommunicator* commV2 = static_cast<Hccl::HcclCommunicator*>(comm_);
    CHK_PTR_NULL(commV2);
    CHK_RET(commV2->GetRankIpPortMap(rankIpPortMap_));
    CHK_PTR_NULL(rankIpPortMap_);
    // rankIpPortMap_ 在单卡多进程场景下，用于保证端口不冲突
    // 该映射表记录了：Rank ID -> (IP地址 -> 已占用的端口号)
    return HCCL_SUCCESS;
}

HcclResult CollComm::GetHcclBinHandle(aclrtBinHandle &binHcclHandle)
{
    std::lock_guard<std::mutex> lock(binHcclmutex_);
    HCCL_DEBUG("[%s] GetHcclBinHandle", __func__);
    if (binHcclHandle_ == nullptr) {
        std::string hcclJsonPath;
        CHK_RET(GetKernelFilePath(hcclJsonPath));
        hcclJsonPath += "libscatter_aicpu_kernel.json";
        HcclResult ret
            = LoadBinaryFromFile(hcclJsonPath.c_str(), ACL_RT_BINARY_LOAD_OPT_CPU_KERNEL_MODE, 0, binHcclHandle_);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s]errNo[0x%016llx]load aicpu file fail, path[%s] optionType[%u] cpuKernelMode[%u].", __func__,
                ret, hcclJsonPath.c_str(), ACL_RT_BINARY_LOAD_OPT_CPU_KERNEL_MODE, 0),
            ret);

        HCCL_INFO("[%s]load aicpu file success, path[%s] optionType[%u] cpuKernelMode[%u].", __func__,
            hcclJsonPath.c_str(), ACL_RT_BINARY_LOAD_OPT_CPU_KERNEL_MODE, 0);
    }
    binHcclHandle = binHcclHandle_;
    return HCCL_SUCCESS;
}

HcclResult CollComm::UpdateOpRetryThreadRes(std::vector<std::shared_ptr<Thread>> &newThreads)
{
    if (retryEnable_) {
        CHK_PTR_NULL(opRetryThreadResPtr_);
        const uint32_t oldSize = opRetryThreadResPtr_->size();
        opRetryThreadResPtr_->insert(newThreads.begin(), newThreads.end());
        HCCL_INFO("[CollComm][UpdateOpRetryThreadRes] oldSize[%u], newSize[%u]", oldSize, opRetryThreadResPtr_->size());
    }

    return HCCL_SUCCESS;
}

HcclResult CollComm::HcclBinaryUnLoad()
{
    std::lock_guard<std::mutex> lock(binHcclmutex_);
    if (binHcclHandle_ == nullptr) {
        HCCL_RUN_WARNING("[%s] binHcclHandle is nullptr", __func__);
        return HCCL_SUCCESS;
    }

    HCCL_DEBUG("[%s]aclrtBinaryUnLoad binHcclHandle", __func__);
    aclError ret = aclrtBinaryUnLoad(binHcclHandle_);
    binHcclHandle_ = nullptr;
    if (ret != 0) {
        HCCL_RUN_WARNING("[%s]aclrtBinaryUnLoad failed, aclRet[%d]", __func__, ret);
        return HCCL_E_INTERNAL;
    }
    return HCCL_SUCCESS;
}

HcclResult CollComm::InitOpRetry()
{
    // 从commV2中加载commConnections
    Hccl::HcclCommunicator* commV2 = static_cast<Hccl::HcclCommunicator*>(comm_);
    CHK_PTR_NULL(commV2);
    hcomm::CollCommConnections commConnections;
    CHK_RET(commV2->GetCommConnections(commConnections));

    // 从commV2中加载retryEnable字符串
    const std::string& retryEnable = commV2->GetRetryEnable();

    // TODOAR6: 按通信域配置是否使用算子级重执行
    // HcclIpAddress serverIp = !rankInfoList_.empty() ? rankInfoList_[0].hostIp : HcclIpAddress();
    // HcclIpAddress localIp = rankInfoList_.size() > userRank_ ? rankInfoList_[userRank_].hostIp : HcclIpAddress();
    // bool isAivMode = GetAivModeConfig() || GetConfigIsOnlyAivMode();
    // SetRetryEnable(deviceType_, superPodNum_, serverNum_, deviceNumPerAggregation_,
    //     isDiffDeviceType_, isAivMode, serverIp, localIp, retryEnable_,
    //     commConfig_.GetConfigInterServerRetryEnable(), commConfig_.GetConfigInterSuperPodRetryEnable());
    CHK_RET(SetRetryEnable(commConnections, retryEnable));

    // 注意: 由于A5算子下发时algTag相关的resCtx由hccl管理, hcomm不感知, 因此无法在下发算子时设置CollComm::opRetryThreadResPtr_,
    //     让OpRetryManager清流时只清理当前algTag对应的slaveStreams -> 将通信域所有的aicpu device streams传入OpRetryManager
    // 注意: 后续如需适配, 参考A3 hccl_communicator_host.cc中的HcclCommunicator::InitOpretry/BuildOpRetryParam
    //     -> A3只在通信域初始化时设置了默认algTag对应的streams, 但算子下发时未更新opRetryStreamPtr_?

    // 初始化OpRetryThreadRes
    // 注意: hccl第一次下发aicpu kernel时, 调用HcclThreadAcquire/WithConfig创建threads, 并更新opRetryThreadResPtr_
    EXCEPTION_CATCH((opRetryThreadResPtr_ = std::make_shared<hcomm::OpRetryThreadRes>()), return HCCL_E_PTR);

    // 如果使能重执行, 初始化OpRetryManager
    if (retryEnable_) {
        opRetryManager_.reset(new (std::nothrow) OpRetryManager());
        CHK_SMART_PTR_NULL(opRetryManager_);

        // TODOARX: 待识别相关callback, isEnableBackupLink, isEnableSdmaRetry作用

        // HcclIpAddress hostIp = !rankInfoList_.empty() ? rankInfoList_[0].hostIp : HcclIpAddress();
        // u32 hostPort = !rankInfoList_.empty() ? rankInfoList_[0].hostPort : HCCL_INVALID_PORT;
        // s32 hostDevId = !rankInfoList_.empty() ? rankInfoList_[0].devicePhyId : 0;
        // HcclIpAddress localIp = rankInfoList_.size() > userRank_ ? rankInfoList_[userRank_].hostIp : HcclIpAddress();
        // auto notifyResetCallback = [this](bool isSendRecv, s64 destRank) {
        //     return isSendRecv ? this->ResetNotifyForDestRank(destRank) : this->ResetNotify();
        // };

        // auto setTransportStatusCallback = [this](const HcclOpIdentifier &opId, bool statusStop,
        //     const std::map<u32, bool> &remoteRankPortMap, const std::map<u32, bool> &isChangeLinkMap, bool isChangeLinkFlag) {
        //         return this->SetTransportStatus(opId, statusStop, remoteRankPortMap, isChangeLinkMap, isChangeLinkFlag);
        // };
        // auto getSwitchRanksCallback =
        //     [this](u32 *distSwitchRankList, bool *distSwitchUseBackup, u32 &distSwitchRankNum,
        //             u8 *distRemoteRankNicStatus, u32 &distRankSize, bool &needCheckDefaultNic, bool &needCheckBackupNic) {
        //     return this->GetSwitchRanks(distSwitchRankList, distSwitchUseBackup, distSwitchRankNum,
        //                                 distRemoteRankNicStatus, distRankSize, needCheckDefaultNic, needCheckBackupNic);
        // };
        // auto setTransportResumeStatusCallback = [this](const std::map<u32, bool> &remoteRankPortMap,
        //     const std::map<u32, bool> &isChangeLinkMap, bool isChangeLinkFlag, bool statusStop){
        //         return this->SetTransportResumeStatus(remoteRankPortMap, isChangeLinkMap, isChangeLinkFlag, statusStop); };
        // HcclNetDevCtx netDevCtx = netDevCtxMap_[devIpAddr_[0]];
        // HcclNetDevCtx backUpNetDevCtx = {};
        // if (IsEnableBackupLink()) {
        //     g_enableBackupLinkCommCount++;
        // }
        // if (IsEnableBackupLink() && netDevCtxMap_.find(devBackupIpAddr_[0]) != netDevCtxMap_.end()) {
        //     backUpNetDevCtx = netDevCtxMap_[devBackupIpAddr_[0]];
        // }

        // 注意: A5 rank table暂不提供root info, 不考虑额外创建host agent-server sockets
        // 后续如需适配, 参考A3 hccl_communicator_host.cc中的HcclCommunicator::InitOpRetry

        // TODOARX: 待识别serverInfo, agentInfo作用
        // OpRetryServerInfo serverInfo = {hostIp, hostPort, hostDevId};
        // OpRetryAgentInfo agentInfo = {userRank_, deviceLogicId_, localIp, devIpAddr_[0], netDevCtx, backUpNetDevCtx};

        hcomm::OpRetryAgentParam agentParam;
        agentParam.group = commId_;
        agentParam.agentConnection = commConnections.agentConnection;
        agentParam.h2dPtr = kfcControlTransferH2D_;
        agentParam.d2hPtr = kfcStatusTransferD2H_;
        agentParam.opRetryThreadResPtr = opRetryThreadResPtr_;
        // agentParam.notifyResetCallback = notifyResetCallback;
        // agentParam.setTransportStatusCallback = setTransportStatusCallback;
        // agentParam.setTransportResumeStatusCallback = setTransportResumeStatusCallback;
        // agentParam.getSwitchRanksCallback = getSwitchRanksCallback;
        // agentParam.isEnableBackupLink = IsEnableBackupLink();
        // agentParam.isEnableSdmaRetry = commConfig_.GetConfigInterServerRetryEnable();
        // agentParam.agentInfo = agentInfo;

        // TODOAR1: serverInfo
        const uint32_t rankSize = GetRankSize();
        CHK_RET(opRetryManager_->RegisterOpRetryMachine(agentParam, rankSize, commConnections.isRoot,
            commConnections.serverConnections));

        // isEnableBackupLink[%d], g_enableBackupLinkCommCount[%u]
        // IsEnableBackupLink(), g_enableBackupLinkCommCount.load()
        HCCL_RUN_INFO("[CollComm][InitOpRetry] group[%s]", commId_.c_str());
    }
    return HCCL_SUCCESS;
}

HcclResult CollComm::SetRetryEnable(hcomm::CollCommConnections &commConnections, const std::string& retryEnable)
{
    // TODOAR6: A5算子重执行约束校验

    retryEnable_ = false;

    // 校验环境变量或者commConfig配置
    CHK_RET(ParseRetryEnable(retryEnable));
    const bool isInterServerRetry = retryEnables_[HCCL_RETRY_ENABLE_LEVEL_1];
    const bool isInterSuperPodRetry = retryEnables_[HCCL_RETRY_ENABLE_LEVEL_2];
    // if (deviceType != DevType::DEV_TYPE_910_93 || isDiffDeviceType) {
    //     retryEnable_ = false;
    // } else if (superPodNum > 1) { // L2重执行
    //     retryEnable_ = isInterSuperPodRetry  || isInterServerRetry;
    // } else if (serverNum > 1) { // L1重执行
    //     retryEnable_ = isInterServerRetry;
    // }

    // 注意: A5 rank table暂不提供root info, 不考虑额外创建host agent-server sockets
    // 后续如需适配, 参考A3 hccl_communicator.cc中的HcclCommunicator::InitRankInfo + config.cc中的SetRetryEnable
    if (retryEnable_ && (commConnections.agentConnection == nullptr || commConnections.serverConnections.empty())) {
        retryEnable_ = false;
        HCCL_RUN_WARNING("[CollComm][SetRetryEnable] agentConnection=null[%d] or serverConnections.empty[%d], disable OpRetry",
            commConnections.agentConnection == nullptr, commConnections.serverConnections.empty());
    }

    // if (retryEnable_ && isAivMode) {
    //     retryEnable_ = false;
    //     HCCL_RUN_WARNING("[Config][SetRetryEnable] AivMode[%d] and OpRetry configuration conflict. "
    //         "Enable Aiv, disable OpRetry", isAivMode);
    // }

    // if (retryEnable_ && (serverIp.IsInvalid() || localIp.IsInvalid())) {
    //     retryEnable_ = false;
    //     HCCL_RUN_WARNING("[Config][SetRetryEnable] serverIp [%s] or localIp [%s] is invalid, disable OpRetry",
    //         serverIp.GetReadableIP(), localIp.GetReadableIP());
    // }

    // HCCL_INFO("[Config][SetRetryEnable]deviceType[%d], superPodNum[%u], serverNum[%u], deviceNum[%u],"
    //             "isDiffDeviceType[%d], isAivMode[%d], retryEnable_[%d].",
    //     deviceType, superPodNum, serverNum, deviceNumPerAggregation, isDiffDeviceType, isAivMode, retryEnable_);

    return;
}

HcclResult CollComm::ParseRetryEnable(const std::string& retryEnable)
{
    // 参考externalinput.cc中的ParseRetryEnable

    // TODOAR3: 解析retryEnable字符串, 设置retryEnables_

    return HCCL_SUCCESS;
}

}  // namespace hccl
