/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "ccu_launch.h"
#include "adapter_rts_common.h"
#include "ccu_res.h"

#include <array>
#include <vector>

#include "ccu_device_res.h"

#include "ccu_log.h"
#include "ccu_types.h"

#include "hcom_common.h"

#include "ccu_kernel_mgr.h"
#include "ccu_instance_mgr.h"
#include "ccu_res_desc_mgr.h"

#include "thread.h"

#include "env_config/env_config.h" // 暂时引用orion的环境变量处理模块


#include "hcomm_adapter_rts.h"

#include "task_param.h"

#include "ccu_assist_v1.h"

#include "profiling_handler_lite.h"
#include "ccu_res_type_converter.h"

// Deprecated: legacy internal CCU instance creation path.
CcuResult HcommCcuInsCreateLegacy(const void *resDesc, uint32_t descNum, CcuInsHandle *insHandle)
{
    CCU_CHK_PTR_NULL(resDesc);
    CCU_CHK_PTR_NULL(insHandle);
    if (descNum != 1) {
        HCCL_ERROR("[%s] failed, desc num[%u] is more than expected[1].",
            __func__, descNum);
        return CcuResult::CCU_E_PARA;
    }

    auto *resDescPtr = static_cast<const CcuResDesc *>(resDesc);
    if (resDescPtr->dieId != hcomm::CCU_MAX_IODIE_NUM) {
        HCCL_ERROR("[%s] failed, ccu instance cannot be created with die id now.", __func__);
        return CcuResult::CCU_E_PARA;
    }

    const uint32_t devLogicId = HcclGetThreadDeviceId();
    CCU_CHK_RET(hcomm::CcuInstanceMgr::GetInstance(devLogicId).Create(resDescPtr->insType, *insHandle));

    return CcuResult::CCU_SUCCESS;
}

CcuResult HcommCcuInsCreate(
    const HcommCcuResDescHandle *resDescs, uint32_t resDescNum, CcuInsHandle *ccuInsHandle)
{
    // 入参校验参考 HcommCcuInsCreateLegacy
    CCU_CHK_PTR_NULL(resDescs);
    CCU_CHK_PTR_NULL(ccuInsHandle);
    if (resDescNum == 0 || resDescNum > hcomm::CCU_MAX_IODIE_NUM) {
        HCCL_ERROR("[%s] failed, resDescNum[%u] is invalid, should be in (0, %u].",
            __func__, resDescNum, hcomm::CCU_MAX_IODIE_NUM);
        return CcuResult::CCU_E_PARA;
    }

    const uint32_t devLogicId = HcclGetThreadDeviceId();
    auto &insMgr = hcomm::CcuInstanceMgr::GetInstance(devLogicId);

    // 从 CcuResDescMgr 中用 resDesc 数组里的 Handle Get 获得 CcuResDesc，构造指针数组
    std::array<const CcuResDesc *, hcomm::CCU_MAX_IODIE_NUM> descPtrs{};
    for (uint32_t i = 0; i < resDescNum; i++) {
        if (resDescs[i] == 0) {
            HCCL_ERROR("[%s] failed, resDescs[%u] is invalid handle.", __func__, i);
            return CcuResult::CCU_E_PARA;
        }
        descPtrs[i] = insMgr.GetResDescMgr().Get(resDescs[i]);
        CCU_CHK_PTR_NULL(descPtrs[i]);
    }

    // 如果入参为 2 个 resDesc，里面的 dieId 不能重复
    if (resDescNum == 2 && descPtrs[0]->dieId == descPtrs[1]->dieId) {
        HCCL_ERROR("[%s] failed, dieId[%u] duplicated in resDescs.", __func__, descPtrs[0]->dieId);
        return CcuResult::CCU_E_PARA;
    }

    CCU_CHK_RET(insMgr.CreateByResDescs(descPtrs.data(), resDescNum, *ccuInsHandle));
    return CcuResult::CCU_SUCCESS;
}

CcuResult HcommCcuInsCreateDefault(
    const uint32_t *dieIds, uint32_t dieNum, CcuInsHandle *ccuInsHandle)
{
    CCU_CHK_PTR_NULL(dieIds);
    CCU_CHK_PTR_NULL(ccuInsHandle);
    if (dieNum == 0 || dieNum > hcomm::CCU_MAX_IODIE_NUM) {
        HCCL_ERROR("[%s] failed, dieNum[%u] is invalid, should be in (0, %u].",
            __func__, dieNum, hcomm::CCU_MAX_IODIE_NUM);
        return CcuResult::CCU_E_PARA;
    }
    // 若入参为 2 个 dieIds，里面的 dieId 不能重复
    if (dieNum == 2 && dieIds[0] == dieIds[1]) {
        HCCL_ERROR("[%s] failed, dieId[%u] duplicated in dieIds.", __func__, dieIds[0]);
        return CcuResult::CCU_E_PARA;
    }

    const uint32_t devLogicId = HcclGetThreadDeviceId();
    CCU_CHK_RET(hcomm::CcuInstanceMgr::GetInstance(devLogicId).CreateByDieIds(dieIds, dieNum, *ccuInsHandle));
    return CcuResult::CCU_SUCCESS;
}

// 累加某 die 上某资源 vector 中各 ResInfo::num，得到该 die 该资源的占用数量
static uint32_t SumResNum(const std::vector<hcomm::ResInfo> &resInfos)
{
    uint32_t total = 0;
    for (const auto &info : resInfos) {
        total += info.num;
    }
    return total;
}

CcuResult HcommCcuInsQueryResDesc(CcuInsHandle ccuInsHandle, HcommCcuResDescHandle resDesc)
{
    if (ccuInsHandle == 0 || resDesc == 0) {
        HCCL_ERROR("[%s] failed, invalid ccuInsHandle[%llu] resDesc[%llu].",
            __func__, ccuInsHandle, resDesc);
        return CcuResult::CCU_E_PARA;
    }

    const uint32_t devLogicId = HcclGetThreadDeviceId();
    auto &insMgr = hcomm::CcuInstanceMgr::GetInstance(devLogicId);

    auto *ccuIns = insMgr.Get(ccuInsHandle);
    CCU_CHK_PTR_NULL(ccuIns);
    auto *resPack = ccuIns->GetResPack();
    if (resPack == nullptr) {
        HCCL_ERROR("[%s] failed, resPack is nullptr, insHandle[%llu].", __func__, ccuInsHandle);
        return CcuResult::CCU_E_INTERNAL;
    }

    // 根据 CcuResDesc 的 dieId，从 resPack_ 取该 die 的占用资源 CcuResRepository
    const auto *desc = insMgr.GetResDescMgr().Get(resDesc);
    CCU_CHK_PTR_NULL(desc);
    uint8_t dieId = static_cast<uint8_t>(desc->dieId);
    if (dieId >= hcomm::CCU_MAX_IODIE_NUM) {
        HCCL_ERROR("[%s] failed, dieId[%u] is invalid.", __func__, dieId);
        return CcuResult::CCU_E_PARA;
    }

    auto &resRepo = resPack->GetCcuResRepo();
    // 把每项对应写入 resDesc（用 Hccl::ResType 作为 SetResNum 的索引）
    CCU_CHK_RET(insMgr.GetResDescMgr().SetResNum(
        resDesc, Hccl::ResType::LOOP, SumResNum(resRepo.blockLoopEngine[dieId])));
    CCU_CHK_RET(insMgr.GetResDescMgr().SetResNum(
        resDesc, Hccl::ResType::MS, SumResNum(resRepo.blockMs[dieId])));
    CCU_CHK_RET(insMgr.GetResDescMgr().SetResNum(
        resDesc, Hccl::ResType::CKE, SumResNum(resRepo.blockCke[dieId])));
    CCU_CHK_RET(insMgr.GetResDescMgr().SetResNum(
        resDesc, Hccl::ResType::XN, SumResNum(resRepo.continuousXn[dieId])));
    CCU_CHK_RET(insMgr.GetResDescMgr().SetResNum(
        resDesc, Hccl::ResType::GSA, SumResNum(resRepo.gsa[dieId])));
    if (dieId < resRepo.mission.mission.size()) {
        CCU_CHK_RET(insMgr.GetResDescMgr().SetResNum(
            resDesc, Hccl::ResType::MISSION, SumResNum(resRepo.mission.mission[dieId])));
    } else {
        CCU_CHK_RET(insMgr.GetResDescMgr().SetResNum(resDesc, Hccl::ResType::MISSION, 0));
    }
    // INS 当前无对应占用资源项，写 0
    CCU_CHK_RET(insMgr.GetResDescMgr().SetResNum(resDesc, Hccl::ResType::INS, 0));

    return CcuResult::CCU_SUCCESS;
}

/**
 * @brief 关闭CCU特性，解初始化CCU平台层
 *
 * @param insHandle CCU实例句柄
 * @param curDeviceLogicId 当前设备逻辑ID
 * @return CcuResult 执行结果状态码，CCU_SUCCESS表示成功，其他值表示失败
 */
CcuResult HcommCcuInsDestroyLegacy(CcuInsHandle insHandle, int32_t curDeviceLogicId)
{
    const uint32_t devLogicId = HcclGetThreadDeviceId();
    auto ret = hcomm::CcuInstanceMgr::GetInstance(devLogicId).Destroy(insHandle);
    if (ret != CcuResult::CCU_SUCCESS) {
        HCCL_ERROR("[%s] failed, insHandle[%llu] ret[%d].", __func__, insHandle, ret);
    }
    return ret;
}

CcuResult HcommCcuInsReleaseBinding(CcuInsHandle insHandle)
{
    const uint32_t devLogicId = HcclGetThreadDeviceId();
    CCU_CHK_RET(hcomm::CcuInstanceMgr::GetInstance(devLogicId).ReleaseBinding(insHandle));

    // 销毁 CcuInstance
    CcuResult ret = hcomm::CcuInstanceMgr::GetInstance(curDeviceLogicId).Destroy(insHandle);
    if (ret != CCU_SUCCESS) {
        HCCL_ERROR("[%s] Destroy CcuInstance failed, ret[%d]", __func__, ret);
    }

    /// 切换回原来的 DeviceId
    if (isDiffDevId) {
        CCU_CHK_RET(hrtSetDevice(threadDevId));
    }
    return ret;
}

CcuResult HcommCcuKernelRegisterStart(CcuInsHandle insHandle)
{
    const uint32_t devLogicId = HcclGetThreadDeviceId();
    auto *ccuIns = hcomm::CcuInstanceMgr::GetInstance(devLogicId).Get(insHandle);
    CCU_CHK_PTR_NULL(ccuIns);

    CCU_CHK_RET(ccuIns->BeginRegister());

    CcuResult ret = ccuIns->Reset();
    if (ret != CcuResult::CCU_SUCCESS) {
        (void)ccuIns->EndRegister();
        HCCL_ERROR("[%s] failed, Reset failed[%d], rollback register state.", __func__, ret);
        return ret;
    }
    return CcuResult::CCU_SUCCESS;
}

static CcuResult CcuKernelTryRegister(hcomm::CcuInstance *ccuIns, hcomm::CcuResPack *resPack,
    uint32_t devLogicId, uint32_t dieId, const char *kernelFuncName, const void *kernelFunc,
    const void **kernelArgs, uint32_t argNum, CcuKernelHandle &newHandle)
{
    CCU_EXCEPTION_HANDLE_BEGIN
    auto &kernelMgr = hcomm::CcuKernelMgr::GetInstance(devLogicId);
    CCU_CHK_RET(kernelMgr.Register(*resPack, dieId, kernelFuncName,
        kernelFunc, kernelArgs, argNum, newHandle));
    CCU_CHK_RET(ccuIns->SaveKernel(newHandle));
    CCU_EXCEPTION_HANDLE_END
    return CcuResult::CCU_SUCCESS;
}

CcuResult HcommCcuKernelRegister(CcuInsHandle insHandle, uint32_t dieId,
    const char *kernelFuncName, const void *kernelFunc,
    const void **kernelArgs, uint32_t argNum,
    CcuKernelHandle *kernelHandle)
{
    HCCL_RUN_INFO("Entry-%s", __func__);
    HcclUs startut = TIME_NOW();

    CCU_CHK_PTR_NULL(kernelFunc);
    CCU_CHK_PTR_NULL(kernelHandle);

    if (argNum != 0) {
        CCU_CHK_PTR_NULL(kernelArgs);
    }

    const uint32_t devLogicId = HcclGetThreadDeviceId();
    auto *ccuIns = hcomm::CcuInstanceMgr::GetInstance(devLogicId).Get(insHandle);
    CCU_CHK_PTR_NULL(ccuIns);

    CCU_CHK_RET(ccuIns->CheckRegistering());

    auto *resPack = ccuIns->GetResPack();
    CCU_CHK_PTR_NULL(resPack);

    CcuKernelHandle newHandle{0};
    CcuResult ret = CcuKernelTryRegister(ccuIns, resPack, devLogicId, dieId, kernelFuncName,
        kernelFunc, kernelArgs, argNum, newHandle);
    if (ret != CcuResult::CCU_SUCCESS) {
        ccuIns->AbortRegister();
        if (CCU_CHK_RES_UNAVAIL(ret)) {
            HCCL_WARNING("[%s] register kernel resource unavailable[%d], current register round aborted.",
                __func__, ret);
            return CcuResult::CCU_E_UNAVAIL;
        } else {
            HCCL_ERROR("[%s] failed, register kernel failed[%d], current register round aborted.",
                __func__, ret);
            return ret;
        }
    }

    *kernelHandle = newHandle;
    HCCL_INFO("[%s] success, take time [%lld]us.",
        __func__, DURATION_US(TIME_NOW() - startut));
    return CcuResult::CCU_SUCCESS;
}

CcuResult HcommCcuKernelRegisterEnd(CcuInsHandle insHandle)
{
    const uint32_t devLogicId = HcclGetThreadDeviceId();
    auto *ccuIns = hcomm::CcuInstanceMgr::GetInstance(devLogicId).Get(insHandle);
    CCU_CHK_PTR_NULL(ccuIns);

    CCU_CHK_RET(ccuIns->EndRegister());
    const auto &newKernels = ccuIns->GetUntranslatedKernels();

    auto &kernelMgr = hcomm::CcuKernelMgr::GetInstance(devLogicId);
    // 当前翻译内部流程可能抛异常
    CCU_EXCEPTION_HANDLE_BEGIN
    CCU_CHK_RET(kernelMgr.Translate(newKernels));
    CCU_EXCEPTION_HANDLE_END

    return CcuResult::CCU_SUCCESS;
}

static std::shared_ptr<std::vector<Hccl::CcuProfilingInfo>> ConstructCcuDetailInfo(
    const std::vector<hcomm::CcuProfilingInfo> &allCcuProfilingInfo, bool isSaveProfilingData)
{
    if (allCcuProfilingInfo.empty() || !isSaveProfilingData) {
        return nullptr;
    }

    std::vector<Hccl::CcuProfilingInfo> converted(allCcuProfilingInfo.size());
    for (u32 idx = 0; idx < allCcuProfilingInfo.size(); ++idx) {
        auto &src = allCcuProfilingInfo[idx];
        auto &dst = converted[idx];
        dst.name = src.name;
        dst.type = src.type;
        dst.dieId = src.dieId;
        dst.missionId = src.missionId;
        dst.instrId = src.instrId;
        dst.reduceOpType = src.reduceOpType;
        dst.inputDataType = src.inputDataType;
        dst.outputDataType = src.outputDataType;
        dst.dataSize = src.dataSize;
        dst.ckeId = src.ckeId;
        dst.mask = src.mask;
        (void)memcpy_s(dst.channelId, sizeof(dst.channelId), src.channelId, sizeof(src.channelId));
        (void)memcpy_s(dst.channelHandle, sizeof(dst.channelHandle), src.channelHandle, sizeof(src.channelHandle));
    }
    return std::make_shared<std::vector<Hccl::CcuProfilingInfo>>(std::move(converted));
}

static Hccl::TaskParam ConstructCcuTaskParam(const hcomm::CcuTaskParam &ccuParam,
    const CcuKernelHandle kernelHandle,
    const std::shared_ptr<std::vector<Hccl::CcuProfilingInfo>> &ccuDetailInfo,
    u64 beginTime, u64 endTime, bool isMaster)
{
    Hccl::TaskParam taskParam{};
    taskParam.beginTime = beginTime;
    taskParam.endTime = endTime;
    taskParam.taskType = Hccl::TaskParamType::TASK_CCU;
    taskParam.taskPara.Ccu.dieId     = ccuParam.dieId;
    taskParam.taskPara.Ccu.missionId = ccuParam.missionId;
    taskParam.taskPara.Ccu.execMissionId = ccuParam.missionId;
    taskParam.taskPara.Ccu.instrId   = ccuParam.instStartId;
    taskParam.taskPara.Ccu.executeId = kernelHandle;
    taskParam.taskPara.Ccu.ccuKernelHandle = kernelHandle;
    taskParam.isMaster = isMaster;
    taskParam.ccuDetailInfo = ccuDetailInfo;
    return taskParam;
}

static void LogCcuTaskInfo(const std::vector<hcomm::CcuTaskParam> &ccuParams,
    const CcuKernelHandle kernelHandle)
{
    if (!HcclCheckLogLevel(HCCL_LOG_INFO)) {
        return;
    }
    const uint32_t execTimeOutSec = Hccl::EnvConfig::GetInstance().GetRtsConfig().GetExecTimeOut();
    for (u32 idx = 0; idx < ccuParams.size(); idx++) {
        const auto &param = ccuParams[idx];
        HCCL_INFO("[%s] start ccu task, dieId[%u], missionId[%u], execMissionId[%u], instStartId[%u], instCnt[%u], "
          "argSize[%u], timeout[%u]s, executeId[0x%llx], ccuKernelHandle[0x%llx]",
          __func__, param.dieId, param.missionId, param.missionId,
          param.instStartId, param.instCnt, param.argSize, execTimeOutSec,
          kernelHandle, kernelHandle);
    }
}

static void ConstructProfilingInfoLog(
    const std::vector<hcomm::CcuProfilingInfo> &allCcuProfilingInfo)
{
    if (!HcclCheckLogLevel(HCCL_LOG_INFO)) {
        return;
    }
    for (const hcomm::CcuProfilingInfo& profInfo : allCcuProfilingInfo) {
        for (int idx = 0; idx < hcomm::CCU_MAX_CHANNEL_NUM; idx++) {
            if (profInfo.channelId[idx] == hcomm::INVALID_VALUE_CHANNELID) {
                break;
            }
            HCCL_INFO("[%s]idx[%u]: channelId[%u], channelHandle[0x%llx]",
                __func__, idx, profInfo.channelId[idx], profInfo.channelHandle[idx]);
        }
    }
}

static CcuResult ConstructProfilingInfo(hcomm::CcuKernel *kernel,
    const uint64_t *taskArgs, uint32_t argNum,
    std::vector<hcomm::CcuProfilingInfo> &allCcuProfilingInfo, bool isSaveProfilingData)
{
    if (!isSaveProfilingData) {
        return CcuResult::CCU_SUCCESS;
    }

    CCU_CHK_RET(kernel->GetCcuProfilingInfo(taskArgs, argNum, allCcuProfilingInfo));
    if (allCcuProfilingInfo.empty()) {
        return CcuResult::CCU_SUCCESS;
    }
    ConstructProfilingInfoLog(allCcuProfilingInfo);
    return CcuResult::CCU_SUCCESS;
}

static CcuResult ReportCcuTaskDfx(const ThreadHandle threadHandle,
    const Hccl::TaskParam &taskParam)
{
    auto *rtsThread = reinterpret_cast<hccl::Thread *>(threadHandle);
    CCU_CHK_PTR_NULL(rtsThread);

    auto callback = rtsThread->GetCallback();
    if (!callback) {
        HCCL_WARNING("[%s] task info callback is not registered on thread, skip ccu profiling report.", __func__);
        return CcuResult::CCU_SUCCESS;
    }
    u32 streamId = INVALID_UINT;
    u32 taskId = INVALID_UINT;
    CCU_CHK_RET(hrtGetTaskIdAndStreamID(taskId, streamId));
    CCU_CHK_RET(callback(streamId, taskId, taskParam, INVALID_U64));
    return CcuResult::CCU_SUCCESS;
}

static HcclResult LaunchCcuTasks(const hcomm::CcuTaskParam &param, const aclrtStream stream)
{
    const uint32_t execTimeOutSec = Hccl::EnvConfig::GetInstance().GetRtsConfig().GetExecTimeOut();
    rtCcuTaskInfo_t taskInfo{};
    taskInfo.dieId       = param.dieId;
    taskInfo.missionId   = param.missionId;
    taskInfo.instStartId = param.instStartId;
    taskInfo.instCnt     = param.instCnt;
    taskInfo.key         = param.key;
    taskInfo.argSize     = param.argSize;
    taskInfo.timeout     = execTimeOutSec;
    std::copy(std::begin(param.args), std::end(param.args), std::begin(taskInfo.args));

    auto ret = rtCCULaunch(&taskInfo, stream);
    if (ret != RT_ERROR_NONE) {
        HCCL_ERROR("[%s] failed to launch ccu, ret[%d]", __func__, ret);
        return HcclResult::HCCL_E_RUNTIME;
    }

    return HcclResult::HCCL_SUCCESS;
}

CcuResult HcommCcuKernelLaunch(ThreadHandle threadHandle,
    CcuKernelHandle kernelHandle, const void *taskArgs, uint32_t argNum)
{
    const auto &startus = TIME_NOW();

    CHK_PRT_RET(threadHandle == 0, HCCL_ERROR("[%s] failed, thread handle is empty.", __func__), CcuResult::CCU_E_PARA);
    CHK_PRT_RET(kernelHandle == 0, HCCL_ERROR("[%s] failed, kernel handle is empty.", __func__), CcuResult::CCU_E_PARA);
    CHK_PRT_RET(argNum > 0 && taskArgs == nullptr, HCCL_ERROR("[%s] failed, taskArgs is nullptr while argNum[%u] > 0.", __func__, argNum), CcuResult::CCU_E_PTR);

    const auto *rtsThread = reinterpret_cast<hccl::Thread *>(threadHandle);
    const auto *threadStream = rtsThread->GetStream();
    CCU_CHK_PTR_NULL(threadStream);
    auto *streamPtr = threadStream->ptr();
    CCU_CHK_PTR_NULL(streamPtr);

    const uint32_t devLogicId = HcclGetThreadDeviceId();
    auto &kernelMgr = hcomm::CcuKernelMgr::GetInstance(devLogicId);
    auto *kernel = kernelMgr.GetKernel(kernelHandle);
    CCU_CHK_PTR_NULL(kernel);

    CCU_EXCEPTION_HANDLE_BEGIN
    std::vector<hcomm::CcuTaskParam> taskParams{};
    auto ret = kernel->GeneTaskParams(static_cast<const uint64_t *>(taskArgs), argNum, taskParams);
    CHK_PRT_RET(ret != CcuResult::CCU_SUCCESS,
        HCCL_ERROR("[%s] failed, threadHandle[0x%llx] kernelHandle[0x%llx].",
            __func__, threadHandle, kernelHandle),
        ret);

    if (taskParams.empty()) {
        HCCL_INFO("[%s] passed, ccu params are empty.", __func__);
        return CcuResult::CCU_SUCCESS;
    }
    bool isProfilingEnabledL1 = Hccl::ProfilingHandler::GetInstance().GetHcclL1State();
    bool isProfilingEnabledL0 = Hccl::ProfilingHandler::GetInstance().GetHcclL0State();
    bool isOpbase = Hccl::ProfilingHandler::GetInstance().GetIsOpbase();
    bool isSaveProfilingData = !(!isProfilingEnabledL1 && !isProfilingEnabledL0 && isOpbase);

    std::vector<hcomm::CcuProfilingInfo> allCcuProfilingInfo;
    CCU_CHK_RET(ConstructProfilingInfo(kernel, static_cast<const uint64_t *>(taskArgs), argNum, allCcuProfilingInfo, isSaveProfilingData));
    LogCcuTaskInfo(taskParams, kernelHandle);
    auto ccuDetailInfo = ConstructCcuDetailInfo(allCcuProfilingInfo, isSaveProfilingData);
    for (u32 idx = 0; idx < taskParams.size(); idx++) {
        u64 beginTime = Hccl::DlProfFunction::GetInstance().dlMsprofSysCycleTime();
        CCU_CHK_RET(LaunchCcuTasks(taskParams[idx], streamPtr));
        u64 endTime = Hccl::DlProfFunction::GetInstance().dlMsprofSysCycleTime();
        Hccl::TaskParam taskParam = ConstructCcuTaskParam(taskParams[idx], kernelHandle, ccuDetailInfo,
            beginTime, endTime, rtsThread->GetMaster());
        CCU_CHK_RET(ReportCcuTaskDfx(threadHandle, taskParam));
    }
    CCU_EXCEPTION_HANDLE_END
    HCCL_INFO("[%s] success, take time [%lld]us.",
        __func__, DURATION_US(TIME_NOW() - startus));
    return CcuResult::CCU_SUCCESS;
}

CcuResult HcommCcuGetMemToken(uint64_t srcVa, uint64_t size, uint64_t *tokenInfo)
{
    CCU_CHK_PTR_NULL(tokenInfo);

    if (srcVa == 0 || size == 0) {
        HCCL_ERROR("[%s] failed, srcVa[%llx] size[%llu] should not be 0.",
            __func__, srcVa, size);
        return CcuResult::CCU_E_PARA;
    }
    // 注意token信息属于安全信息，均不允许打印
    hcomm::rtMemUbTokenInfo info{};
    info.va = srcVa;
    info.size = size;
    CCU_CHK_RET(hcomm::RtsUbDevQueryInfo(QUERY_PROCESS_TOKEN, info));
    *tokenInfo = hcomm::CcuRep::CcuCombineTokenInfo(info.tokenId, info.tokenValue, 1);

    return CcuResult::CCU_SUCCESS;
}
