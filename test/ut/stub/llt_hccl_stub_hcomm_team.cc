/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

// Hcomm 层 team 接口桩：include/hcomm_team.h 仅声明、仓内无实现（HcommTeamGetNetLayer 连声明都没有，但
// src/coll_communicator_mgr/api_c_adpt/coll_comm_team_c_adpt.cc 已调用）。本文件提供桩函数体，编译入
// hccl_llt 共享库，使被测代码的未定义引用在库内解析；UT 通过 mockcpp 的 MOCKER(...) 拦截并设置返回值。
// 桩默认返回非零失败、不写出参，避免在未设置 MOCKER 时误进入成功分支。
#include "hcomm_team.h"
#include "hccl/hccl_types.h"

#ifdef __cplusplus
extern "C" {
#endif

HcommResult HcommTeamCreate(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc, HcommTeamHandle *team,
    uint64_t *outWorkSpaceSize)
{
    (void)worldTeam;
    (void)desc;
    if (team != nullptr) {
        *team = nullptr;
    }
    if (outWorkSpaceSize != nullptr) {
        *outWorkSpaceSize = 0;
    }
    return static_cast<HcommResult>(HCCL_E_INTERNAL);
}

HcommResult HcommTeamDestroy(HcommTeamHandle team)
{
    (void)team;
    return 0;
}

HcommResult HcommTeamBindChannels(HcommTeamHandle team, const HcommTeamBindChannelsDesc *desc)
{
    (void)team;
    (void)desc;
    return 0;
}

HcommResult HcommTeamBindWorkSpace(HcommTeamHandle team, const HcommTeamBindWorkSpaceDesc *desc)
{
    (void)team;
    (void)desc;
    return 0;
}

HcommResult HcommTeamWindowRegister(HcommTeamHandle team, HcommWindowHandle *handle)
{
    (void)team;
    if (handle != nullptr) {
        *handle = nullptr;
    }
    return static_cast<HcommResult>(HCCL_E_INTERNAL);
}

HcommResult HcommTeamBindWindow(HcommTeamHandle team, HcommWindowHandle *handle,
    const HcommTeamBindWindowDesc *desc)
{
    (void)team;
    (void)handle;
    (void)desc;
    return 0;
}

HcommResult HcommTeamWindowDestroy(HcommWindowHandle handle)
{
    (void)handle;
    return 0;
}

HcommResult HcommTeamGetWorldTeamIds(HcommTeamHandle team, uint32_t **worldTeamIds, uint32_t *memberNum)
{
    (void)team;
    if (worldTeamIds != nullptr) {
        *worldTeamIds = nullptr;
    }
    if (memberNum != nullptr) {
        *memberNum = 0;
    }
    return static_cast<HcommResult>(HCCL_E_INTERNAL);
}

// include/hcomm_team.h 未声明 HcommTeamGetNetLayer，但被测源码已调用；显式提供桩。
HcommResult HcommTeamGetNetLayer(HcommTeamHandle team, uint32_t *netLayer)
{
    (void)team;
    if (netLayer != nullptr) {
        *netLayer = 0;
    }
    return static_cast<HcommResult>(HCCL_E_INTERNAL);
}

#ifdef __cplusplus
}
#endif
