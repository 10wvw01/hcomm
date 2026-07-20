/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "ccu_dataplane_abi.h"
#include "hcomm_res_defs.h"

#include <dlfcn.h>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "adapter_rts.h"
#include "adapter_rts_common.h"
#include "ccu_dev_mgr_imp.h"
#include "ccu_device_pub.h"
#include "ccu_log.h"
#include "ccu_urma_channel.h"
#include "hcom_common.h"
#include "hcomm_adapter_rts.h"
#include "hcomm_c_adpt.h"
#include "hccp_tlv_hdc_manager.h"
#include "env_config/env_config.h"
#include "profiling_handler.h"
#include "thread.h"

namespace {

CcuResult ToCcu(HcclResult result)
{
    return static_cast<CcuResult>(result);
}

bool IsAligned(const void *pointer, size_t alignment)
{
    return pointer != nullptr && reinterpret_cast<uintptr_t>(pointer) % alignment == 0;
}

struct FeatureHolder {
    uint32_t deviceLogicId{0};
    bool initialized{false};
    std::shared_ptr<hcomm::CcuDrvHandle> driver;

    ~FeatureHolder()
    {
        driver.reset();
        if (initialized)
            (void)hcomm::CcuDeinitFeature(deviceLogicId);
    }
};

std::mutex g_instanceMutex;
std::unordered_map<CcuInsHandle, std::unique_ptr<FeatureHolder>> g_instanceFeatures;

AscCommCcuResult QueryMemoryToken(void *, uint64_t address, uint64_t size, uint64_t *tokenId, uint64_t *tokenValue)
{
    if (tokenId == nullptr || tokenValue == nullptr)
        return CCU_E_PTR;
    hcomm::rtMemUbTokenInfo info{};
    info.va = address;
    info.size = size;
    HcclResult result = hcomm::RtsUbDevQueryInfo(QUERY_PROCESS_TOKEN, info);
    *tokenId = info.tokenId;
    *tokenValue = info.tokenValue;
    return ToCcu(result);
}

CcuResult QueryDeviceMemoryToken(uint64_t size, AscCommCcuTokenInfo &token)
{
    void *address = nullptr;
    HcclResult result = hrtMalloc(&address, size);
    if (result != HCCL_SUCCESS)
        return ToCcu(result);
    CcuResult tokenResult = static_cast<CcuResult>(
        QueryMemoryToken(nullptr, reinterpret_cast<uint64_t>(address), size, &token.tokenId, &token.tokenValue));
    (void)hrtFree(address);
    return tokenResult;
}

uint32_t SubmitInstruction(uint32_t deviceLogicId, uint32_t dieId, uint32_t startInstructionId,
    const void *instructions, uint64_t size)
{
    if (instructions == nullptr && size != 0)
        return CCU_E_PTR;
    void *deviceMemory = nullptr;
    HcclResult result = hrtMalloc(&deviceMemory, size);
    if (result != HCCL_SUCCESS)
        return ToCcu(result);
    result = hrtMemcpy(deviceMemory, size, instructions, size, HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
    if (result != HCCL_SUCCESS) {
        (void)hrtFree(deviceMemory);
        return ToCcu(result);
    }

    auto tlvHandle = Hccl::HccpTlvHdcManager::GetInstance().GetTlvHandle(deviceLogicId);
    if (tlvHandle == nullptr) {
        (void)hrtFree(deviceMemory);
        return CCU_E_PTR;
    }
    hcomm::CustomChannelInfoIn input{};
    hcomm::CustomChannelInfoOut output{};
    input.op = hcomm::CcuOpcodeType::CCU_U_OP_SET_INSTRUCTION;
    input.offsetStartIdx = startInstructionId;
    input.data.dataInfo.udieIdx = dieId;
    input.data.dataInfo.dataArraySize = 1;
    input.data.dataInfo.dataLen = size;
    hcomm::CcuDataTypeUnion data{};
    data.insinfo.resourceAddr = reinterpret_cast<uint64_t>(deviceMemory);
    (void)memcpy_s(
        input.data.dataInfo.dataArray, sizeof(hcomm::CcuDataTypeUnion), &data, sizeof(hcomm::CcuDataTypeUnion));
    result = hcomm::HccpRaTlvRequestForCustomChannel(tlvHandle, MSG_TYPE_CCU_DISPATCH_CMD, &input, &output);
    (void)hrtFree(deviceMemory);
    return ToCcu(result);
}

AscCommCcuResult ReportTask(void *, AscCommCcuThreadHandle threadHandle, uint32_t streamId, uint32_t taskId,
    AscCommCcuKernelHandle kernelHandle, const AscCommCcuTask *task)
{
    if (threadHandle == 0 || task == nullptr)
        return CCU_E_PTR;
    auto *thread = reinterpret_cast<hccl::Thread *>(threadHandle);
    auto callback = thread->GetCallback();
    if (!callback)
        return CCU_SUCCESS;

    Hccl::TaskParam taskParam{};
    taskParam.taskType = Hccl::TaskParamType::TASK_CCU;
    taskParam.taskPara.Ccu.dieId = task->dieId;
    taskParam.taskPara.Ccu.missionId = task->missionId;
    taskParam.taskPara.Ccu.execMissionId = task->missionId;
    taskParam.taskPara.Ccu.instrId = task->instructionStartId;
    taskParam.taskPara.Ccu.executeId = kernelHandle;
    taskParam.taskPara.Ccu.ccuKernelHandle = kernelHandle;
    taskParam.isMaster = thread->GetMaster();
    return ToCcu(callback(streamId, taskId, taskParam, INVALID_U64));
}

AscCommCcuResult GetLaunchContext(void *, AscCommCcuThreadHandle threadHandle, AscCommCcuLaunchContext *context)
{
    if (threadHandle == 0)
        return CCU_E_PARA;
    if (context == nullptr)
        return CCU_E_PTR;
    auto *thread = reinterpret_cast<hccl::Thread *>(threadHandle);
    auto *stream = thread->GetStream();
    if (stream == nullptr || stream->ptr() == nullptr)
        return CCU_E_PTR;

    int32_t deviceLogicId = 0;
    CcuResult result = ToCcu(hrtGetDevice(&deviceLogicId));
    if (result != CCU_SUCCESS)
        return result;
    *context = {};
    context->stream = stream->ptr();
    context->deviceLogicId = static_cast<uint32_t>(deviceLogicId);
    context->timeoutSeconds = Hccl::EnvConfig::GetInstance().GetRtsConfig().GetExecTimeOut();
    context->isMaster = thread->GetMaster() ? 1 : 0;
    context->profilingLevel0 = Hccl::ProfilingHandler::GetInstance().GetHcclL0State() ? 1 : 0;
    context->profilingLevel1 = Hccl::ProfilingHandler::GetInstance().GetHcclL1State() ? 1 : 0;
    context->isOpbase = Hccl::ProfilingHandler::GetInstance().GetIsOpbase() ? 1 : 0;
    return CCU_SUCCESS;
}

const AscCommCcuHostServicesV1 HOST_SERVICES = {ASCCOMM_CCU_DATAPLANE_ABI_VERSION, sizeof(AscCommCcuHostServicesV1),
    nullptr, QueryMemoryToken, GetLaunchContext, ReportTask};

struct DataPlaneState {
    const AscCommCcuDataPlaneV1 *api{nullptr};
    CcuResult status{CCU_E_NOT_INITIALIZED};
};

const DataPlaneState &GetAscCommCcuDataPlaneState()
{
    static const DataPlaneState state = []() {
        DataPlaneState loaded{};
        void *handle = dlopen("libasccomm_ccu_dataplane.so", RTLD_NOW | RTLD_LOCAL);
        if (handle == nullptr)
            return loaded;
        using Getter = const AscCommCcuDataPlaneV1 *(*)();
        auto getter = reinterpret_cast<Getter>(dlsym(handle, "AscCommCcuGetDataPlaneV1"));
        if (getter == nullptr)
            return loaded;
        const auto *api = getter();
        if (api == nullptr)
            return loaded;
        if (api->abiVersion != ASCCOMM_CCU_DATAPLANE_ABI_VERSION || api->structSize < sizeof(AscCommCcuDataPlaneV1)) {
            loaded.status = CCU_E_NOT_SUPPORT;
            return loaded;
        }
        loaded.api = api;
        loaded.status = CCU_SUCCESS;
        return loaded;
    }();
    return state;
}

const AscCommCcuDataPlaneV1 *PrepareAscCommCcuDataPlane(CcuResult *status = nullptr)
{
    const auto &state = GetAscCommCcuDataPlaneState();
    if (status != nullptr)
        *status = state.status;
    return state.api;
}

CcuResult PopulateStaticSnapshot(uint32_t deviceLogicId, AscCommCcuInstanceCreateParam &param)
{
    for (uint32_t die = 0; die < hcomm::CCU_MAX_IODIE_NUM; ++die) {
        bool enabled = false;
        CCU_CHK_RET(hcomm::CcuGetDieEnableInfo(deviceLogicId, die, enabled));
        param.dieEnabled[die] = enabled ? 1 : 0;
        if (!enabled)
            continue;
        CCU_CHK_RET(ToCcu(hcomm::CcuDevMgrImp::GetXnBaseAddr(deviceLogicId, die, param.xnBaseAddress[die])));
        CCU_CHK_RET(ToCcu(hcomm::CcuDevMgrImp::GetMissionKey(deviceLogicId, die, param.missionKey[die])));
        CCU_CHK_RET(ToCcu(hcomm::CcuDevMgrImp::GetCcuResourceSpaceTokenInfo(
            deviceLogicId, die, param.resourceSpaceToken[die].tokenId, param.resourceSpaceToken[die].tokenValue)));
        for (uint32_t destination = 0; destination < hcomm::CCU_MAX_IODIE_NUM; ++destination) {
            CCU_CHK_RET(ToCcu(hcomm::CcuDevMgrImp::GetLoopChannelId(
                deviceLogicId, die, destination, param.loopChannelId[die][destination])));
        }
    }
    return QueryDeviceMemoryToken(1, param.deviceMemoryToken);
}

} // namespace

extern "C" uint32_t HcommCcuAllocResHandleByInsType(
    int32_t deviceLogicId, uint32_t instanceType, void *resourceHandleData, uint32_t resourceHandleSize)
{
    if (resourceHandleData == nullptr)
        return CCU_E_PTR;
    if (resourceHandleSize != sizeof(hcomm::CcuResHandle))
        return CCU_E_PARA;
    if (!IsAligned(resourceHandleData, alignof(hcomm::CcuResHandle)))
        return CCU_E_PARA;
    auto &handle = *static_cast<hcomm::CcuResHandle *>(resourceHandleData);
    return hcomm::CcuAllocResHandleByInsType(
        deviceLogicId, static_cast<CcuInstanceType>(instanceType), handle);
}

extern "C" uint32_t HcommCcuAllocResHandle(int32_t deviceLogicId, const void *request, uint32_t requestSize,
    void *resourceHandleData, uint32_t resourceHandleSize)
{
    if (request == nullptr || resourceHandleData == nullptr)
        return CCU_E_PTR;
    if (requestSize != sizeof(hcomm::CcuResReq) || resourceHandleSize != sizeof(hcomm::CcuResHandle))
        return CCU_E_PARA;
    if (!IsAligned(request, alignof(hcomm::CcuResReq))
        || !IsAligned(resourceHandleData, alignof(hcomm::CcuResHandle)))
        return CCU_E_PARA;
    const auto &resourceRequest = *static_cast<const hcomm::CcuResReq *>(request);
    auto &handle = *static_cast<hcomm::CcuResHandle *>(resourceHandleData);
    return ToCcu(hcomm::CcuDevMgrImp::AllocResHandle(deviceLogicId, resourceRequest, handle));
}

extern "C" uint32_t HcommCcuQueryResource(
    int32_t deviceLogicId, void *resourceHandle, void *repository, uint32_t repositorySize)
{
    if (resourceHandle == nullptr || repository == nullptr)
        return CCU_E_PTR;
    if (repositorySize != sizeof(hcomm::CcuResRepository))
        return CCU_E_PARA;
    if (!IsAligned(repository, alignof(hcomm::CcuResRepository)))
        return CCU_E_PARA;
    return ToCcu(hcomm::CcuDevMgrImp::GetResource(
        deviceLogicId, resourceHandle, *static_cast<hcomm::CcuResRepository *>(repository)));
}

extern "C" uint32_t HcommCcuReleaseResource(int32_t deviceLogicId, void *resourceHandle)
{
    if (resourceHandle == nullptr)
        return CCU_E_PTR;
    return ToCcu(hcomm::CcuDevMgrImp::ReleaseResHandle(deviceLogicId, resourceHandle));
}

extern "C" uint32_t HcommCcuAllocInstruction(
    int32_t deviceLogicId, uint32_t dieId, uint32_t count, void *instructionInfo, uint32_t instructionInfoSize)
{
    if (instructionInfo == nullptr)
        return CCU_E_PTR;
    if (instructionInfoSize != sizeof(hcomm::ResInfo))
        return CCU_E_PARA;
    if (!IsAligned(instructionInfo, alignof(hcomm::ResInfo)))
        return CCU_E_PARA;
    return ToCcu(hcomm::CcuDevMgrImp::AllocIns(
        deviceLogicId, static_cast<uint8_t>(dieId), count, *static_cast<hcomm::ResInfo *>(instructionInfo)));
}

extern "C" uint32_t HcommCcuReleaseInstruction(
    int32_t deviceLogicId, uint32_t dieId, const void *instructionInfo, uint32_t instructionInfoSize)
{
    if (instructionInfo == nullptr)
        return CCU_E_PTR;
    if (instructionInfoSize != sizeof(hcomm::ResInfo))
        return CCU_E_PARA;
    if (!IsAligned(instructionInfo, alignof(hcomm::ResInfo)))
        return CCU_E_PARA;
    return ToCcu(hcomm::CcuDevMgrImp::ReleaseIns(deviceLogicId, static_cast<uint8_t>(dieId),
        *static_cast<const hcomm::ResInfo *>(instructionInfo)));
}

extern "C" uint32_t HcommCcuSubmitInstruction(uint32_t deviceLogicId, uint32_t dieId,
    uint32_t startInstructionId, const void *instructions, uint64_t size)
{
    return SubmitInstruction(deviceLogicId, dieId, startInstructionId, instructions, size);
}

HcclResult HcommCcuChannelSnapshotUpsert(ChannelHandle channelHandle)
{
    CcuResult status = CCU_E_NOT_INITIALIZED;
    const auto *dataPlane = PrepareAscCommCcuDataPlane(&status);
    if (dataPlane == nullptr)
        return static_cast<HcclResult>(status);
    if (dataPlane->upsertChannel == nullptr)
        return HCCL_E_NOT_SUPPORT;

    void *channelPointer = nullptr;
    CHK_RET(static_cast<HcclResult>(HcommChannelGet(channelHandle, &channelPointer)));
    auto *channel = dynamic_cast<hcomm::CcuUrmaChannel *>(static_cast<hcomm::Channel *>(channelPointer));
    CHK_PTR_NULL(channel);
    uint32_t entryCount = 0;
    CHK_RET(channel->GetNotifyNum(&entryCount));
    std::vector<AscCommCcuChannelEntry> entries(entryCount);
    for (uint32_t index = 0; index < entryCount; ++index) {
        CHK_RET(channel->GetLocCkeByIndex(index, entries[index].localCkeId));
        CHK_RET(channel->GetLocXnByIndex(index, entries[index].localXnId));
        CHK_RET(channel->GetRmtCkeByIndex(index, entries[index].remoteCkeId));
        CHK_RET(channel->GetRmtXnByIndex(index, entries[index].remoteXnId));
    }

    AscCommCcuChannelSnapshot snapshot{};
    snapshot.abiVersion = ASCCOMM_CCU_DATAPLANE_ABI_VERSION;
    snapshot.structSize = sizeof(snapshot);
    snapshot.dieId = channel->GetDieId();
    snapshot.channelId = channel->GetChannelId();
    snapshot.entryCount = entryCount;
    snapshot.entries = entries.data();
    CHK_RET(channel->GetRmtBuffer(
        snapshot.remoteAddress, snapshot.remoteSize, snapshot.remoteTokenId, snapshot.remoteTokenValue));
    return static_cast<HcclResult>(dataPlane->upsertChannel(channelHandle, &snapshot));
}

void HcommCcuChannelSnapshotRemove(ChannelHandle channelHandle)
{
    const auto *dataPlane = PrepareAscCommCcuDataPlane();
    if (dataPlane != nullptr && dataPlane->removeChannel != nullptr) {
        (void)dataPlane->removeChannel(channelHandle);
    }
}

extern "C" CcuResult HcommCcuInsCreateLegacy(
    const void *resDesc, uint32_t descNum, CcuInsHandle *insHandle)
{
    if (resDesc == nullptr || insHandle == nullptr)
        return CCU_E_PTR;
    if (!IsAligned(resDesc, alignof(CcuResDesc)) || !IsAligned(insHandle, alignof(CcuInsHandle)))
        return CCU_E_PARA;
    if (descNum != 1)
        return CCU_E_PARA;
    const auto *description = static_cast<const CcuResDesc *>(resDesc);
    if (description->dieId != hcomm::CCU_MAX_IODIE_NUM)
        return CCU_E_PARA;

    CcuResult loadStatus = CCU_E_NOT_INITIALIZED;
    const auto *dataPlane = PrepareAscCommCcuDataPlane(&loadStatus);
    if (dataPlane == nullptr)
        return loadStatus;
    if (dataPlane->instanceCreate == nullptr) {
        return CCU_E_NOT_SUPPORT;
    }

    const uint32_t deviceLogicId = HcclGetThreadDeviceId();
    auto feature = std::unique_ptr<FeatureHolder>(new (std::nothrow) FeatureHolder());
    if (feature == nullptr)
        return CCU_E_PTR;
    feature->deviceLogicId = deviceLogicId;
    CCU_CHK_RET(hcomm::CcuInitFeature(deviceLogicId, feature->driver));
    feature->initialized = true;

    AscCommCcuInstanceCreateParam param{};
    param.abiVersion = ASCCOMM_CCU_DATAPLANE_ABI_VERSION;
    param.structSize = sizeof(param);
    param.deviceLogicId = deviceLogicId;
    param.instanceType = static_cast<uint32_t>(description->insType);
    param.hostServices = &HOST_SERVICES;
    CCU_CHK_RET(PopulateStaticSnapshot(deviceLogicId, param));

    CCU_CHK_RET(static_cast<CcuResult>(dataPlane->instanceCreate(&param, insHandle)));

    try {
        std::lock_guard<std::mutex> lock(g_instanceMutex);
        g_instanceFeatures[*insHandle] = std::move(feature);
    } catch (const std::bad_alloc &) {
        (void)dataPlane->instanceDestroy(*insHandle, deviceLogicId);
        return CCU_E_PTR;
    }
    return CCU_SUCCESS;
}

extern "C" CcuResult HcommCcuInsDestroyLegacy(CcuInsHandle insHandle, int32_t deviceLogicId)
{
    CcuResult loadStatus = CCU_E_NOT_INITIALIZED;
    const auto *dataPlane = PrepareAscCommCcuDataPlane(&loadStatus);
    if (dataPlane == nullptr)
        return loadStatus;
    if (dataPlane->instanceDestroy == nullptr)
        return CCU_E_NOT_SUPPORT;
    const int32_t threadDevice = HcclGetThreadDeviceId();
    const bool changedDevice = threadDevice != deviceLogicId;
    if (changedDevice) {
        CcuResult setResult = ToCcu(hrtSetDevice(deviceLogicId));
        if (setResult != CCU_SUCCESS)
            return setResult;
    }
    CcuResult result = static_cast<CcuResult>(
        dataPlane->instanceDestroy(insHandle, static_cast<uint32_t>(deviceLogicId)));
    std::unique_ptr<FeatureHolder> feature;
    {
        std::lock_guard<std::mutex> lock(g_instanceMutex);
        auto iter = g_instanceFeatures.find(insHandle);
        if (iter != g_instanceFeatures.end()) {
            feature = std::move(iter->second);
            g_instanceFeatures.erase(iter);
        }
    }
    feature.reset();
    if (changedDevice) {
        CcuResult restoreResult = ToCcu(hrtSetDevice(threadDevice));
        if (result == CCU_SUCCESS)
            result = restoreResult;
    }
    return result;
}
