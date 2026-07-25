/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "hccl_team_mgr.h"

#include <algorithm>
#include <cstdint>
#include <mutex>
#include "adapter_rts_common.h"
#include "log.h"

namespace hccl {

HcclTeamMgr &HcclTeamMgr::GetInstance()
{
    static std::once_flag instanceFlag;
    static HcclTeamMgr *instance = nullptr;
    std::call_once(instanceFlag, [&] { instance = new HcclTeamMgr(); });
    return *instance;
}

HcclResult HcclTeamMgr::RegisterWorldTeam(HcommTeamHandle worldTeam, CollComm *collComm, void *wsPtr, uint64_t wsSize)
{
    if (worldTeam == nullptr || collComm == nullptr) {
        HCCL_ERROR("[HcclTeamMgr][%s] invalid param, worldTeam[%p] collComm[%p]", __func__, worldTeam, collComm);
        return HCCL_E_PARA;
    }
    std::unique_lock<std::shared_mutex> lock(mutex_);
    auto worldIt = teamMap_.find(worldTeam);
    if (worldIt != teamMap_.end()) {
        HCCL_ERROR("[HcclTeamMgr][%s] worldTeam[%p] already registered", __func__, worldTeam);
        return HCCL_E_PARA;
    }
    TeamEntry &entry = teamMap_[worldTeam];
    // 若重复注册，先释放旧 workspace 避免泄漏
    if (entry.workSpacePtr != nullptr) {
        (void)hrtFree(entry.workSpacePtr);
    }
    entry.collComm = collComm;
    entry.worldTeam = nullptr;
    entry.workSpacePtr = wsPtr;
    entry.workSpaceSize = wsSize;
    entry.wsMemHandle = nullptr;
    entry.wsMemTag.clear();
    entry.windows.clear();
    return HCCL_SUCCESS;
}

HcclResult HcclTeamMgr::RegisterSubTeam(HcommTeamHandle worldTeam, HcommTeamHandle subTeam, void *wsPtr, uint64_t wsSize)
{
    if (worldTeam == nullptr || subTeam == nullptr) {
        HCCL_ERROR("[HcclTeamMgr][%s] invalid param, worldTeam[%p] subTeam[%p]", __func__, worldTeam, subTeam);
        return HCCL_E_PTR;
    }
    std::unique_lock<std::shared_mutex> lock(mutex_);
    auto worldIt = teamMap_.find(worldTeam);
    if (worldIt == teamMap_.end()) {
        HCCL_ERROR("[HcclTeamMgr][%s] worldTeam[%p] not registered", __func__, worldTeam);
        return HCCL_E_PARA;
    }
    CollComm *collComm = worldIt->second.collComm;
    TeamEntry &entry = teamMap_[subTeam];
    if (entry.workSpacePtr != nullptr) {
        (void)hrtFree(entry.workSpacePtr);
    }
    entry.collComm = collComm;
    entry.worldTeam = worldTeam;
    entry.workSpacePtr = wsPtr;
    entry.workSpaceSize = wsSize;
    entry.wsMemHandle = nullptr;
    entry.wsMemTag.clear();
    entry.windows.clear();
    return HCCL_SUCCESS;
}

void HcclTeamMgr::UnregisterTeam(HcommTeamHandle team)
{
    if (team == nullptr) {
        return;
    }
    void *wsPtr = nullptr;
    {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        auto it = teamMap_.find(team);
        if (it == teamMap_.end()) {
            return;
        }
        wsPtr = it->second.workSpacePtr;
        teamMap_.erase(it);
    }
    if (wsPtr != nullptr) {
        (void)hrtFree(wsPtr);
    }
}

CollComm *HcclTeamMgr::FindCollComm(HcommTeamHandle team)
{
    if (team == nullptr) {
        return nullptr;
    }
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = teamMap_.find(team);
    if (it == teamMap_.end()) {
        return nullptr;
    }
    return it->second.collComm;
}

HcommTeamHandle HcclTeamMgr::FindWorldTeam(HcommTeamHandle team)
{
    if (team == nullptr) {
        return nullptr;
    }
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = teamMap_.find(team);
    if (it == teamMap_.end()) {
        return nullptr;
    }
    // world team 自身 worldTeam 字段为 nullptr，返回自身
    return (it->second.worldTeam != nullptr) ? it->second.worldTeam : team;
}

void *HcclTeamMgr::GetWorkSpacePtr(HcommTeamHandle team)
{
    if (team == nullptr) {
        return nullptr;
    }
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = teamMap_.find(team);
    if (it == teamMap_.end()) {
        return nullptr;
    }
    return it->second.workSpacePtr;
}

uint64_t HcclTeamMgr::GetWorkSpaceSize(HcommTeamHandle team)
{
    if (team == nullptr) {
        return 0;
    }
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = teamMap_.find(team);
    if (it == teamMap_.end()) {
        return 0;
    }
    return it->second.workSpaceSize;
}

void HcclTeamMgr::SetTeamWsMemHandle(HcommTeamHandle team, HcclMemHandle handle, const std::string &tag)
{
    if (team == nullptr) {
        return;
    }
    std::unique_lock<std::shared_mutex> lock(mutex_);
    auto it = teamMap_.find(team);
    if (it == teamMap_.end()) {
        HCCL_ERROR("[HcclTeamMgr][%s] team[%p] not registered", __func__, team);
        return;
    }
    it->second.wsMemHandle = handle;
    it->second.wsMemTag = tag;
}

HcclMemHandle HcclTeamMgr::GetTeamWsMemHandle(HcommTeamHandle team)
{
    if (team == nullptr) {
        return nullptr;
    }
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = teamMap_.find(team);
    if (it == teamMap_.end()) {
        return nullptr;
    }
    return it->second.wsMemHandle;
}

std::string HcclTeamMgr::GetTeamWsMemTag(HcommTeamHandle team)
{
    if (team == nullptr) {
        return std::string();
    }
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = teamMap_.find(team);
    if (it == teamMap_.end()) {
        return std::string();
    }
    return it->second.wsMemTag;
}

bool HcclTeamMgr::FindReusableWindow(HcommTeamHandle worldTeam, const CommMem &localMem, HcommWindowHandle &window)
{
    if (worldTeam == nullptr) {
        return false;
    }
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = teamMap_.find(worldTeam);
    if (it == teamMap_.end()) {
        return false;
    }
    // windows 按 registeredLocalMem.addr 升序
    // upper_bound 找第一个 start > requestStart 的，反向遍历找包含请求区间的 window（请求是已注册 window 的子集）。
    const uintptr_t requestStart = reinterpret_cast<uintptr_t>(localMem.addr);
    const uintptr_t requestEnd = requestStart + localMem.size;
    auto &windows = it->second.windows;
    auto upper = std::upper_bound(windows.begin(), windows.end(), requestStart,
        [](uintptr_t addr, const WindowInfo &win) {
            return addr < reinterpret_cast<uintptr_t>(win.registeredLocalMem.addr);
        });
    for (auto wIt = upper; wIt != windows.begin();) {
        --wIt;
        if (wIt->handle == nullptr) {
            continue;
        }
        const uintptr_t winStart = reinterpret_cast<uintptr_t>(wIt->registeredLocalMem.addr);
        const uintptr_t winEnd = winStart + wIt->registeredLocalMem.size;
        // 请求区间是已注册 window 的子集（含精确匹配）→ 复用
        if (requestStart >= winStart && requestEnd <= winEnd) {
            window = wIt->handle;
            return true;
        }
    }
    return false;
}

void HcclTeamMgr::AddWorldTeamWindow(HcommTeamHandle worldTeam, HcommWindowHandle window, const CommMem &localMem,
                                     HcclMemHandle localMemHandle, const std::string &localMemTag)
{
    if (worldTeam == nullptr || window == nullptr) {
        return;
    }
    std::unique_lock<std::shared_mutex> lock(mutex_);
    auto it = teamMap_.find(worldTeam);
    if (it == teamMap_.end()) {
        HCCL_ERROR("[HcclTeamMgr][%s] worldTeam[%p] not registered", __func__, worldTeam);
        return;
    }
    WindowInfo info;
    info.handle = window;
    info.registeredLocalMem = localMem;
    info.localMemHandle = localMemHandle;
    info.localMemTag = localMemTag;
    // 按 registeredLocalMem.addr 升序插入，维护 windows 有序性，供 FindReusableWindow 二分查找
    const uintptr_t newStart = reinterpret_cast<uintptr_t>(localMem.addr);
    auto insertIt = std::upper_bound(it->second.windows.begin(), it->second.windows.end(), newStart,
        [](uintptr_t addr, const WindowInfo &win) {
            return addr < reinterpret_cast<uintptr_t>(win.registeredLocalMem.addr);
        });
    it->second.windows.insert(insertIt, std::move(info));
}

std::vector<WindowInfo> HcclTeamMgr::GetWorldTeamWindows(HcommTeamHandle worldTeam)
{
    std::vector<WindowInfo> result;
    if (worldTeam == nullptr) {
        return result;
    }
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = teamMap_.find(worldTeam);
    if (it == teamMap_.end()) {
        return result;
    }
    result = it->second.windows;
    return result;
}

void HcclTeamMgr::RemoveWorldTeamWindow(HcommTeamHandle worldTeam, HcommWindowHandle window)
{
    if (worldTeam == nullptr || window == nullptr) {
        return;
    }
    std::unique_lock<std::shared_mutex> lock(mutex_);
    auto it = teamMap_.find(worldTeam);
    if (it == teamMap_.end()) {
        return;
    }
    auto &wins = it->second.windows;
    for (auto wIt = wins.begin(); wIt != wins.end(); ++wIt) {
        if (wIt->handle == window) {
            wins.erase(wIt);
            return;
        }
    }
}

std::vector<HcommTeamHandle> HcclTeamMgr::GetSubTeams(HcommTeamHandle worldTeam)
{
    std::vector<HcommTeamHandle> result;
    if (worldTeam == nullptr) {
        return result;
    }
    std::shared_lock<std::shared_mutex> lock(mutex_);
    // subTeam 的 worldTeam 字段指向其父 worldTeam；worldTeam 自身该字段为 nullptr。
    for (const auto &pair : teamMap_) {
        if (pair.second.worldTeam == worldTeam) {
            result.push_back(pair.first);
        }
    }
    return result;
}

void HcclTeamMgr::ClearByCollComm(CollComm *collComm)
{
    if (collComm == nullptr) {
        return;
    }
    // 锁内收集并 erase，锁外销毁，避免持 L2 锁调 L3 接口（锁嵌套/死锁风险）
    std::vector<TeamCleanupInfo> cleanupInfos = CollectTeamCleanupInfo(collComm);
    ExecuteTeamCleanup(cleanupInfos);
}

std::vector<HcclTeamMgr::TeamCleanupInfo> HcclTeamMgr::CollectTeamCleanupInfo(CollComm *collComm)
{
    std::vector<TeamCleanupInfo> cleanupInfos;
    std::unique_lock<std::shared_mutex> lock(mutex_);
    for (auto it = teamMap_.begin(); it != teamMap_.end();) {
        if (it->second.collComm != collComm) {
            ++it;
            continue;
        }
        TeamCleanupInfo info;
        info.handle = it->first;
        info.workSpacePtr = it->second.workSpacePtr;
        // window 归 worldTeam 所有（entry.worldTeam==nullptr 表示自身是 worldTeam）
        if (it->second.worldTeam == nullptr) {
            for (const auto &win : it->second.windows) {
                if (win.handle != nullptr) {
                    info.windows.push_back(win.handle);
                }
            }
        }
        cleanupInfos.push_back(std::move(info));
        it = teamMap_.erase(it);
    }
    return cleanupInfos;
}

void HcclTeamMgr::ExecuteTeamCleanup(const std::vector<TeamCleanupInfo> &cleanupInfos)
{
    // 锁外依次销毁：window（L3 devWindow/devMems）→ team（L3 device 资源）→ workspace（L2 本地内存）
    for (const auto &info : cleanupInfos) {
        for (HcommWindowHandle win : info.windows) {
            (void)HcommTeamWindowDestroy(win);
        }
        (void)HcommTeamDestroy(info.handle);
        if (info.workSpacePtr != nullptr) {
            (void)hrtFree(info.workSpacePtr);
        }
    }
}

}  // namespace hccl
