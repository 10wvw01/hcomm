/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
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
#include "hcomm_res_defs.h"
#include "hcomm_team.h"
#include "hccl_types.h"

#ifndef HCOMM_WEAK_SYMBOL
#define HCOMM_WEAK_SYMBOL __attribute__((weak))
#endif

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

typedef struct {
    CommAbiHeader header;
    const uint32_t *rankIds;     /* 用户希望填写的rankids */
    uint32_t  rankNum;
    uint32_t  selfRankId;
    uint32_t  netLayer;     /* 用户希望使用的网络层，0表示默认选择 */
    CommProtocol protocol;  /* 用户希望使用的通信协议，0表示默认选择, 1个team仅支持一个协议 */
    HcommTeamWorkSpaceRequirement requirement;

    uint64_t flags;
    uint64_t reserved[6];
} HcclTeamCreateDesc;

/* 给定 subTeam + comm，使用 HCOMM Channel 创建并 bind channels（含 mem 交换） */
typedef struct {
    CommAbiHeader   header;
    CommEngine      engine;             /* COMM_ENGINE_AICPU_TS / CCU 等 */
    uint32_t        notifyNum;
    CommProtocol    protocol;         /* 例如 COMM_PROTOCOL_HCCS / UBC_TP / UBOE */
    uint32_t        channelCnt;      /*  用户可以自行指定channel个数 */
    uint64_t        flags;
    uint64_t        reserved[6];
} HcclTeamCreateChannelDesc;

/**
 * @brief Create a world team for HCCL communication.
 *
 * @param comm A pointer identifying the initialized communication resource.
 * @param worldTeam A pointer identifying the created world team handle.
 * @return HcclResult
 * @see HcclTeamDestroy()
 */
extern HcclResult HcclWorldTeamCreate(HcclComm comm, const HcclTeamCreateDesc *desc,
    HcommTeamHandle *worldTeam) HCOMM_WEAK_SYMBOL;

/**
 * @brief Create a sub team for HCCL communication.
 *
 * @param worldTeam A pointer identifying the world team handle.
 * @param desc A pointer identifying the sub team creation description.
 * @param team A pointer identifying the created sub team handle.
 * @return HcclResult
 * @see HcclTeamDestroy()
 */
extern HcclResult HcclSubTeamCreate(HcommTeamHandle worldTeam, const HcclTeamCreateDesc *desc,
                            HcommTeamHandle *team) HCOMM_WEAK_SYMBOL;

/**
 * @brief Destroy a team for HCCL communication.
 *
 * @param team A pointer identifying the team handle to be destroyed.
 * @return HcclResult
 * @see HcclCommDestroy()
 */
extern HcclResult HcclTeamDestroy(HcommTeamHandle team) HCOMM_WEAK_SYMBOL;

/**
 * @brief Register a memory window for HCCL communication.
 *
 * @param comm A pointer identifying the communication resource based on.
 * @param team A pointer identifying the team handle.
 * @param localMem A pointer identifying the user memory address.
 * @param window A pointer identifying the registered memory window handle.
 * @return HcclResult
 * @see HcclTeamWindowDeregister()
 */
// 要保证所有team上的rank都调用, 只能给put接口用,加个flag指示是否为对称内存
// HcclTeamWindowRegister生成的windows必须要调用HcclTeamChannelsCreate之后才能生效，如果只创建不调用无法使用该windows
extern HcclResult HcclTeamWindowRegister(HcclComm comm, HcommTeamHandle team,
                                         const CommMem localMem, HcommWindowHandle *window, uint32_t flag) HCOMM_WEAK_SYMBOL;

/**
 * @brief Deregister a memory window for HCCL communication.
 *
 * @param team A pointer identifying the team handle.
 * @param window A pointer identifying the registered memory window handle.
 * @return HcclResult
 * @see HcclTeamWindowRegister()
 */
extern HcclResult HcclTeamWindowDeregister(HcommTeamHandle team, HcommWindowHandle window) HCOMM_WEAK_SYMBOL;

/**
 * @brief Create channels for a team for HCCL communication.
 *
 * @param   team A pointer identifying the team handle.
 * @param   desc A pointer identifying the team channel creation description.
 * @return  HcclResult
 * @see HcclTeamChannelsDestroy()
 */
/* 按 team中的member顺序建立到每个 peer 的 channel，mem 走 HCOMM MemReg/Exchange */
// HcclTeamCreateChannels里处理symm, 需要注意channel的销毁与该接口间的时序关系
extern HcclResult HcclTeamChannelsCreate(HcclComm comm, HcommTeamHandle team,
                                         const HcclTeamCreateChannelDesc *desc) HCOMM_WEAK_SYMBOL;

/**
 * @brief Destroy channels for a team for HCCL communication.
 *
 * @param   team A pointer identifying the team handle.
 * @return  HcclResult
 * @see HcclTeamChannelsCreate()
 */
extern HcclResult HcclTeamChannelsDestroy(HcommTeamHandle team) HCOMM_WEAK_SYMBOL;
#ifdef __cplusplus
}
#endif // __cplusplus
#endif // HCCL_TEAM_H