/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
 
#ifndef HCOMM_TEAM_H
#define HCOMM_TEAM_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "hcomm_res_defs.h"
 
#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief 团队句柄类型（不透明结构）
 */
typedef void *HcommTeamHandle;

/**
 * @brief 窗口句柄类型（不透明结构）
 */
typedef void *HcommWindowHandle;
// 内部实际是ComMem[memberNum], 如果memberId是selfMemberId，则是本地内存，否则是远端内存

typedef struct {
    uint32_t signalCount;   // 在创建team的时候，申请一块(signalCount + counterCount + barrierCount) * sizeof(uint64_t) * memberNum的device侧内存
    uint32_t counterCount;
    uint32_t barrierCount;
    uint64_t reserved[6];
} HcommTeamWorkSpaceRequirement;

typedef struct {
    CommAbiHeader header;
    uint32_t memberNum; // [0, memberNum)
    uint32_t selfMemberId;
    const uint32_t *worldMemberIds; // 长度是memberNum
    HcommTeamWorkSpaceRequirement requirement;
    uint32_t netLayer;     /* 用户希望使用的网络层，0表示默认选择 */
    uint64_t flags;
    uint64_t reserved[6];
} HcommTeamCreateDesc;

typedef struct {
    CommAbiHeader header;
    uint32_t memberNum; // [0, memberNum)
    uint64_t *channelNumPerMember;   //长度为memberNum，表示每个成员的channel数量
    uint64_t **channelsByMemberId;
    uint64_t flags;
    uint64_t reserved[6];
} HcommTeamBindChannelsDesc;

typedef enum {
    HCOMM_WINDOW_BIND_SYM_WIN = 0,
    HCOMM_WINDOW_BIND_MEM_HANDLE = 1,
} HcommWindowBindType;

typedef struct {
    CommAbiHeader header;
    HcommWindowBindType bindType;
    CommMem *mems; // 下标是成员id，长度是memberNum，如果是selfMemberId，则是本地内存，否则是远端内存
    uint64_t memberNum;
    uint64_t flags;
    uint64_t reserved[6];
} HcommTeamBindWindowDesc;

typedef struct {
    CommAbiHeader header;
    CommMem *remoteMems;
    uint64_t remoteMemNum;
    uint64_t flags;
    uint64_t reserved[6];
} HcommTeamBindWorkSpaceDesc;

/* ===== team 生命周期 ===== */
HcommResult HcommTeamCreate(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc, HcommTeamHandle *team,
    uint64_t *outWorkSpaceSize); // 有部分内存是需要基于channel通道交换的，不能直接在HcommTeam里创建
    // HcommTeamWorkSpaceSize的大小是(signalCount + counterCount + barrierCount) * sizeof(uint64_t) * memberNum
HcommResult HcommTeamDestroy(HcommTeamHandle team);

/* ===== team 资源绑定 ===== */
HcommResult HcommTeamBindChannels(HcommTeamHandle team, const HcommTeamBindChannelsDesc *desc);
HcommResult HcommTeamBindWorkSpace(HcommTeamHandle team, const HcommTeamBindWorkSpaceDesc *desc);
HcommResult HcommTeamWindowRegister(HcommTeamHandle team, HcommWindowHandle *handle);
HcommResult HcommTeamBindWindow(HcommTeamHandle team, HcommWindowHandle *handle, const HcommTeamBindWindowDesc *desc);
HcommResult HcommTeamWindowDestroy(HcommWindowHandle handle);

HcommResult HcommTeamGetWorldTeamIds(HcommTeamHandle team, uint32_t **worldTeamIds, uint32_t *memberNum);
HcommResult HcommTeamGetNetLayer(HcommTeamHandle team, uint32_t *netLayer);

#ifdef __cplusplus
}
#endif // __cplusplus
#endif // HCOMM_TEAM_H