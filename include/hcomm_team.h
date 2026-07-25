/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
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

enum HcommTeamWindowFlag {
    HCOMM_TEAM_WINDOW_FLAG_DEFAULT = 0,
    HCOMM_TEAM_WINDOW_FLAG_SYMMETRIC = 1
};

typedef struct {
    CommAbiHeader header;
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
    CommProtocol protocol;  /* 用户希望使用的通信协议，0表示默认选择, 1个team仅支持一个协议 */
    uint64_t flags;
    uint64_t reserved[128];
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
    HCOMM_WINDOW_BIND_TEAM_WIN = 1,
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
    uint64_t *workSpaceSize);
HcommResult HcommTeamDestroy(HcommTeamHandle team);

// 加一个flag指示是否为对称内存
HcommResult HcommTeamWindowRegister(HcommTeamHandle team, const HcommTeamBindWindowDesc *desc,
                                    HcommWindowHandle *handle, uint32_t flag);
HcommResult HcommTeamWindowDeregister(HcommTeamHandle team, HcommWindowHandle handle);

/* ===== team 资源绑定 ===== */
HcommResult HcommTeamBindChannels(HcommTeamHandle team, const HcommTeamBindChannelsDesc *desc);
HcommResult HcommTeamBindWorkSpace(HcommTeamHandle team, const HcommTeamBindWorkSpaceDesc *desc);
HcommResult HcommTeamBindWindow(HcommTeamHandle team, const HcommTeamBindWindowDesc *desc);

#ifdef __cplusplus
}
#endif // __cplusplus
#endif // HCOMM_TEAM_H