/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hcomm_team_mgr.h"

#include "log.h"

using namespace hcomm;

HcommResult HcommTeamCreate(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc,
                               HcommTeamHandle *team, uint64_t *outWorkSpaceSize)
{
    return static_cast<HcommResult>(
        HcommTeamMgr::GetInstance().TeamCreate(worldTeam, desc, team, outWorkSpaceSize));
}

HcommResult HcommTeamDestroy(HcommTeamHandle team)
{
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().TeamDestroy(team));
}

HcommResult HcommTeamBindChannels(HcommTeamHandle team, const HcommTeamBindChannelsDesc *desc)
{
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().BindChannels(team, desc));
}

HcommResult HcommTeamBindWorkSpace(HcommTeamHandle team, const HcommTeamBindWorkSpaceDesc *desc)
{
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().BindWorkSpace(team, desc));
}

HcommResult HcommTeamWindowRegister(HcommTeamHandle team, HcommWindowHandle *handle)
{
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().WindowRegister(team, handle));
}

HcommResult HcommTeamBindWindow(HcommTeamHandle team, HcommWindowHandle handle,
                                   const HcommTeamBindWindowDesc *desc)
{
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().BindWindow(team, handle, desc));
}

HcommResult HcommTeamWindowDestroy(HcommWindowHandle handle)
{
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().WindowDestroy(handle));
}

HcommResult HcommTeamGetWorldTeamIds(HcommTeamHandle team, const uint32_t **worldTeamIds,
                                        uint32_t *memberNum)
{
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().GetWorldTeamIds(team, worldTeamIds, memberNum));
}

HcommResult HcommTeamGetNetLayer(HcommTeamHandle team, uint32_t *netLayer)
{
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().GetNetLayer(team, netLayer));
}
