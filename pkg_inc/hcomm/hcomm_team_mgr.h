/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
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
#include "hcomm_res.h"
#include "hcomm_team.h"

namespace hcomm {
typedef struct {
    CommAbiHeader header;
    uint64_t memsNum;
    CommMem *mems;
    uint64_t reserved[6];
} HcommWindow;

typedef struct {
    CommMem *remoteMems; // 从远端交换过来的内存, 用作sinal/barrier等，如果memberId是selfMemberId，则是本地内存，否则是远端内存
    uint64_t remoteMemNum;
    CommMem shadowMem; // 申请一块(signalCount + counterCount + barrierCount) * sizeof(uint64_t) * memberNum的device侧内存
    // HcommTeamWorkSpaceRequirement workSpaceRequirement;
    uint32_t signalCount;   // 在创建team的时候，申请一块(signalCount + counterCount + barrierCount) * sizeof(uint64_t) * memberNum的device侧内存
    uint32_t counterCount;
    uint32_t barrierCount;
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

} // namespace hcomm

#endif // HCOMM_TEAM_MGR_H