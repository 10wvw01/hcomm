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
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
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
        std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = teamMap_.find(worldTeam);
    if (it == teamMap_.end()) {
        return false;
    }
    // 遍历 worldTeam 的所有 window，找 registeredLocalMem 是入参 localMem 超集的 window
    uintptr_t memStart = reinterpret_cast<uintptr_t>(localMem.addr);
    uintptr_t memEnd = memStart + localMem.size;
    for (const auto &win : it->second.windows) {
        if (win.handle == nullptr) {
            continue;
        }
        uintptr_t regStart = reinterpret_cast<uintptr_t>(win.registeredLocalMem.addr);
        uintptr_t regEnd = regStart + win.registeredLocalMem.size;
        if (memStart >= regStart && memEnd <= regEnd) {
            window = win.handle;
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
    std::lock_guard<std::mutex> lock(mutex_);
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
    it->second.windows.push_back(std::move(info));
}

std::vector<WindowInfo> HcclTeamMgr::GetWorldTeamWindows(HcommTeamHandle worldTeam)
{
    std::vector<WindowInfo> result;
    if (worldTeam == nullptr) {
        return result;
    }
    std::lock_guard<std::mutex> lock(mutex_);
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
    std::lock_guard<std::mutex> lock(mutex_);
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

void HcclTeamMgr::ClearByCollComm(CollComm *collComm)
{
    if (collComm == nullptr) {
        return;
    }
    // 先收集待释放的 workspace 指针与待删 key，避免持锁调 hrtFree
    std::vector<void *> ptrsToFree;
    std::vector<HcommTeamHandle> keysToErase;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = teamMap_.begin(); it != teamMap_.end();) {
            if (it->second.collComm == collComm) {
                if (it->second.workSpacePtr != nullptr) {
                    ptrsToFree.push_back(it->second.workSpacePtr);
                }
                keysToErase.push_back(it->first);
                it = teamMap_.erase(it);
            } else {
                ++it;
            }
        }
    }
    for (void *ptr : ptrsToFree) {
        (void)hrtFree(ptr);
    }
}

}  // namespace hccl
