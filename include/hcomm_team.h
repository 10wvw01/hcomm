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

// device 侧 HcommTeam 结构体的地址，可在 device 上直接解引用
typedef void *HcommTeamHandle;

typedef void *HcommWindowHandle;

typedef struct {
    uint32_t signalCount;
    uint32_t counterCount;
    uint32_t barrierCount;
    uint64_t reserved[6];
} HcommTeamWorkSpaceRequirement;

typedef struct {
    CommAbiHeader header;
    uint32_t memberNum;
    uint32_t selfMemberId;
    const uint32_t *worldMemberIds;     // 必填，长度是memberNum
    uint32_t netLayer;                  // team 所在的网络层次
    HcommTeamWorkSpaceRequirement requirement;
    uint64_t flags;
    uint64_t reserved[6];
} HcommTeamCreateDesc;

// BindChannels 为追加模式：多次调用时 channel 句柄累积，不覆盖旧值
typedef struct {
    CommAbiHeader header;
    uint32_t memberNum;
    uint64_t *channelNumPerMember;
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
    void *devSymWin;        // HCCL 已构建设备侧 SymmetricWindow 的地址
    void *devRemoteMems;    // HCCL 已构建设备侧 CommMem 数组的地址
    uint32_t memberNum;
    uint64_t flags;
    uint64_t reserved[6];
} HcommTeamBindWindowDesc;

// BindWorkSpace 为替换模式：重复调用会释放旧 workspace 再重新绑定
typedef struct {
    CommAbiHeader header;
    CommMem *remoteMems;
    uint64_t remoteMemNum;
    uint64_t flags;
    uint64_t reserved[6];
} HcommTeamBindWorkSpaceDesc;

/* ===== team 生命周期 ===== */
HcommResult HcommTeamCreate(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc, HcommTeamHandle *team,
    uint64_t *outWorkSpaceSize);
HcommResult HcommTeamDestroy(HcommTeamHandle team);

/* ===== team 资源绑定 ===== */
HcommResult HcommTeamBindChannels(HcommTeamHandle team, const HcommTeamBindChannelsDesc *desc);
HcommResult HcommTeamBindWorkSpace(HcommTeamHandle team, const HcommTeamBindWorkSpaceDesc *desc);
HcommResult HcommTeamWindowRegister(HcommTeamHandle team, HcommWindowHandle *handle);
HcommResult HcommTeamBindWindow(HcommTeamHandle team, HcommWindowHandle handle,
                                  const HcommTeamBindWindowDesc *desc);
HcommResult HcommTeamWindowDestroy(HcommWindowHandle handle);

/* ===== team 查询 ===== */
HcommResult HcommTeamGetWorldTeamIds(HcommTeamHandle team, const uint32_t **worldTeamIds, uint32_t *memberNum);
HcommResult HcommTeamGetNetLayer(HcommTeamHandle team, uint32_t *netLayer);

#ifdef __cplusplus
}
#endif // __cplusplus
#endif // HCOMM_TEAM_H
