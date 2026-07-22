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
#include <mutex>
#include <unordered_map>
#include <vector>
#include "hccl/hccl_types.h"
#include "hcomm_res.h"
#include "hcomm_team.h"

namespace hcomm {

typedef struct {
    CommMem *remoteMems; // 从远端交换过来的内存, 用作sinal/barrier等，如果memberId是selfMemberId，则是本地内存，否则是远端内存
    uint64_t remoteMemNum;
    CommMem shadowMem; // 申请一块(signalCount + counterCount + barrierCount) * sizeof(uint64_t) * memberNum的device侧内存
    HcommTeamWorkSpaceRequirement workSpaceRequirement;
    uint64_t workspaceSize; // (signalCount + counterCount + barrierCount) * sizeof(uint64_t) * memberNum
    uint64_t reserved[6];
} HcommTeamWorkSpace;

typedef struct {
    CommAbiHeader header;
    CommEngine engine;
    uint32_t memberNum;
    uint32_t selfMemberId;
    uint64_t **channels;            // 2维数组，第一维长度是teamMemberNums，第二维长度是每个成员的channel数量channelNumPerMember
    uint64_t *channelNumPerMember;   //长度为memberNum，表示每个成员的channel数量
    uint32_t netLayer;     /* 用户希望使用的网络层，0表示默认选择 */
    uint32_t *worldTeamIds;
    HcommTeamWorkSpace workspace;
    uint64_t reserved[6];
} HcommTeam;

typedef struct {
    CommAbiHeader header;
    uint64_t memsNum;
    CommMem *mems;
    uint64_t reserved[6];
} HcommWindow;

struct WindowEntry {
    HcommWindow hostWindow{};
    void *devWindow{nullptr};
    void *devMems{nullptr};
    CommMem *hostMems{nullptr};
    HcommTeamHandle teamHandle{nullptr};
};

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

    CommMem *hostRemoteMems{nullptr};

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
    HcclResult GetWorldTeamIds(HcommTeamHandle team, uint32_t **worldTeamIds,
                               uint32_t *memberNum);
    HcclResult GetNetLayer(HcommTeamHandle team, uint32_t *netLayer);

private:
    HcommTeamMgr() = default;
    ~HcommTeamMgr();
    HcommTeamMgr(const HcommTeamMgr &) = delete;
    HcommTeamMgr &operator=(const HcommTeamMgr &) = delete;

    TeamEntry *FindTeamByHandle(HcommTeamHandle handle);
    WindowEntry *FindWindowByHandle(HcommWindowHandle handle);
    HcclResult SyncTeamToDevice(TeamEntry *entry);
    HcclResult SyncWindowToDevice(WindowEntry *entry);
    HcclResult AllocAndCopyWorldTeamIds(TeamEntry *entry, const uint32_t *src, uint32_t memberNum);
    HcclResult AllocAndCopyChannels(TeamEntry *entry);
    HcclResult AllocChannelRows(TeamEntry *entry, std::vector<uint64_t *> &hostRowPtrs);
    HcclResult AllocChannelNumsArray(TeamEntry *entry);
    HcclResult AllocChannelsPtrArray(TeamEntry *entry, const std::vector<uint64_t *> &hostRowPtrs);
    HcclResult AllocAndCopyRemoteMems(TeamEntry *entry, const CommMem *src, uint32_t memberNum);
    HcclResult ValidateSubTeam(TeamEntry *worldEntry, const HcommTeamCreateDesc *desc);
    void InitTeamEntry(TeamEntry *entry, const HcommTeamCreateDesc *desc, HcommTeamHandle worldTeam);
    HcclResult AllocAndSyncTeam(TeamEntry *entry, const HcommTeamCreateDesc *desc);
    HcclResult AllocAndCopyWindowMems(WindowEntry *winEntry, uint64_t memberNum, const CommMem *src);
    // 按 worldMemberId 维度累加合并：首次分配 worldMemberNum 大小的 hostMems/devMems（calloc 保证未填槽为零值），
    // 后续仅用 src 中非空槽（addr != nullptr）覆盖 hostMems 对应下标，跳过空槽避免覆盖他人已填槽。
    // 两种情况最后都把 hostMems 重新 sync 到 devMems。window.mems 语义为 worldTeam memberNum 维，支持多 team 累加 bind。
    HcclResult MergeWindowMems(WindowEntry *winEntry, uint64_t memberNum, const CommMem *src);
    void MergeChannelLists(TeamEntry *entry, const HcommTeamBindChannelsDesc *desc,
                           std::vector<std::vector<uint64_t>> &newChannels);
    void FreeTeamResources(TeamEntry *entry);
    void FreeWindowResources(WindowEntry *entry);
    void FreeDeviceChannels(TeamEntry *entry);

    std::mutex mutex_;
    std::unordered_map<HcommTeamHandle, std::unique_ptr<TeamEntry>> teams_;
    std::unordered_map<HcommWindowHandle, std::unique_ptr<WindowEntry>> windows_;
    std::unordered_map<HcommWindowHandle, HcommTeamHandle> windowToTeamMap_;
};

} // namespace hcomm

#endif // HCOMM_TEAM_MGR_H
