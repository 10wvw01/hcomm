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
#include <arpa/inet.h>
#include "hcomm_res_defs.h"
#include "securec.h"

#include "hcomm_team.h"
 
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

typedef struct {
    CommAbiHeader header;

    uint32_t memberNum;
    uint32_t selfMemberId;
    const uint32_t *worldRankIds;
    uint64_t flags;
    uint64_t reserved[6];
} HcommTeamCreateDesc;

typedef struct {
    CommAbiHeader header;
    uint32_t channelNum;
    const ChannelHandle *channelsByMemberId;
    uint64_t flags;
    uint64_t reserved[6];
} HcommTeamBindChannelsDesc;

typedef enum {
    HCOMM_WINDOW_BIND_SYM_WIN = 0,
    HCOMM_WINDOW_BIND_MEM_HANDLE = 1,
} HcommWindowBindType;

typedef struct {
    void *symWin;
    uint64_t baseOffset;
    uint64_t bytes;
    uint64_t windowBytes;
} HcommSymWindowBindDesc;

typedef struct {
    HcommMemHandle mem;
    const char *memTag;
    CommMem localMem;
    uint64_t bytes;
} HcommMemHandleBindDesc;

typedef struct {
    CommAbiHeader header;
    HcommWindowBindType bindType;
    union {
        HcommSymWindowBindDesc sym;
        HcommMemHandleBindDesc mem;
    };
    uint64_t flags;
    uint64_t reserved[6];
} HcommTeamBindWindowDesc;

typedef struct {
    uint32_t signalCount;
    uint32_t counterCount;
    uint32_t barrierCount;
    uint32_t reserved0;
    uint64_t reserved[6];
} HcommTeamWorkSpaceRequirement;

typedef struct {
    CommAbiHeader header;
    HcommTeamWorkSpaceRequirement requirement;
    CommMem shadowMem;
    HcommWindowHandle symWindow;
    uint64_t flags;
    uint64_t reserved[6];
} HcommTeamBindWorkSpaceDesc;

/* ===== team 生命周期 ===== */
HcommResult HcommTeamCreateTeam(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc, HcommTeamHandle *team,
    HcommTeamWorkSpaceRequirement *outRequirement);
HcommResult HcommTeamDestroy(HcommTeamHandle team);

/* ===== team 资源绑定 ===== */
HcommResult HcommTeamBindChannels(HcommTeamHandle team, const HcommTeamBindChannelsDesc *desc);
HcommResult HcommTeamBindWindow(HcommTeamHandle team, const HcommTeamBindWindowDesc *desc,
                                HcommWindowHandle *handle);
HcommResult HcommTeamBindWorkSpace(HcommTeamHandle team, const HcommTeamBindWorkSpaceDesc *desc);

HcommResult HcommWindowDestroy(HcommWindowHandle handle);

#ifdef __cplusplus
}
#endif // __cplusplus
#endif // HCOMM_TEAM_H