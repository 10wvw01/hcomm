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
#include <vector>
#include "hccl/hccl_types.h"
#include "hcomm_res.h"
#include "hcomm_team.h"

namespace hcomm {
typedef struct {
    CommAbiHeader header;
    uint64_t memsNum;
    CommMem *mems; // 长度是memberNum
    uint64_t reserved[6];
} HcommWindow;

typedef struct {
    CommMem *remoteMems;
    uint64_t remoteMemNum;
    HcommTeamWorkSpaceRequirement workSpaceRequirement;
    uint64_t workspaceSize;
    uint64_t reserved[6];
} HcommTeamWorkSpace;

typedef struct {
    CommAbiHeader header;
    CommEngine engine;             /* COMM_ENGINE_AICPU_TS / CCU 等 */
    uint32_t memberNum;
    uint32_t selfMemberId;
    uint64_t **channels;            // 2维数组，第一维长度是teamMemberNums，第二维长度是每个成员的channel数量channelNumPerMember
    uint64_t *channelNumPerMember;   //长度为memberNum，表示每个成员的channel数量
    uint32_t *worldTeamIds;
    HcommTeamWorkSpace workspace;
    uint64_t reserved[6];
} HcommTeam;

enum class SymmetricMemoryMode {
    HCCS = 0,
    URMA = 1
};

struct SymmetricWindow {
    void *userVa;
    size_t userSize;
    void *baseVa;
    size_t alignedHeapOffset;
    size_t alignedSize;
    uint32_t localRank;
    uint32_t rankSize;
    size_t stride;
    void *paHandle;
    SymmetricMemoryMode mode;
    CommMem *remoteMems;
    uint32_t remoteMemNum;
    void *devWin;
};

class HcommTeamMgr {
public:
    HcommTeamMgr() = default;
    ~HcommTeamMgr();

    HcommTeamMgr(const HcommTeamMgr &) = delete;
    HcommTeamMgr &operator=(const HcommTeamMgr &) = delete;

    HcclResult Create(HcommTeamMgr *worldTeam, const HcommTeamCreateDesc *desc, uint64_t *outWorkSpaceSize);
    HcclResult Destroy();
    HcclResult WindowCreate(HcommWindowHandle *handle);
    HcclResult BindWindow(HcommWindowHandle handle, const HcommTeamBindWindowDesc *desc);
    HcclResult WindowDestroy(HcommWindowHandle handle);
    HcclResult BindChannels(const HcommTeamBindChannelsDesc *desc);
    HcclResult BindWorkSpace(const HcommTeamBindWorkSpaceDesc *desc);

    uint32_t GetMemberNum() const { return memberNum_; }
    uint32_t GetSelfMemberId() const { return selfMemberId_; }
    const uint32_t *GetWorldTeamIds() const { return worldTeamIds_; }

private:
    HcclResult ConvertToSymmetricWindow(uint32_t windowIdx, void **devSymWin, void **devRemoteMems);
    HcommWindow *FindWindowByHandle(HcommWindowHandle handle, uint32_t &idx);
    void FreeChannels();
    void FreeWindows();
    void FreeWorkspace();

    uint32_t memberNum_{0};
    uint32_t selfMemberId_{0};
    uint32_t *worldTeamIds_{nullptr};
    CommEngine engine_{COMM_ENGINE_RESERVED};

    HcommTeamMgr *worldTeam_{nullptr};
    bool isSubTeam_{false};

    uint64_t **channels_{nullptr};
    uint64_t *channelNumPerMember_{nullptr};

    struct WindowEntry {
        HcommWindow *hostWindow{nullptr};
        HcommWindowBindType bindType{HCOMM_WINDOW_BIND_SYM_WIN};
        void *devSymWin{nullptr};
        void *devRemoteMems{nullptr};
    };
    std::vector<WindowEntry> windows_;

    HcommTeamWorkSpace workspace_{};
};

} // namespace hcomm

#endif // HCOMM_TEAM_MGR_H