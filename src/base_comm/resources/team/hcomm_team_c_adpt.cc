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
#include "hcomm_team_c_adpt.h"

#include "log.h"

using namespace hcomm;

HcommResult HcommTeamCreate(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc,
                               HcommTeamHandle *team, uint64_t *outWorkSpaceSize)
{
    CHK_PTR_NULL(desc);
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(outWorkSpaceSize);
    CHK_PRT_RET(desc->memberNum == 0,
        HCCL_ERROR("[HcommTeamCreate] memberNum is 0"), HCCL_E_PARA);
    CHK_PRT_RET(desc->selfMemberId >= desc->memberNum,
        HCCL_ERROR("[HcommTeamCreate] selfMemberId[%u] >= memberNum[%u]",
            desc->selfMemberId, desc->memberNum), HCCL_E_PARA);
    CHK_PRT_RET(desc->worldMemberIds == nullptr,
        HCCL_ERROR("[HcommTeamCreate] worldMemberIds is null"), HCCL_E_PARA);
    return static_cast<HcommResult>(
        HcommTeamMgr::GetInstance().TeamCreate(worldTeam, desc, team, outWorkSpaceSize));
}

HcommResult HcommTeamDestroy(HcommTeamHandle team)
{
    CHK_PTR_NULL(team);
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().TeamDestroy(team));
}

HcommResult HcommTeamBindChannels(HcommTeamHandle team, const HcommTeamBindChannelsDesc *desc)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(desc);
    CHK_PTR_NULL(desc->channelNumPerMember);
    CHK_PTR_NULL(desc->channelsByMemberId);
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().BindChannels(team, desc));
}

HcommResult HcommTeamBindWorkSpace(HcommTeamHandle team, const HcommTeamBindWorkSpaceDesc *desc)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(desc);
    // remoteMemNum==0（无peer或远端未交换）时remoteMems允许为nullptr，不视为非法。
    CHK_PRT_RET(desc->remoteMemNum > 0 && desc->remoteMems == nullptr,
        HCCL_ERROR("[HcommTeamBindWorkSpace] remoteMemNum[%llu] > 0 but remoteMems is null",
            static_cast<unsigned long long>(desc->remoteMemNum)), HCCL_E_PTR);
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().BindWorkSpace(team, desc));
}

HcommResult HcommTeamWindowRegister(HcommTeamHandle team, HcommWindowHandle *handle)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(handle);
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().WindowRegister(team, handle));
}

HcommResult HcommTeamBindWindow(HcommTeamHandle team, HcommWindowHandle handle,
                                   const HcommTeamBindWindowDesc *desc)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(handle);
    CHK_PTR_NULL(desc);
    CHK_PTR_NULL(desc->mems);
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().BindWindow(team, handle, desc));
}

HcommResult HcommTeamWindowDestroy(HcommWindowHandle handle)
{
    CHK_PTR_NULL(handle);
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().WindowDestroy(handle));
}

HcommResult HcommTeamGetWorldTeamIds(HcommTeamHandle team, uint32_t **worldTeamIds,
                                        uint32_t *memberNum)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(worldTeamIds);
    CHK_PTR_NULL(memberNum);
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().GetWorldTeamIds(team, worldTeamIds, memberNum));
}

HcommResult HcommTeamGetNetLayer(HcommTeamHandle team, uint32_t *netLayer)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(netLayer);
    return static_cast<HcommResult>(HcommTeamMgr::GetInstance().GetNetLayer(team, netLayer));
}
