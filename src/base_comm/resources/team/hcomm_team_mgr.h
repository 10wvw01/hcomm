/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_TEAM_MGR_H
#define HCOMM_TEAM_MGR_H

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <unordered_map>
#include <vector>
#include "hccl/hccl_types.h"
#include "hcomm_res.h"
#include "hcomm_team.h"

namespace hcomm {

typedef struct {
    CommAbiHeader header;
    CommEngine engine;
    uint32_t memberNum;
    uint32_t selfMemberId;
    uint32_t netLayer;
    uint32_t *worldTeamIds;
    uint64_t *channelNumPerMember;
    uint64_t **channels;
    CommMem *remoteMems;
    uint64_t remoteMemNum;
    void *devSymWin;
    void *devRemoteMems;
    uint32_t bindType;
    uint64_t reserved[8];
} HcommTeam;

typedef struct {
    uint64_t reserved[8];
} HcommWindow;

struct TeamEntry {
    HcommTeam hostTeam{};
    void *devTeam{nullptr};
    void *devWorldTeamIds{nullptr};
    void *devChannelNums{nullptr};
    void *devChannels{nullptr};
    std::vector<void *> devChannelRows;
    void *devRemoteMems{nullptr};

    uint32_t *hostWorldTeamIds{nullptr};
    std::vector<uint64_t> hostChannelNums;
    std::vector<std::vector<uint64_t>> channelsList;

    struct WindowEntry {
        HcommWindow *hostWindow{nullptr};
        HcommWindowBindType bindType{HCOMM_WINDOW_BIND_SYM_WIN};
        void *devSymWin{nullptr};
        void *devRemoteMems{nullptr};
    };
    std::vector<WindowEntry> windows;

    CommMem *hostRemoteMems{nullptr};
    uint64_t remoteMemNum{0};

    HcommTeamHandle worldTeamHandle{nullptr};
    bool isSubTeam{false};

    HcommTeamWorkSpaceRequirement workSpaceRequirement{};
    uint64_t workspaceSize{0};
};

class HcommTeamMgr {
public:
    static HcommTeamMgr &GetInstance();

    HcclResult TeamCreate(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc,
                          HcommTeamHandle *team, uint64_t *outWorkSpaceSize);
    HcclResult TeamDestroy(HcommTeamHandle team);
    HcclResult WindowRegister(HcommTeamHandle team, HcommWindowHandle *handle);
    HcclResult BindWindow(HcommTeamHandle team, HcommWindowHandle handle,
                          const HcommTeamBindWindowDesc *desc);
    HcclResult WindowDestroy(HcommWindowHandle handle);
    HcclResult BindChannels(HcommTeamHandle team, const HcommTeamBindChannelsDesc *desc);
    HcclResult BindWorkSpace(HcommTeamHandle team, const HcommTeamBindWorkSpaceDesc *desc);
    HcclResult GetWorldTeamIds(HcommTeamHandle team, const uint32_t **worldTeamIds,
                               uint32_t *memberNum);
    HcclResult GetNetLayer(HcommTeamHandle team, uint32_t *netLayer);

private:
    HcommTeamMgr() = default;
    ~HcommTeamMgr();
    HcommTeamMgr(const HcommTeamMgr &) = delete;
    HcommTeamMgr &operator=(const HcommTeamMgr &) = delete;

    TeamEntry *FindTeamByHandle(HcommTeamHandle handle);
    TeamEntry *FindTeamByWindowHandle(HcommWindowHandle handle);
    HcclResult SyncTeamToDevice(TeamEntry *entry);
    HcclResult AllocAndCopyWorldTeamIds(TeamEntry *entry, const uint32_t *src, uint32_t memberNum);
    HcclResult AllocAndCopyChannels(TeamEntry *entry);
    HcclResult AllocAndCopyRemoteMems(TeamEntry *entry, const CommMem *src, uint32_t memberNum);
    void FreeTeamResources(TeamEntry *entry);
    void FreeWindowResources(TeamEntry *entry, TeamEntry::WindowEntry &winEntry);
    void FreeDeviceChannels(TeamEntry *entry);

    std::unordered_map<HcommTeamHandle, std::unique_ptr<TeamEntry>> teams_;
    std::unordered_map<HcommWindowHandle, HcommTeamHandle> windowToTeamMap_;
};

} // namespace hcomm

#endif // HCOMM_TEAM_MGR_H
