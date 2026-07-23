/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hcomm_team_mgr.h"
#include "hcomm_team_c_adpt.h"

#include <cstdlib>

#include "log.h"
#include "adapter_rts_common.h"
#include "securec.h"

namespace hcomm {

HcommTeamMgr &HcommTeamMgr::GetInstance()
{
    static HcommTeamMgr instance;
    return instance;
}

HcommTeamMgr::~HcommTeamMgr()
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto &pair : teams_) {
        if (pair.second != nullptr) {
            FreeTeamResources(pair.second.get());
        }
    }
    teams_.clear();
    for (auto &pair : windows_) {
        if (pair.second != nullptr) {
            FreeWindowResources(pair.second.get());
        }
    }
    windows_.clear();
    windowToTeamMap_.clear();
}

TeamEntry *HcommTeamMgr::FindTeamByHandle(HcommTeamHandle handle)
{
    auto it = teams_.find(handle);
    if (it == teams_.end()) {
        HCCL_ERROR("[FindTeamByHandle] team handle[%p] not found", handle);
        return nullptr;
    }
    return it->second.get();
}

WindowEntry *HcommTeamMgr::FindWindowByHandle(HcommWindowHandle handle)
{
    auto it = windows_.find(handle);
    if (it == windows_.end()) {
        HCCL_ERROR("[FindWindowByHandle] window handle[%p] not found", handle);
        return nullptr;
    }
    return it->second.get();
}

HcclResult HcommTeamMgr::SyncTeamToDevice(TeamEntry *entry)
{
    if (entry->devTeam == nullptr) {
        HCCL_ERROR("[SyncTeamToDevice] devTeam is null");
        return HCCL_E_INTERNAL;
    }
    return hrtMemSyncCopy(entry->devTeam, sizeof(HcommTeam), &entry->hostTeam, sizeof(HcommTeam),
        HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
}

HcclResult HcommTeamMgr::SyncWindowToDevice(WindowEntry *entry)
{
    if (entry->devWindow == nullptr) {
        HCCL_ERROR("[SyncWindowToDevice] devWindow is null");
        return HCCL_E_INTERNAL;
    }
    return hrtMemSyncCopy(entry->devWindow, sizeof(HcommWindow), &entry->hostWindow, sizeof(HcommWindow),
        HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
}

HcclResult HcommTeamMgr::AllocAndCopyWorldTeamIds(TeamEntry *entry, const uint32_t *src,
                                                     uint32_t memberNum)
{
    void *devPtr = nullptr;
    HcclResult ret = hrtMalloc(&devPtr, static_cast<uint64_t>(memberNum * sizeof(uint32_t)));
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[AllocAndCopyWorldTeamIds] hrtMalloc failed, ret[%d]", ret), ret);

    ret = hrtMemSyncCopy(devPtr, static_cast<uint64_t>(memberNum * sizeof(uint32_t)),
        src, static_cast<uint64_t>(memberNum * sizeof(uint32_t)),
        HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocAndCopyWorldTeamIds] hrtMemSyncCopy failed, ret[%d]", ret);
        (void)hrtFree(devPtr);
        return ret;
    }

    entry->devWorldTeamIds = devPtr;
    entry->hostTeam.worldTeamIds = static_cast<uint32_t *>(devPtr);

    entry->hostWorldTeamIds = static_cast<uint32_t *>(malloc(memberNum * sizeof(uint32_t)));
    if (entry->hostWorldTeamIds == nullptr) {
        HCCL_ERROR("[AllocAndCopyWorldTeamIds] malloc hostWorldTeamIds failed");
        (void)hrtFree(devPtr);
        entry->devWorldTeamIds = nullptr;
        entry->hostTeam.worldTeamIds = nullptr;
        return HCCL_E_PTR;
    }
    errno_t memRet = memcpy_s(entry->hostWorldTeamIds, memberNum * sizeof(uint32_t),
        src, memberNum * sizeof(uint32_t));
    if (memRet != EOK) {
        HCCL_ERROR("[AllocAndCopyWorldTeamIds] memcpy_s hostWorldTeamIds failed, ret[%d]", memRet);
        free(entry->hostWorldTeamIds);
        entry->hostWorldTeamIds = nullptr;
        (void)hrtFree(devPtr);
        entry->devWorldTeamIds = nullptr;
        entry->hostTeam.worldTeamIds = nullptr;
        return HCCL_E_INTERNAL;
    }

    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::AllocChannelRows(TeamEntry *entry, std::vector<uint64_t *> &hostRowPtrs)
{
    uint32_t memberNum = entry->hostTeam.memberNum;
    entry->hostChannelNums.resize(memberNum, 0);
    hostRowPtrs.resize(memberNum, nullptr);
    entry->devChannelRows.clear();
    entry->devChannelRows.reserve(memberNum);

    for (uint32_t i = 0; i < memberNum; i++) {
        uint64_t chNum = static_cast<uint64_t>(entry->channelsList[i].size());
        entry->hostChannelNums[i] = chNum;
        if (chNum == 0) {
            hostRowPtrs[i] = nullptr;
            entry->devChannelRows.push_back(nullptr);
            continue;
        }

        void *devRowPtr = nullptr;
        HcclResult ret = hrtMalloc(&devRowPtr, chNum * sizeof(uint64_t));
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[AllocChannelRows] hrtMalloc channels[%u] failed, ret[%d]", i, ret), ret);

        ret = hrtMemSyncCopy(devRowPtr, chNum * sizeof(uint64_t), entry->channelsList[i].data(),
            chNum * sizeof(uint64_t), HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
        if (ret != HCCL_SUCCESS) {
            HCCL_ERROR("[AllocChannelRows] hrtMemSyncCopy channels[%u] failed, ret[%d]", i, ret);
            (void)hrtFree(devRowPtr);
            for (auto &ptr : entry->devChannelRows) {
                if (ptr != nullptr) {
                    (void)hrtFree(ptr);
                }
            }
            entry->devChannelRows.clear();
            return ret;
        }

        hostRowPtrs[i] = static_cast<uint64_t *>(devRowPtr);
        entry->devChannelRows.push_back(devRowPtr);
    }
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::AllocChannelNumsArray(TeamEntry *entry)
{
    uint32_t memberNum = entry->hostTeam.memberNum;
    void *devPtr = nullptr;
    HcclResult ret = hrtMalloc(&devPtr, static_cast<uint64_t>(memberNum * sizeof(uint64_t)));
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocChannelNumsArray] hrtMalloc channelNums failed, ret[%d]", ret);
        return ret;
    }

    ret = hrtMemSyncCopy(devPtr, static_cast<uint64_t>(memberNum * sizeof(uint64_t)),
        entry->hostChannelNums.data(), static_cast<uint64_t>(memberNum * sizeof(uint64_t)),
        HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocChannelNumsArray] hrtMemSyncCopy channelNums failed, ret[%d]", ret);
        (void)hrtFree(devPtr);
        return ret;
    }
    entry->devChannelNums = devPtr;
    entry->hostTeam.channelNumPerMember = static_cast<uint64_t *>(devPtr);
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::AllocChannelsPtrArray(TeamEntry *entry, const std::vector<uint64_t *> &hostRowPtrs)
{
    uint32_t memberNum = entry->hostTeam.memberNum;
    void *devPtr = nullptr;
    HcclResult ret = hrtMalloc(&devPtr, static_cast<uint64_t>(memberNum * sizeof(uint64_t *)));
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocChannelsPtrArray] hrtMalloc channels array failed, ret[%d]", ret);
        return ret;
    }

    ret = hrtMemSyncCopy(devPtr, static_cast<uint64_t>(memberNum * sizeof(uint64_t *)),
        hostRowPtrs.data(), static_cast<uint64_t>(memberNum * sizeof(uint64_t *)),
        HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocChannelsPtrArray] hrtMemSyncCopy channels array failed, ret[%d]", ret);
        (void)hrtFree(devPtr);
        return ret;
    }
    entry->devChannels = devPtr;
    entry->hostTeam.channels = static_cast<uint64_t **>(devPtr);
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::AllocAndCopyChannels(TeamEntry *entry)
{
    uint32_t memberNum = entry->hostTeam.memberNum;
    if (memberNum == 0 || entry->channelsList.empty()) {
        return HCCL_SUCCESS;
    }

    FreeDeviceChannels(entry);

    std::vector<uint64_t *> hostRowPtrs;
    HcclResult ret = AllocChannelRows(entry, hostRowPtrs);
    if (ret != HCCL_SUCCESS) {
        return ret;
    }

    ret = AllocChannelNumsArray(entry);
    if (ret != HCCL_SUCCESS) {
        FreeDeviceChannels(entry);
        return ret;
    }

    ret = AllocChannelsPtrArray(entry, hostRowPtrs);
    if (ret != HCCL_SUCCESS) {
        FreeDeviceChannels(entry);
        return ret;
    }

    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::AllocAndCopyRemoteMems(TeamEntry *entry, const CommMem *src,
                                                    uint32_t memberNum)
{
    if (entry->devRemoteMems != nullptr) {
        (void)hrtFree(entry->devRemoteMems);
        entry->devRemoteMems = nullptr;
    }
    if (entry->hostRemoteMems != nullptr) {
        free(entry->hostRemoteMems);
        entry->hostRemoteMems = nullptr;
    }

    // 防御：memberNum == 0 时仅清空 workspace 远端字段，不分配（正常路径下 remoteMemNum == memberNum >= 1）。
    if (memberNum == 0) {
        entry->hostTeam.workspace.remoteMems = nullptr;
        entry->hostTeam.workspace.remoteMemNum = 0;
        return HCCL_SUCCESS;
    }

    entry->hostRemoteMems = static_cast<CommMem *>(calloc(memberNum, sizeof(CommMem)));
    CHK_SMART_PTR_NULL(entry->hostRemoteMems);
    errno_t memRet = memcpy_s(entry->hostRemoteMems, memberNum * sizeof(CommMem),
        src, memberNum * sizeof(CommMem));
    if (memRet != EOK) {
        HCCL_ERROR("[AllocAndCopyRemoteMems] memcpy_s failed, ret[%d]", memRet);
        free(entry->hostRemoteMems);
        entry->hostRemoteMems = nullptr;
        return HCCL_E_INTERNAL;
    }

    void *devPtr = nullptr;
    HcclResult ret = hrtMalloc(&devPtr, static_cast<uint64_t>(memberNum * sizeof(CommMem)));
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[AllocAndCopyRemoteMems] hrtMalloc failed, ret[%d]", ret), ret);

    ret = hrtMemSyncCopy(devPtr, static_cast<uint64_t>(memberNum * sizeof(CommMem)),
        src, static_cast<uint64_t>(memberNum * sizeof(CommMem)),
        HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocAndCopyRemoteMems] hrtMemSyncCopy failed, ret[%d]", ret);
        (void)hrtFree(devPtr);
        return ret;
    }

    entry->devRemoteMems = devPtr;
    entry->hostTeam.workspace.remoteMems = static_cast<CommMem *>(devPtr);
    entry->hostTeam.workspace.remoteMemNum = memberNum;
    return HCCL_SUCCESS;
}

void HcommTeamMgr::FreeDeviceChannels(TeamEntry *entry)
{
    for (auto &ptr : entry->devChannelRows) {
        if (ptr != nullptr) {
            (void)hrtFree(ptr);
        }
    }
    entry->devChannelRows.clear();

    if (entry->devChannels != nullptr) {
        (void)hrtFree(entry->devChannels);
        entry->devChannels = nullptr;
    }
    if (entry->devChannelNums != nullptr) {
        (void)hrtFree(entry->devChannelNums);
        entry->devChannelNums = nullptr;
    }
    entry->hostTeam.channels = nullptr;
    entry->hostTeam.channelNumPerMember = nullptr;
}

void HcommTeamMgr::FreeTeamResources(TeamEntry *entry)
{
    if (entry->devRemoteMems != nullptr) {
        (void)hrtFree(entry->devRemoteMems);
        entry->devRemoteMems = nullptr;
    }
    if (entry->hostRemoteMems != nullptr) {
        free(entry->hostRemoteMems);
        entry->hostRemoteMems = nullptr;
    }

    FreeDeviceChannels(entry);

    if (entry->devWorldTeamIds != nullptr) {
        (void)hrtFree(entry->devWorldTeamIds);
        entry->devWorldTeamIds = nullptr;
    }
    if (entry->hostWorldTeamIds != nullptr) {
        free(entry->hostWorldTeamIds);
        entry->hostWorldTeamIds = nullptr;
    }

    if (entry->hostTeam.workspace.shadowMem.addr != nullptr) {
        (void)hrtFree(entry->hostTeam.workspace.shadowMem.addr);
        entry->hostTeam.workspace.shadowMem.addr = nullptr;
        entry->hostTeam.workspace.shadowMem.size = 0;
    }

    if (entry->devTeam != nullptr) {
        (void)hrtFree(entry->devTeam);
        entry->devTeam = nullptr;
    }

    entry->channelsList.clear();
    entry->hostChannelNums.clear();
}

void HcommTeamMgr::FreeWindowResources(WindowEntry *entry)
{
    if (entry->devMems != nullptr) {
        (void)hrtFree(entry->devMems);
        entry->devMems = nullptr;
    }
    if (entry->hostMems != nullptr) {
        free(entry->hostMems);
        entry->hostMems = nullptr;
    }
    if (entry->devWindow != nullptr) {
        (void)hrtFree(entry->devWindow);
        entry->devWindow = nullptr;
    }
}

HcclResult HcommTeamMgr::ValidateSubTeam(TeamEntry *worldEntry, const HcommTeamCreateDesc *desc)
{
    if (worldEntry == nullptr) {
        return HCCL_SUCCESS;
    }
    CHK_PRT_RET(desc->memberNum > worldEntry->hostTeam.memberNum,
        HCCL_ERROR("[TeamCreate] sub team memberNum[%u] > world team memberNum[%u]",
            desc->memberNum, worldEntry->hostTeam.memberNum), HCCL_E_PARA);

    uint32_t worldMemberNum = worldEntry->hostTeam.memberNum;
    for (uint32_t i = 0; i < desc->memberNum; i++) {
        CHK_PRT_RET(desc->worldMemberIds[i] >= worldMemberNum,
            HCCL_ERROR("[TeamCreate] worldMemberIds[%u]=%u >= world team memberNum[%u]",
                i, desc->worldMemberIds[i], worldMemberNum), HCCL_E_PARA);
    }
    return HCCL_SUCCESS;
}

void HcommTeamMgr::InitTeamEntry(TeamEntry *entry, const HcommTeamCreateDesc *desc,
                                    HcommTeamHandle worldTeam)
{
    entry->hostTeam.memberNum = desc->memberNum;
    entry->hostTeam.selfMemberId = desc->selfMemberId;
    entry->hostTeam.netLayer = desc->netLayer;
    entry->hostTeam.engine = COMM_ENGINE_RESERVED;
    entry->workSpaceRequirement = desc->requirement;
    entry->workspaceSize = static_cast<uint64_t>(desc->requirement.signalCount
        + desc->requirement.counterCount + desc->requirement.barrierCount)
        * sizeof(uint64_t) * desc->memberNum;
    // entry->hostTeam.workspace.workSpaceRequirement = desc->requirement;
    entry->hostTeam.workspace.signalCount = desc->requirement.signalCount;
    entry->hostTeam.workspace.counterCount = desc->requirement.counterCount;
    entry->hostTeam.workspace.barrierCount = desc->requirement.barrierCount;
    entry->hostTeam.workspace.workspaceSize = entry->workspaceSize;

    if (worldTeam != nullptr) {
        entry->worldTeamHandle = worldTeam;
        entry->isSubTeam = true;
    }
}

HcclResult HcommTeamMgr::AllocAndSyncTeam(TeamEntry *entry, const HcommTeamCreateDesc *desc)
{
    HcclResult ret = AllocAndCopyWorldTeamIds(entry, desc->worldMemberIds, desc->memberNum);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocAndSyncTeam] AllocAndCopyWorldTeamIds failed");
        FreeTeamResources(entry);
        return ret;
    }

    void *devTeamPtr = nullptr;
    ret = hrtMalloc(&devTeamPtr, static_cast<uint64_t>(sizeof(HcommTeam)));
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocAndSyncTeam] hrtMalloc devTeam failed, ret[%d]", ret);
        FreeTeamResources(entry);
        return ret;
    }
    entry->devTeam = devTeamPtr;

    ret = SyncTeamToDevice(entry);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocAndSyncTeam] SyncTeamToDevice failed, ret[%d]", ret);
        FreeTeamResources(entry);
        return ret;
    }
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::TeamCreate(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc,
                                       HcommTeamHandle *team, uint64_t *outWorkSpaceSize)
{
    TeamEntry *worldEntry = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (worldTeam != nullptr) {
            worldEntry = FindTeamByHandle(worldTeam);
            CHK_PRT_RET(worldEntry == nullptr,
                HCCL_ERROR("[TeamCreate] worldTeam handle[%p] not found", worldTeam), HCCL_E_PARA);
        }
    }

    HcclResult ret = ValidateSubTeam(worldEntry, desc);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[TeamCreate] ValidateSubTeam failed"), ret);

    auto entry = std::make_unique<TeamEntry>();
    InitTeamEntry(entry.get(), desc, worldTeam);

    ret = AllocAndSyncTeam(entry.get(), desc);
    CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[TeamCreate] AllocAndSyncTeam failed"), ret);

    *outWorkSpaceSize = entry->workspaceSize;
    HcommTeamHandle teamHandle = entry->devTeam;
    *team = teamHandle;

    uint64_t wsSize = entry->workspaceSize;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        teams_[teamHandle] = std::move(entry);
    }

    HCCL_INFO("[TeamCreate] team created, memberNum[%u], selfMemberId[%u], "
        "netLayer[%u], workspaceSize[%llu], isSubTeam[%d], devTeam[%p]",
        desc->memberNum, desc->selfMemberId, desc->netLayer,
        static_cast<unsigned long long>(wsSize),
        static_cast<int32_t>(worldTeam != nullptr), teamHandle);

    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::TeamDestroy(HcommTeamHandle team)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = teams_.find(team);
    CHK_PRT_RET(it == teams_.end(),
        HCCL_ERROR("[TeamDestroy] team handle[%p] not found", team), HCCL_E_PARA);

    FreeTeamResources(it->second.get());
    teams_.erase(it);

    HCCL_INFO("[TeamDestroy] team[%p] destroyed", team);
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::WindowRegister(HcommTeamHandle team, HcommWindowHandle *handle)
{
    auto winEntry = std::make_unique<WindowEntry>();
    winEntry->teamHandle = team;

    void *devWindowPtr = nullptr;
    HcclResult ret = hrtMalloc(&devWindowPtr, static_cast<uint64_t>(sizeof(HcommWindow)));
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[WindowRegister] hrtMalloc devWindow failed, ret[%d]", ret), ret);
    winEntry->devWindow = devWindowPtr;

    ret = SyncWindowToDevice(winEntry.get());
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[WindowRegister] SyncWindowToDevice failed, ret[%d]", ret);
        FreeWindowResources(winEntry.get());
        return ret;
    }

    HcommWindowHandle winHandle = devWindowPtr;
    *handle = winHandle;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        windowToTeamMap_[winHandle] = team;
        windows_[winHandle] = std::move(winEntry);
    }

    HCCL_INFO("[WindowRegister] window created, devWindow[%p]", devWindowPtr);
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::AllocAndCopyWindowMems(WindowEntry *winEntry, uint64_t memberNum,
                                                    const CommMem *src)
{
    winEntry->hostMems = static_cast<CommMem *>(calloc(memberNum, sizeof(CommMem)));
    CHK_SMART_PTR_NULL(winEntry->hostMems);
    errno_t memRet = memcpy_s(winEntry->hostMems, memberNum * sizeof(CommMem),
        src, memberNum * sizeof(CommMem));
    if (memRet != EOK) {
        HCCL_ERROR("[AllocAndCopyWindowMems] memcpy_s hostMems failed, ret[%d]", memRet);
        free(winEntry->hostMems);
        winEntry->hostMems = nullptr;
        return HCCL_E_INTERNAL;
    }

    void *devMemsPtr = nullptr;
    HcclResult ret = hrtMalloc(&devMemsPtr, static_cast<uint64_t>(memberNum * sizeof(CommMem)));
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocAndCopyWindowMems] hrtMalloc devMems failed, ret[%d]", ret);
        free(winEntry->hostMems);
        winEntry->hostMems = nullptr;
        return ret;
    }

    ret = hrtMemSyncCopy(devMemsPtr, static_cast<uint64_t>(memberNum * sizeof(CommMem)),
        src, static_cast<uint64_t>(memberNum * sizeof(CommMem)),
        HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocAndCopyWindowMems] hrtMemSyncCopy devMems failed, ret[%d]", ret);
        (void)hrtFree(devMemsPtr);
        free(winEntry->hostMems);
        winEntry->hostMems = nullptr;
        return ret;
    }
    winEntry->devMems = devMemsPtr;
    winEntry->hostWindow.mems = static_cast<CommMem *>(devMemsPtr);
    winEntry->hostWindow.memsNum = memberNum;
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::MergeWindowMems(WindowEntry *winEntry, uint64_t memberNum, const CommMem *src)
{
    // 后续累加 bind：仅用 src 中非空槽（addr != nullptr）覆盖 hostMems 对应下标，跳过空槽避免覆盖他人已填槽。
    // 维度必须与首次分配一致（均为 worldTeam memberNum）。
    CHK_PRT_RET(winEntry->hostMems == nullptr || winEntry->devMems == nullptr,
        HCCL_ERROR("[MergeWindowMems] hostMems or devMems is null, not allocated yet"), HCCL_E_INTERNAL);
    CHK_PRT_RET(memberNum != winEntry->hostWindow.memsNum,
        HCCL_ERROR("[MergeWindowMems] memberNum[%llu] != memsNum[%llu], dimension mismatch",
            static_cast<unsigned long long>(memberNum),
            static_cast<unsigned long long>(winEntry->hostWindow.memsNum)), HCCL_E_PARA);

    for (uint64_t i = 0; i < memberNum; i++) {
        if (src[i].addr != nullptr) {
            winEntry->hostMems[i] = src[i];
        }
    }

    // 重新把 hostMems 整块 sync 到 devMems
    HcclResult ret = hrtMemSyncCopy(winEntry->devMems, static_cast<uint64_t>(memberNum * sizeof(CommMem)),
        winEntry->hostMems, static_cast<uint64_t>(memberNum * sizeof(CommMem)),
        HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[MergeWindowMems] hrtMemSyncCopy devMems failed, ret[%d]", ret), ret);
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::BindWindow(HcommTeamHandle team, HcommWindowHandle handle,
                                      const HcommTeamBindWindowDesc *desc)
{
    WindowEntry *winEntry = nullptr;
    TeamEntry *teamEntry = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        winEntry = FindWindowByHandle(handle);
        CHK_PRT_RET(winEntry == nullptr,
            HCCL_ERROR("[BindWindow] window handle[%p] not found", handle), HCCL_E_PARA);
        teamEntry = FindTeamByHandle(team);
        CHK_PRT_RET(teamEntry == nullptr,
            HCCL_ERROR("[BindWindow] team handle[%p] not found", team), HCCL_E_PARA);
    }

    // window.mems 维度为 worldTeam memberNum，与发起 bind 的 team memberNum 无关，故不校验 desc->memberNum 与
    // team memberNum 相等。team 参数仅用于存在性校验。
    (void)teamEntry;
    // 支持多 team 累加 bind：首次分配 worldMemberNum 大小的 mems，后续按非空槽合并。
    HcclResult ret;
    if (winEntry->hostMems == nullptr) {
        ret = AllocAndCopyWindowMems(winEntry, desc->memberNum, desc->mems);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[BindWindow] AllocAndCopyWindowMems failed"), ret);
    } else {
        ret = MergeWindowMems(winEntry, desc->memberNum, desc->mems);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[BindWindow] MergeWindowMems failed"), ret);
    }

    ret = SyncWindowToDevice(winEntry);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[BindWindow] SyncWindowToDevice failed, ret[%d]", ret);
        return ret;
    }

    HCCL_INFO("[BindWindow] window bound, devWindow[%p], bindType[%d], memberNum[%llu], devMems[%p]",
        winEntry->devWindow, static_cast<int32_t>(desc->bindType),
        static_cast<unsigned long long>(desc->memberNum), winEntry->devMems);
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::WindowDestroy(HcommWindowHandle handle)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = windows_.find(handle);
    CHK_PRT_RET(it == windows_.end(),
        HCCL_ERROR("[WindowDestroy] window handle[%p] not found", handle), HCCL_E_PARA);

    FreeWindowResources(it->second.get());
    windowToTeamMap_.erase(handle);
    windows_.erase(it);

    HCCL_INFO("[WindowDestroy] window[%p] destroyed", handle);
    return HCCL_SUCCESS;
}

void HcommTeamMgr::MergeChannelLists(TeamEntry *entry, const HcommTeamBindChannelsDesc *desc,
                                        std::vector<std::vector<uint64_t>> &newChannels)
{
    if (entry->channelsList.empty()) {
        newChannels.resize(entry->hostTeam.memberNum);
    } else {
        newChannels = entry->channelsList;
    }

    for (uint32_t i = 0; i < entry->hostTeam.memberNum; i++) {
        uint64_t chNum = desc->channelNumPerMember[i];
        uint64_t *chSrc = desc->channelsByMemberId[i];
        for (uint64_t j = 0; j < chNum; j++) {
            newChannels[i].push_back(chSrc[j]);
        }
    }
}

HcclResult HcommTeamMgr::BindChannels(HcommTeamHandle team, const HcommTeamBindChannelsDesc *desc)
{
    TeamEntry *entry = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        entry = FindTeamByHandle(team);
        CHK_PRT_RET(entry == nullptr,
            HCCL_ERROR("[BindChannels] team handle[%p] not found", team), HCCL_E_PARA);
    }

    CHK_PRT_RET(desc->memberNum != entry->hostTeam.memberNum,
        HCCL_ERROR("[BindChannels] memberNum[%u] != team memberNum[%u]",
            desc->memberNum, entry->hostTeam.memberNum), HCCL_E_PARA);

    for (uint32_t i = 0; i < entry->hostTeam.memberNum; i++) {
        // self member 不建到自己的 channel，channelNumPerMember[i]==0 合法；仅当声明了 channelNum>0
        // 但 channelsByMemberId[i] 为空时才视为非法。
        CHK_PRT_RET(desc->channelNumPerMember[i] != 0 && desc->channelsByMemberId[i] == nullptr,
            HCCL_ERROR("[BindChannels] member[%u] channelNum[%llu] > 0 but channels is null",
                i, static_cast<unsigned long long>(desc->channelNumPerMember[i])), HCCL_E_PARA);
    }

    std::vector<std::vector<uint64_t>> newChannels;
    MergeChannelLists(entry, desc, newChannels);

    std::vector<std::vector<uint64_t>> oldChannels = std::move(entry->channelsList);
    entry->channelsList = std::move(newChannels);

    HcclResult ret = AllocAndCopyChannels(entry);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[BindChannels] AllocAndCopyChannels failed, rolling back");
        entry->channelsList = std::move(oldChannels);
        return ret;
    }

    ret = SyncTeamToDevice(entry);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[BindChannels] SyncTeamToDevice failed");
        return ret;
    }

    HCCL_INFO("[BindChannels] channels appended and synced, memberNum[%u], isSubTeam[%d]",
        entry->hostTeam.memberNum, static_cast<int32_t>(entry->isSubTeam));
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::BindWorkSpace(HcommTeamHandle team, const HcommTeamBindWorkSpaceDesc *desc)
{
    TeamEntry *entry = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        entry = FindTeamByHandle(team);
        CHK_PRT_RET(entry == nullptr,
            HCCL_ERROR("[BindWorkSpace] team handle[%p] not found", team), HCCL_E_PARA);
    }

    // remoteMems 数组下标为 team memberId，长度=memberNum：selfMemberId 槽为本地 workspace 内存，其余为 peer 远端。
    // 因此 remoteMemNum 必须等于 memberNum。
    CHK_PRT_RET(desc->remoteMemNum != entry->hostTeam.memberNum,
        HCCL_ERROR("[BindWorkSpace] remoteMemNum[%llu] != memberNum[%u]",
            static_cast<unsigned long long>(desc->remoteMemNum), entry->hostTeam.memberNum),
        HCCL_E_PARA);

    HcclResult ret = AllocAndCopyRemoteMems(entry, desc->remoteMems, static_cast<uint32_t>(desc->remoteMemNum));
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[BindWorkSpace] AllocAndCopyRemoteMems failed"), ret);

    // 申请shadowMem内存。重复 bind 时先释放旧 shadowMem，避免覆盖泄漏
    if (entry->hostTeam.workspace.shadowMem.addr != nullptr) {
        (void)hrtFree(entry->hostTeam.workspace.shadowMem.addr);
        entry->hostTeam.workspace.shadowMem.addr = nullptr;
        entry->hostTeam.workspace.shadowMem.size = 0;
    }
    void *devShadowMemPtr = nullptr;
    uint64_t shadowMemSize = entry->hostTeam.workspace.workspaceSize;
    ret = hrtMalloc(&devShadowMemPtr, shadowMemSize);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[BindWorkSpace] hrtMalloc shadowMem failed, size[%llu] ret[%d]",
            static_cast<unsigned long long>(shadowMemSize), ret);
        return ret;
    }
    entry->hostTeam.workspace.shadowMem.type = COMM_MEM_TYPE_DEVICE;
    entry->hostTeam.workspace.shadowMem.addr = devShadowMemPtr;
    entry->hostTeam.workspace.shadowMem.size = shadowMemSize;

    ret = SyncTeamToDevice(entry);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[BindWorkSpace] SyncTeamToDevice failed"), ret);

    HCCL_INFO("[BindWorkSpace] workspace bound, remoteMemNum[%llu]",
        static_cast<unsigned long long>(entry->hostTeam.workspace.remoteMemNum));
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::GetWorldTeamIds(HcommTeamHandle team, uint32_t **worldTeamIds,
                                            uint32_t *memberNum)
{
    std::lock_guard<std::mutex> lock(mutex_);
    TeamEntry *entry = FindTeamByHandle(team);
    CHK_PRT_RET(entry == nullptr,
        HCCL_ERROR("[GetWorldTeamIds] team handle[%p] not found", team), HCCL_E_PARA);

    *worldTeamIds = entry->hostWorldTeamIds;
    *memberNum = entry->hostTeam.memberNum;
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::GetNetLayer(HcommTeamHandle team, uint32_t *netLayer)
{
    std::lock_guard<std::mutex> lock(mutex_);
    TeamEntry *entry = FindTeamByHandle(team);
    CHK_PRT_RET(entry == nullptr,
        HCCL_ERROR("[GetNetLayer] team handle[%p] not found", team), HCCL_E_PARA);

    *netLayer = entry->hostTeam.netLayer;
    return HCCL_SUCCESS;
}

} // namespace hcomm
