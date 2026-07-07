/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
 
#ifndef HCCL_TEAM_H
#define HCCL_TEAM_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <arpa/inet.h>
#include "hcomm_res_defs.h"
#include "hcomm_team.h"
#include "hccl_types.h"
#include "securec.h"

#include "hccl_team.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

typedef HcommTeamHandle     HcclTeamHandle;
typedef HcommWindowHandle   HcclWindowHandle;

typedef struct {
    CommAbiHeader header;
    uint32_t worldSize;
    uint32_t selfWorldRank;
    uint64_t flags;
    uint64_t reserved[6];
} HcclWorldTeamCreateDesc;

typedef struct {
    CommAbiHeader header;
    uint32_t *rankIds;     /* 用户希望填写的rankids */
    uint32_t  rankNum;
    uint32_t  selfRankId;

    uint64_t flags;
    uint64_t reserved[6];
} HcclSubTeamCreateDesc;

/* 给定 subTeam + comm，使用 HCOMM Channel 创建并 bind channels（含 mem 交换） */
typedef struct {
    CommAbiHeader   header;
    CommEngine      engine;             /* COMM_ENGINE_AICPU_TS / CCU 等 */
    uint32_t        notifyNum;
    CommProtocol    protocol;         /* 例如 COMM_PROTOCOL_HCCS / UBC_TP / UBOE */
    uint32_t        contextCnt;      /*  用户可以自行指定channel个数 */
    uint64_t        flags;
    uint64_t        reserved[6];
} HcclTeamCreateChannelDesc;


/* 1 comm -> 1 worldTeam */
HcclResult HcclWorldTeamCreate(HcclComm comm, const HcclWorldTeamCreateDesc *desc,
                               HcclTeamHandle *worldTeam);
HcclResult HcclTeamCreateSubTeam(HcclTeamHandle worldTeam, const HcclSubTeamCreateDesc *desc,
                                 HcclTeamHandle *team);
HcclResult HcclTeamDestroy(HcclTeamHandle team);
HcclResult HcclTeamMemRegister(HcclComm comm, HcclTeamHandle team,
                                                    const char* memTag,
                                                    const CommMem* localMem);
/* 按 team.worldRankIds[] 顺序建立到每个 peer 的 channel，mem 走 HCOMM MemReg/Exchange */
HcclResult HcclTeamCreateAndBindChannels(HcclComm comm, HcclTeamHandle team,
                                         const HcclTeamCreateChannelDesc *desc);

                                         /* 注册一个 window 资源并 bind 到 team */
HcclResult HcclTeamBindWindow(HcclComm comm, HcclTeamHandle team,
                                         const char *memTag,
                                         const CommMem *localMem,
                                         HcclWindowHandle *window);


#ifdef __cplusplus
}
#endif // __cplusplus
#endif // HCCL_TEAM_H