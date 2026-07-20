/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hcomm_team_mgr.h"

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
    for (auto &pair : teams_) {
        if (pair.second != nullptr) {
            FreeTeamResources(pair.second.get());
        }
    }
    teams_.clear();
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

TeamEntry *HcommTeamMgr::FindTeamByWindowHandle(HcommWindowHandle handle)
{
    auto it = windowToTeamMap_.find(handle);
    if (it == windowToTeamMap_.end()) {
        return nullptr;
    }
    return FindTeamByHandle(it->second);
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

HcclResult HcommTeamMgr::AllocAndCopyChannels(TeamEntry *entry)
{
    uint32_t memberNum = entry->hostTeam.memberNum;
    if (memberNum == 0 || entry->channelsList.empty()) {
        return HCCL_SUCCESS;
    }

    FreeDeviceChannels(entry);

    entry->hostChannelNums.resize(memberNum, 0);
    std::vector<uint64_t *> hostRowPtrs(memberNum, nullptr);
    std::vector<void *> newDevRows;
    newDevRows.reserve(memberNum);

    for (uint32_t i = 0; i < memberNum; i++) {
        uint64_t chNum = static_cast<uint64_t>(entry->channelsList[i].size());
        entry->hostChannelNums[i] = chNum;
        if (chNum == 0) {
            hostRowPtrs[i] = nullptr;
            newDevRows.push_back(nullptr);
            continue;
        }

        void *devRowPtr = nullptr;
        HcclResult ret = hrtMalloc(&devRowPtr, chNum * sizeof(uint64_t));
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[AllocAndCopyChannels] hrtMalloc channels[%u] failed, ret[%d]", i, ret), ret);

        ret = hrtMemSyncCopy(devRowPtr, chNum * sizeof(uint64_t),
            entry->channelsList[i].data(), chNum * sizeof(uint64_t),
            HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
        if (ret != HCCL_SUCCESS) {
            HCCL_ERROR("[AllocAndCopyChannels] hrtMemSyncCopy channels[%u] failed, ret[%d]", i, ret);
            (void)hrtFree(devRowPtr);
            for (auto &ptr : newDevRows) {
                if (ptr != nullptr) {
                    (void)hrtFree(ptr);
                }
            }
            return ret;
        }

        hostRowPtrs[i] = static_cast<uint64_t *>(devRowPtr);
        newDevRows.push_back(devRowPtr);
    }

    entry->devChannelRows = std::move(newDevRows);

    void *devChannelNumsPtr = nullptr;
    HcclResult ret = hrtMalloc(&devChannelNumsPtr, static_cast<uint64_t>(memberNum * sizeof(uint64_t)));
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocAndCopyChannels] hrtMalloc channelNums failed, ret[%d]", ret);
        for (auto &ptr : entry->devChannelRows) {
            if (ptr != nullptr) {
                (void)hrtFree(ptr);
            }
        }
        entry->devChannelRows.clear();
        return ret;
    }

    ret = hrtMemSyncCopy(devChannelNumsPtr, static_cast<uint64_t>(memberNum * sizeof(uint64_t)),
        entry->hostChannelNums.data(), static_cast<uint64_t>(memberNum * sizeof(uint64_t)),
        HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocAndCopyChannels] hrtMemSyncCopy channelNums failed, ret[%d]", ret);
        (void)hrtFree(devChannelNumsPtr);
        for (auto &ptr : entry->devChannelRows) {
            if (ptr != nullptr) {
                (void)hrtFree(ptr);
            }
        }
        entry->devChannelRows.clear();
        return ret;
    }
    entry->devChannelNums = devChannelNumsPtr;
    entry->hostTeam.channelNumPerMember = static_cast<uint64_t *>(devChannelNumsPtr);

    void *devChannelsPtr = nullptr;
    ret = hrtMalloc(&devChannelsPtr, static_cast<uint64_t>(memberNum * sizeof(uint64_t *)));
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocAndCopyChannels] hrtMalloc channels array failed, ret[%d]", ret);
        (void)hrtFree(devChannelNumsPtr);
        entry->devChannelNums = nullptr;
        for (auto &ptr : entry->devChannelRows) {
            if (ptr != nullptr) {
                (void)hrtFree(ptr);
            }
        }
        entry->devChannelRows.clear();
        return ret;
    }

    ret = hrtMemSyncCopy(devChannelsPtr, static_cast<uint64_t>(memberNum * sizeof(uint64_t *)),
        hostRowPtrs.data(), static_cast<uint64_t>(memberNum * sizeof(uint64_t *)),
        HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[AllocAndCopyChannels] hrtMemSyncCopy channels array failed, ret[%d]", ret);
        (void)hrtFree(devChannelsPtr);
        (void)hrtFree(devChannelNumsPtr);
        entry->devChannelNums = nullptr;
        for (auto &ptr : entry->devChannelRows) {
            if (ptr != nullptr) {
                (void)hrtFree(ptr);
            }
        }
        entry->devChannelRows.clear();
        return ret;
    }
    entry->devChannels = devChannelsPtr;
    entry->hostTeam.channels = static_cast<uint64_t **>(devChannelsPtr);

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
    entry->hostTeam.remoteMems = static_cast<CommMem *>(devPtr);
    entry->hostTeam.remoteMemNum = memberNum;
    entry->remoteMemNum = memberNum;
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
    for (auto &winEntry : entry->windows) {
        FreeWindowResources(entry, winEntry);
    }
    entry->windows.clear();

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

    if (entry->devTeam != nullptr) {
        (void)hrtFree(entry->devTeam);
        entry->devTeam = nullptr;
    }

    entry->channelsList.clear();
    entry->hostChannelNums.clear();
}

void HcommTeamMgr::FreeWindowResources(TeamEntry *entry, TeamEntry::WindowEntry &winEntry)
{
    (void)entry;
    if (winEntry.hostWindow != nullptr) {
        windowToTeamMap_.erase(reinterpret_cast<HcommWindowHandle>(winEntry.hostWindow));
        free(winEntry.hostWindow);
        winEntry.hostWindow = nullptr;
    }
}

HcclResult HcommTeamMgr::TeamCreate(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc,
                                      HcommTeamHandle *team, uint64_t *outWorkSpaceSize)
{
    CHK_PTR_NULL(desc);
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(outWorkSpaceSize);
    CHK_PRT_RET(desc->memberNum == 0,
        HCCL_ERROR("[TeamCreate] memberNum is 0"), HCCL_E_PARA);
    CHK_PRT_RET(desc->selfMemberId >= desc->memberNum,
        HCCL_ERROR("[TeamCreate] selfMemberId[%u] >= memberNum[%u]",
            desc->selfMemberId, desc->memberNum), HCCL_E_PARA);
    CHK_PRT_RET(desc->worldMemberIds == nullptr,
        HCCL_ERROR("[TeamCreate] worldMemberIds is null"), HCCL_E_PARA);

    TeamEntry *worldEntry = nullptr;
    if (worldTeam != nullptr) {
        worldEntry = FindTeamByHandle(worldTeam);
        CHK_PRT_RET(worldEntry == nullptr,
            HCCL_ERROR("[TeamCreate] worldTeam handle[%p] not found", worldTeam), HCCL_E_PARA);
        CHK_PRT_RET(desc->memberNum > worldEntry->hostTeam.memberNum,
            HCCL_ERROR("[TeamCreate] sub team memberNum[%u] > world team memberNum[%u]",
                desc->memberNum, worldEntry->hostTeam.memberNum), HCCL_E_PARA);
    }

    auto entry = std::make_unique<TeamEntry>();

    entry->hostTeam.memberNum = desc->memberNum;
    entry->hostTeam.selfMemberId = desc->selfMemberId;
    entry->hostTeam.netLayer = desc->netLayer;
    entry->hostTeam.engine = COMM_ENGINE_RESERVED;
    entry->workSpaceRequirement = desc->requirement;
    entry->workspaceSize = static_cast<uint64_t>(desc->requirement.signalCount
        + desc->requirement.counterCount + desc->requirement.barrierCount)
        * sizeof(uint64_t) * desc->memberNum;

    if (worldTeam != nullptr) {
        entry->worldTeamHandle = worldTeam;
        entry->isSubTeam = true;
    }

    if (entry->isSubTeam) {
        uint32_t worldMemberNum = worldEntry->hostTeam.memberNum;
        for (uint32_t i = 0; i < desc->memberNum; i++) {
            CHK_PRT_RET(desc->worldMemberIds[i] >= worldMemberNum,
                HCCL_ERROR("[TeamCreate] worldMemberIds[%u]=%u >= world team memberNum[%u]",
                    i, desc->worldMemberIds[i], worldMemberNum), HCCL_E_PARA);
        }
    }

    HcclResult ret = AllocAndCopyWorldTeamIds(entry.get(), desc->worldMemberIds, desc->memberNum);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[TeamCreate] AllocAndCopyWorldTeamIds failed");
        FreeTeamResources(entry.get());
        return ret;
    }

    void *devTeamPtr = nullptr;
    ret = hrtMalloc(&devTeamPtr, static_cast<uint64_t>(sizeof(HcommTeam)));
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[TeamCreate] hrtMalloc devTeam failed, ret[%d]", ret);
        FreeTeamResources(entry.get());
        return ret;
    }
    entry->devTeam = devTeamPtr;

    ret = SyncTeamToDevice(entry.get());
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[TeamCreate] SyncTeamToDevice failed, ret[%d]", ret);
        FreeTeamResources(entry.get());
        return ret;
    }

    *outWorkSpaceSize = entry->workspaceSize;
    HcommTeamHandle teamHandle = reinterpret_cast<HcommTeamHandle>(devTeamPtr);
    *team = teamHandle;

    uint64_t wsSize = entry->workspaceSize;
    teams_[teamHandle] = std::move(entry);

    HCCL_INFO("[TeamCreate] team created, memberNum[%u], selfMemberId[%u], "
        "netLayer[%u], workspaceSize[%llu], isSubTeam[%d], devTeam[%p]",
        desc->memberNum, desc->selfMemberId, desc->netLayer,
        static_cast<unsigned long long>(wsSize),
        static_cast<int32_t>(worldTeam != nullptr), devTeamPtr);

    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::TeamDestroy(HcommTeamHandle team)
{
    CHK_PTR_NULL(team);
    auto it = teams_.find(team);
    CHK_PRT_RET(it == teams_.end(),
        HCCL_ERROR("[TeamDestroy] team handle[%p] not found", team), HCCL_E_PARA);

    TeamEntry *entry = it->second.get();
    FreeTeamResources(entry);
    teams_.erase(it);

    HCCL_INFO("[TeamDestroy] team[%p] destroyed", team);
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::WindowRegister(HcommTeamHandle team, HcommWindowHandle *handle)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(handle);
    TeamEntry *entry = FindTeamByHandle(team);
    CHK_PRT_RET(entry == nullptr,
        HCCL_ERROR("[WindowRegister] team handle[%p] not found", team), HCCL_E_PARA);

    HcommWindow *window = static_cast<HcommWindow *>(calloc(1, sizeof(HcommWindow)));
    CHK_SMART_PTR_NULL(window);

    TeamEntry::WindowEntry winEntry;
    winEntry.hostWindow = window;
    winEntry.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    winEntry.devSymWin = nullptr;
    winEntry.devRemoteMems = nullptr;
    entry->windows.push_back(winEntry);

    *handle = reinterpret_cast<HcommWindowHandle>(window);
    windowToTeamMap_[*handle] = team;

    HCCL_INFO("[WindowRegister] window shell created, winIdx[%zu]", entry->windows.size() - 1);
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::BindWindow(HcommTeamHandle team, HcommWindowHandle handle,
                                      const HcommTeamBindWindowDesc *desc)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(handle);
    CHK_PTR_NULL(desc);
    TeamEntry *entry = FindTeamByHandle(team);
    CHK_PRT_RET(entry == nullptr,
        HCCL_ERROR("[BindWindow] team handle[%p] not found", team), HCCL_E_PARA);
    CHK_PRT_RET(desc->memberNum != entry->hostTeam.memberNum,
        HCCL_ERROR("[BindWindow] memberNum[%u] != team memberNum[%u]",
            desc->memberNum, entry->hostTeam.memberNum), HCCL_E_PARA);

    uint32_t idx = 0;
    bool found = false;
    for (uint32_t i = 0; i < static_cast<uint32_t>(entry->windows.size()); i++) {
        if (reinterpret_cast<HcommWindowHandle>(entry->windows[i].hostWindow) == handle) {
            idx = i;
            found = true;
            break;
        }
    }
    CHK_PRT_RET(!found,
        HCCL_ERROR("[BindWindow] window handle[%p] not found", handle), HCCL_E_PARA);
    CHK_PRT_RET(entry->windows[idx].devSymWin != nullptr,
        HCCL_ERROR("[BindWindow] window already bound"), HCCL_E_PARA);

    entry->windows[idx].bindType = desc->bindType;
    entry->windows[idx].devSymWin = desc->devSymWin;
    entry->windows[idx].devRemoteMems = desc->devRemoteMems;

    entry->hostTeam.bindType = static_cast<uint32_t>(desc->bindType);
    entry->hostTeam.devSymWin = desc->devSymWin;
    entry->hostTeam.devRemoteMems = desc->devRemoteMems;

    HcclResult ret = SyncTeamToDevice(entry);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[BindWindow] SyncTeamToDevice failed"), ret);

    HCCL_INFO("[BindWindow] window bound, winIdx[%u], bindType[%d], devSymWin[%p], devRemoteMems[%p]",
        idx, static_cast<int32_t>(desc->bindType), desc->devSymWin, desc->devRemoteMems);
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::WindowDestroy(HcommWindowHandle handle)
{
    CHK_PTR_NULL(handle);
    auto mapIt = windowToTeamMap_.find(handle);
    CHK_PRT_RET(mapIt == windowToTeamMap_.end(),
        HCCL_ERROR("[WindowDestroy] window handle[%p] not found in map", handle), HCCL_E_PARA);

    TeamEntry *entry = FindTeamByHandle(mapIt->second);
    CHK_PRT_RET(entry == nullptr,
        HCCL_ERROR("[WindowDestroy] team not found for window[%p]", handle), HCCL_E_PARA);

    for (auto it = entry->windows.begin(); it != entry->windows.end(); ++it) {
        if (reinterpret_cast<HcommWindowHandle>(it->hostWindow) == handle) {
            FreeWindowResources(entry, *it);
            entry->windows.erase(it);
            HCCL_INFO("[WindowDestroy] window[%p] destroyed", handle);
            return HCCL_SUCCESS;
        }
    }

    HCCL_ERROR("[WindowDestroy] window handle[%p] not found in team windows", handle);
    return HCCL_E_PARA;
}

HcclResult HcommTeamMgr::BindChannels(HcommTeamHandle team, const HcommTeamBindChannelsDesc *desc)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(desc);
    CHK_PTR_NULL(desc->channelNumPerMember);
    CHK_PTR_NULL(desc->channelsByMemberId);
    TeamEntry *entry = FindTeamByHandle(team);
    CHK_PRT_RET(entry == nullptr,
        HCCL_ERROR("[BindChannels] team handle[%p] not found", team), HCCL_E_PARA);
    CHK_PRT_RET(desc->memberNum != entry->hostTeam.memberNum,
        HCCL_ERROR("[BindChannels] memberNum[%u] != team memberNum[%u]",
            desc->memberNum, entry->hostTeam.memberNum), HCCL_E_PARA);

    std::vector<std::vector<uint64_t>> newChannels;
    if (entry->channelsList.empty()) {
        newChannels.resize(entry->hostTeam.memberNum);
    } else {
        newChannels = entry->channelsList;
    }

    for (uint32_t i = 0; i < entry->hostTeam.memberNum; i++) {
        uint64_t chNum = desc->channelNumPerMember[i];
        uint64_t *chSrc = desc->channelsByMemberId[i];
        CHK_PRT_RET(chNum == 0 || chSrc == nullptr,
            HCCL_ERROR("[BindChannels] member[%u] channelNum or channels is invalid", i), HCCL_E_PARA);
        for (uint64_t j = 0; j < chNum; j++) {
            newChannels[i].push_back(chSrc[j]);
        }
    }

    std::vector<std::vector<uint64_t>> oldChannels = std::move(entry->channelsList);
    entry->channelsList = std::move(newChannels);

    HcclResult ret = AllocAndCopyChannels(entry);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[BindChannels] AllocAndCopyChannels failed, rolling back");
        entry->channelsList = std::move(oldChannels);
        return ret;
    }

    ret = SyncTeamToDevice(entry);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[BindChannels] SyncTeamToDevice failed"), ret);

    HCCL_INFO("[BindChannels] channels appended and synced, memberNum[%u], isSubTeam[%d]",
        entry->hostTeam.memberNum, static_cast<int32_t>(entry->isSubTeam));
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::BindWorkSpace(HcommTeamHandle team, const HcommTeamBindWorkSpaceDesc *desc)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(desc);
    CHK_PTR_NULL(desc->remoteMems);
    TeamEntry *entry = FindTeamByHandle(team);
    CHK_PRT_RET(entry == nullptr,
        HCCL_ERROR("[BindWorkSpace] team handle[%p] not found", team), HCCL_E_PARA);
    CHK_PRT_RET(desc->remoteMemNum != entry->hostTeam.memberNum,
        HCCL_ERROR("[BindWorkSpace] remoteMemNum[%llu] != memberNum[%u]",
            static_cast<unsigned long long>(desc->remoteMemNum), entry->hostTeam.memberNum),
        HCCL_E_PARA);

    HcclResult ret = AllocAndCopyRemoteMems(entry, desc->remoteMems, entry->hostTeam.memberNum);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[BindWorkSpace] AllocAndCopyRemoteMems failed"), ret);

    ret = SyncTeamToDevice(entry);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[BindWorkSpace] SyncTeamToDevice failed"), ret);

    HCCL_INFO("[BindWorkSpace] workspace bound, remoteMemNum[%llu]",
        static_cast<unsigned long long>(entry->remoteMemNum));
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::GetWorldTeamIds(HcommTeamHandle team, const uint32_t **worldTeamIds,
                                            uint32_t *memberNum)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(worldTeamIds);
    CHK_PTR_NULL(memberNum);
    TeamEntry *entry = FindTeamByHandle(team);
    CHK_PRT_RET(entry == nullptr,
        HCCL_ERROR("[GetWorldTeamIds] team handle[%p] not found", team), HCCL_E_PARA);

    *worldTeamIds = entry->hostWorldTeamIds;
    *memberNum = entry->hostTeam.memberNum;
    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::GetNetLayer(HcommTeamHandle team, uint32_t *netLayer)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(netLayer);
    TeamEntry *entry = FindTeamByHandle(team);
    CHK_PRT_RET(entry == nullptr,
        HCCL_ERROR("[GetNetLayer] team handle[%p] not found", team), HCCL_E_PARA);

    *netLayer = entry->hostTeam.netLayer;
    return HCCL_SUCCESS;
}

} // namespace hcomm
