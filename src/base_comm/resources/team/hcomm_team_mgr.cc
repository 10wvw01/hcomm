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
#include <unordered_map>

#include "log.h"
#include "adapter_rts_common.h"
#include "securec.h"

namespace hcomm {

static std::unordered_map<HcommWindowHandle, HcommTeamMgr *> g_windowHandleMap;

static inline HcommTeamMgr *ToMgr(HcommTeamHandle handle)
{
    return reinterpret_cast<HcommTeamMgr *>(handle);
}

HcommTeamMgr::~HcommTeamMgr()
{
    (void)Destroy();
}

HcclResult HcommTeamMgr::Create(HcommTeamMgr *worldTeam, const HcommTeamCreateDesc *desc,
                                  uint64_t *outWorkSpaceSize)
{
    memberNum_ = desc->memberNum;
    selfMemberId_ = desc->selfMemberId;

    if (worldTeam != nullptr) {
        worldTeam_ = worldTeam;
        isSubTeam_ = true;
    }

    if (desc->worldMemberIds != nullptr) {
        worldTeamIds_ = static_cast<uint32_t *>(malloc(memberNum_ * sizeof(uint32_t)));
        CHK_SMART_PTR_NULL(worldTeamIds_);
        errno_t memRet = memcpy_s(worldTeamIds_, memberNum_ * sizeof(uint32_t),
            desc->worldMemberIds, memberNum_ * sizeof(uint32_t));
        if (memRet != EOK) {
            HCCL_ERROR("[HcommTeamCreate] memcpy_s worldMemberIds failed, ret[%d]", memRet);
            free(worldTeamIds_);
            worldTeamIds_ = nullptr;
            return HCCL_E_INTERNAL;
        }
    } else {
        worldTeamIds_ = static_cast<uint32_t *>(malloc(memberNum_ * sizeof(uint32_t)));
        CHK_SMART_PTR_NULL(worldTeamIds_);
        for (uint32_t i = 0; i < memberNum_; i++) {
            worldTeamIds_[i] = i;
        }
    }

    if (isSubTeam_) {
        uint32_t worldMemberNum = worldTeam_->GetMemberNum();
        for (uint32_t i = 0; i < memberNum_; i++) {
            CHK_PRT_RET(worldTeamIds_[i] >= worldMemberNum,
                HCCL_ERROR("[HcommTeamCreate] worldMemberIds[%u]=%u >= world team memberNum[%u]",
                    i, worldTeamIds_[i], worldMemberNum), HCCL_E_PARA);
        }
    }

    workspace_.workSpaceRequirement = desc->requirement;
    workspace_.workspaceSize = static_cast<uint64_t>(workspace_.workSpaceRequirement.signalCount
        + workspace_.workSpaceRequirement.counterCount
        + workspace_.workSpaceRequirement.barrierCount) * sizeof(uint64_t) * memberNum_;
    *outWorkSpaceSize = workspace_.workspaceSize;

    HCCL_INFO("[HcommTeamCreate] team created, memberNum[%u], selfMemberId[%u], "
        "workspaceSize[%llu], isSubTeam[%d]",
        memberNum_, selfMemberId_, static_cast<unsigned long long>(workspace_.workspaceSize),
        static_cast<int32_t>(isSubTeam_));

    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::WindowCreate(HcommWindowHandle *handle)
{
    HcommWindow *window = static_cast<HcommWindow *>(calloc(1, sizeof(HcommWindow)));
    CHK_SMART_PTR_NULL(window);
    window->memsNum = memberNum_;
    window->mems = nullptr;

    WindowEntry entry;
    entry.hostWindow = window;
    entry.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    entry.devSymWin = nullptr;
    entry.devRemoteMems = nullptr;
    windows_.push_back(entry);

    *handle = reinterpret_cast<HcommWindowHandle>(window);
    g_windowHandleMap[*handle] = this;

    HCCL_INFO("[WindowCreate] window shell created, winIdx[%zu]", windows_.size() - 1);

    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::BindWindow(HcommWindowHandle handle, const HcommTeamBindWindowDesc *desc)
{
    uint32_t idx = 0;
    HcommWindow *window = FindWindowByHandle(handle, idx);
    CHK_PRT_RET(window == nullptr,
        HCCL_ERROR("[BindWindow] window handle[%p] not found", handle), HCCL_E_PARA);
    CHK_PRT_RET(window->mems != nullptr,
        HCCL_ERROR("[BindWindow] window already bound"), HCCL_E_PARA);
    CHK_PRT_RET(desc->memberNum != memberNum_,
        HCCL_ERROR("[BindWindow] memberNum[%llu] != team memberNum[%u]",
            static_cast<unsigned long long>(desc->memberNum), memberNum_), HCCL_E_PARA);
    CHK_PTR_NULL(desc->mems);

    window->mems = static_cast<CommMem *>(calloc(memberNum_, sizeof(CommMem)));
    if (window->mems == nullptr) {
        HCCL_ERROR("[BindWindow] calloc mems failed");
        return HCCL_E_PTR;
    }

    if (desc->bindType == HCOMM_WINDOW_BIND_SYM_WIN) {
        CHK_PRT_RET(desc->mems[selfMemberId_].addr == nullptr,
            HCCL_ERROR("[BindWindow] self mem addr is null"), HCCL_E_PARA);
    }

    errno_t memRet = memcpy_s(window->mems, memberNum_ * sizeof(CommMem),
        desc->mems, memberNum_ * sizeof(CommMem));
    if (memRet != EOK) {
        HCCL_ERROR("[BindWindow] memcpy_s mems failed, ret[%d]", memRet);
        free(window->mems);
        window->mems = nullptr;
        return HCCL_E_INTERNAL;
    }

    HcommWindowBindType origBindType = windows_[idx].bindType;
    windows_[idx].bindType = desc->bindType;

    HcclResult ret = ConvertToSymmetricWindow(idx, &windows_[idx].devSymWin, &windows_[idx].devRemoteMems);
    if (ret != HCCL_SUCCESS) {
        free(window->mems);
        window->mems = nullptr;
        windows_[idx].bindType = origBindType;
        return ret;
    }

    HCCL_INFO("[BindWindow] window bound, winIdx[%u], bindType[%d], selfMemAddr[%p], "
        "selfMemSize[%llu]",
        idx, static_cast<int32_t>(desc->bindType),
        window->mems[selfMemberId_].addr,
        static_cast<unsigned long long>(window->mems[selfMemberId_].size));

    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::ConvertToSymmetricWindow(uint32_t windowIdx, void **devSymWin,
                                                     void **devRemoteMems)
{
    HcommWindow *window = windows_[windowIdx].hostWindow;

    size_t memsBytes = memberNum_ * sizeof(CommMem);
    HcclResult ret = hrtMalloc(devRemoteMems, static_cast<uint64_t>(memsBytes));
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[ConvertToSymmetricWindow] hrtMalloc remoteMems failed"), ret);

    ret = hrtMemSyncCopy(*devRemoteMems, static_cast<uint64_t>(memsBytes), window->mems,
        static_cast<uint64_t>(memsBytes), HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[ConvertToSymmetricWindow] memcpy remoteMems to device failed");
        (void)hrtFree(*devRemoteMems);
        *devRemoteMems = nullptr;
        return ret;
    }

    SymmetricWindow symWin = {};
    symWin.mode = SymmetricMemoryMode::URMA;
    symWin.remoteMems = reinterpret_cast<CommMem *>(*devRemoteMems);
    symWin.remoteMemNum = memberNum_;
    symWin.userVa = window->mems[selfMemberId_].addr;
    symWin.userSize = window->mems[selfMemberId_].size;
    symWin.localRank = selfMemberId_;
    symWin.rankSize = memberNum_;

    ret = hrtMalloc(devSymWin, static_cast<uint64_t>(sizeof(SymmetricWindow)));
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[ConvertToSymmetricWindow] hrtMalloc symWin failed");
        (void)hrtFree(*devRemoteMems);
        *devRemoteMems = nullptr;
        return ret;
    }

    ret = hrtMemSyncCopy(*devSymWin, static_cast<uint64_t>(sizeof(SymmetricWindow)),
        &symWin, static_cast<uint64_t>(sizeof(SymmetricWindow)),
        HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[ConvertToSymmetricWindow] memcpy symWin to device failed");
        (void)hrtFree(*devSymWin);
        *devSymWin = nullptr;
        (void)hrtFree(*devRemoteMems);
        *devRemoteMems = nullptr;
        return ret;
    }

    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::BindChannels(const HcommTeamBindChannelsDesc *desc)
{
    CHK_PRT_RET(desc->memberNum != memberNum_,
        HCCL_ERROR("[BindChannels] memberNum[%u] != team memberNum[%u]",
            desc->memberNum, memberNum_), HCCL_E_PARA);

    FreeChannels();

    channelNumPerMember_ = static_cast<uint64_t *>(malloc(memberNum_ * sizeof(uint64_t)));
    CHK_SMART_PTR_NULL(channelNumPerMember_);
    CHK_SAFETY_FUNC_RET(memcpy_s(channelNumPerMember_, memberNum_ * sizeof(uint64_t),
        desc->channelNumPerMember, memberNum_ * sizeof(uint64_t)));

    channels_ = static_cast<uint64_t **>(malloc(memberNum_ * sizeof(uint64_t *)));
    CHK_SMART_PTR_NULL(channels_);
    errno_t memRet = memset_s(channels_, memberNum_ * sizeof(uint64_t *), 0, memberNum_ * sizeof(uint64_t *));
    if (memRet != EOK) {
        HCCL_ERROR("[BindChannels] memset_s channels failed");
        free(channelNumPerMember_);
        channelNumPerMember_ = nullptr;
        free(channels_);
        channels_ = nullptr;
        return HCCL_E_INTERNAL;
    }

    for (uint32_t i = 0; i < memberNum_; i++) {
        channels_[i] = static_cast<uint64_t *>(malloc(channelNumPerMember_[i] * sizeof(uint64_t)));
        if (channels_[i] == nullptr) {
            HCCL_ERROR("[BindChannels] malloc channels[%u] failed", i);
            FreeChannels();
            return HCCL_E_PTR;
        }
        CHK_SAFETY_FUNC_RET(memcpy_s(channels_[i], channelNumPerMember_[i] * sizeof(uint64_t),
            desc->channelsByMemberId[i], channelNumPerMember_[i] * sizeof(uint64_t)));
    }

    HCCL_INFO("[BindChannels] channels bound, memberNum[%u], isSubTeam[%d]",
        memberNum_, static_cast<int32_t>(isSubTeam_));

    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::BindWorkSpace(const HcommTeamBindWorkSpaceDesc *desc)
{
    CHK_PRT_RET(desc->remoteMemNum != memberNum_,
        HCCL_ERROR("[BindWorkSpace] remoteMemNum[%llu] != memberNum[%u]",
            static_cast<unsigned long long>(desc->remoteMemNum), memberNum_), HCCL_E_PARA);
    CHK_PTR_NULL(desc->remoteMems);

    if (workspace_.remoteMems != nullptr) {
        free(workspace_.remoteMems);
        workspace_.remoteMems = nullptr;
    }

    workspace_.remoteMems = static_cast<CommMem *>(calloc(memberNum_, sizeof(CommMem)));
    CHK_SMART_PTR_NULL(workspace_.remoteMems);
    errno_t memRet = memcpy_s(workspace_.remoteMems, memberNum_ * sizeof(CommMem),
        desc->remoteMems, memberNum_ * sizeof(CommMem));
    if (memRet != EOK) {
        HCCL_ERROR("[BindWorkSpace] memcpy_s remoteMems failed, ret[%d]", memRet);
        free(workspace_.remoteMems);
        workspace_.remoteMems = nullptr;
        return HCCL_E_INTERNAL;
    }
    workspace_.remoteMemNum = memberNum_;

    HCCL_INFO("[BindWorkSpace] workspace bound, remoteMemNum[%llu]",
        static_cast<unsigned long long>(workspace_.remoteMemNum));

    return HCCL_SUCCESS;
}

HcclResult HcommTeamMgr::Destroy()
{
    FreeWindows();
    FreeWorkspace();
    FreeChannels();

    if (worldTeamIds_ != nullptr) {
        free(worldTeamIds_);
        worldTeamIds_ = nullptr;
    }

    worldTeam_ = nullptr;
    isSubTeam_ = false;

    return HCCL_SUCCESS;
}

void HcommTeamMgr::FreeWindows()
{
    for (auto &entry : windows_) {
        if (entry.devSymWin != nullptr) {
            (void)hrtFree(entry.devSymWin);
        }
        if (entry.devRemoteMems != nullptr) {
            (void)hrtFree(entry.devRemoteMems);
        }
        if (entry.hostWindow != nullptr) {
            g_windowHandleMap.erase(reinterpret_cast<HcommWindowHandle>(entry.hostWindow));
            if (entry.hostWindow->mems != nullptr) {
                free(entry.hostWindow->mems);
            }
            free(entry.hostWindow);
        }
    }
    windows_.clear();
}

void HcommTeamMgr::FreeWorkspace()
{
    if (workspace_.remoteMems != nullptr) {
        free(workspace_.remoteMems);
        workspace_.remoteMems = nullptr;
    }
    workspace_.remoteMemNum = 0;
}

void HcommTeamMgr::FreeChannels()
{
    if (channels_ != nullptr) {
        for (uint32_t i = 0; i < memberNum_; i++) {
            if (channels_[i] != nullptr) {
                free(channels_[i]);
            }
        }
        free(channels_);
        channels_ = nullptr;
    }
    if (channelNumPerMember_ != nullptr) {
        free(channelNumPerMember_);
        channelNumPerMember_ = nullptr;
    }
}

HcommWindow *HcommTeamMgr::FindWindowByHandle(HcommWindowHandle handle, uint32_t &idx)
{
    for (uint32_t i = 0; i < static_cast<uint32_t>(windows_.size()); i++) {
        if (reinterpret_cast<HcommWindowHandle>(windows_[i].hostWindow) == handle) {
            idx = i;
            return windows_[i].hostWindow;
        }
    }
    return nullptr;
}

HcclResult HcommTeamMgr::WindowDestroy(HcommWindowHandle handle)
{
    uint32_t idx = 0;
    HcommWindow *window = FindWindowByHandle(handle, idx);
    CHK_PRT_RET(window == nullptr,
        HCCL_ERROR("[WindowDestroy] window handle[%p] not found", handle), HCCL_E_PARA);

    g_windowHandleMap.erase(handle);

    if (windows_[idx].devRemoteMems != nullptr) {
        (void)hrtFree(windows_[idx].devRemoteMems);
    }
    if (windows_[idx].devSymWin != nullptr) {
        (void)hrtFree(windows_[idx].devSymWin);
    }
    if (window->mems != nullptr) {
        free(window->mems);
    }
    free(window);

    windows_.erase(windows_.begin() + idx);

    return HCCL_SUCCESS;
}

} // namespace hcomm

using namespace hcomm;

HcommResult HcommTeamCreate(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc,
                              HcommTeamHandle *team, uint64_t *outWorkSpaceSize)
{
    CHK_PTR_NULL(desc);
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(outWorkSpaceSize);
    CHK_PRT_RET(desc->memberNum == 0,
        HCCL_ERROR("[HcommTeamCreate] memberNum is 0"), HCCL_E_PARA);
    CHK_PRT_RET(desc->selfMemberId >= desc->memberNum,
        HCCL_ERROR("[HcommTeamCreate] selfMemberId[%u] >= memberNum[%u]",
            desc->selfMemberId, desc->memberNum), HCCL_E_PARA);

    HcommTeamMgr *worldMgr = nullptr;
    if (worldTeam != nullptr) {
        worldMgr = ToMgr(worldTeam);
        CHK_PTR_NULL(worldMgr);
        CHK_PRT_RET(desc->memberNum > worldMgr->GetMemberNum(),
            HCCL_ERROR("[HcommTeamCreate] sub team memberNum[%u] > world team memberNum[%u]",
                desc->memberNum, worldMgr->GetMemberNum()), HCCL_E_PARA);
    }

    HcommTeamMgr *mgr = new (std::nothrow) HcommTeamMgr();
    CHK_SMART_PTR_NULL(mgr);
    HcclResult ret = mgr->Create(worldMgr, desc, outWorkSpaceSize);
    if (ret != HCCL_SUCCESS) {
        delete mgr;
        return static_cast<HcommResult>(ret);
    }

    *team = reinterpret_cast<HcommTeamHandle>(mgr);
    return static_cast<HcommResult>(HCCL_SUCCESS);
}

HcommResult HcommTeamDestroy(HcommTeamHandle team)
{
    CHK_PTR_NULL(team);
    HcommTeamMgr *mgr = ToMgr(team);
    HcclResult ret = mgr->Destroy();
    delete mgr;
    return static_cast<HcommResult>(ret);
}

HcommResult HcommTeamBindChannels(HcommTeamHandle team, const HcommTeamBindChannelsDesc *desc)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(desc);
    HcommTeamMgr *mgr = ToMgr(team);
    return static_cast<HcommResult>(mgr->BindChannels(desc));
}

HcommResult HcommTeamBindWorkSpace(HcommTeamHandle team, const HcommTeamBindWorkSpaceDesc *desc)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(desc);
    HcommTeamMgr *mgr = ToMgr(team);
    return static_cast<HcommResult>(mgr->BindWorkSpace(desc));
}

HcommResult HcommTeamWindowCreate(HcommTeamHandle team, HcommWindowHandle *handle)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(handle);
    HcommTeamMgr *mgr = ToMgr(team);
    return static_cast<HcommResult>(mgr->WindowCreate(handle));
}

HcommResult HcommTeamBindWindow(HcommTeamHandle team, HcommWindowHandle handle,
                                  const HcommTeamBindWindowDesc *desc)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(handle);
    CHK_PTR_NULL(desc);
    HcommTeamMgr *mgr = ToMgr(team);
    return static_cast<HcommResult>(mgr->BindWindow(handle, desc));
}

HcommResult HcommTeamWindowDestroy(HcommWindowHandle handle)
{
    CHK_PTR_NULL(handle);
    auto it = g_windowHandleMap.find(handle);
    CHK_PRT_RET(it == g_windowHandleMap.end(),
        HCCL_ERROR("[HcommTeamWindowDestroy] handle[%p] not found in global map", handle), HCCL_E_PARA);
    HcommTeamMgr *mgr = it->second;
    return static_cast<HcommResult>(mgr->WindowDestroy(handle));
}

HcommResult HcommTeamGetWorldTeamIds(HcommTeamHandle team, const uint32_t **worldTeamIds, uint32_t *memberNum)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(worldTeamIds);
    CHK_PTR_NULL(memberNum);
    HcommTeamMgr *mgr = ToMgr(team);
    *worldTeamIds = mgr->GetWorldTeamIds();
    *memberNum = mgr->GetMemberNum();
    return static_cast<HcommResult>(HCCL_SUCCESS);
}
