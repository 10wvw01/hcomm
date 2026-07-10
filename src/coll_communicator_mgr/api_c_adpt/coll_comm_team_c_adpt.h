/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef COLL_COMM_TEAM_C_ADPT_H
#define COLL_COMM_TEAM_C_ADPT_H

#include "hccl_types.h"
#include "hccl_team.h"
#include "hcomm_team.h"
#include <stdint.h>

/* team window 内部注册内存使用的保留前缀，禁止用户在 HcclCommMemReg 中使用 */
constexpr const char * HCCL_TEAM_WORKSPACE_TAG_PREFIX = "__hccl_team_workspace__";
constexpr const char *HCCL_TEAM_USERMEM_TAG_PREFIX = "__hccl_team_usermem__";

/* team ABI 头部常量，与 hcomm 层 team desc 约定一致 */
static const uint32_t HCCL_TEAM_MAGIC_WORD = 0x0f0f0fe1U;
static const uint32_t HCCL_TEAM_VERSION = 1U;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @note 职责：集合通信的通信域HcclTeam管理的C接口声明（暂未对外的接口）
 */

extern HcclResult HcclTeamMemberIdToRankId(HcommTeamHandle team, uint32_t memberId, uint32_t *rankId);

#ifdef __cplusplus
}
#endif // __cplusplus

#endif // COLL_COMM_TEAM_C_ADPT_H