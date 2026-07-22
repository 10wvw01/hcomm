/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hccl_team.h"
#include "hcomm_team.h"
#include "coll_comm_team_c_adpt.h"

#include <string>
#include <utility>
#include <vector>
#include "hccl/hccl_res.h"
#include "hccl/hccl_rank_graph.h"
#include "hccl_comm_pub.h"
#include "adapter_rts_common.h"
#include "hccl_team_mgr.h"

using namespace hccl;

/**
 * @note 职责：集合通信的通信域HcclTeam管理的C接口的C到C++适配
 */

/* 在 rankIds 中查找 selfRankId 的下标作为 memberId。
 * 例如 rankIds=[1,3,5,7]，selfRankId=3，则 selfMemberId=1。未找到返回 HCCL_E_PARA。 */
static HcclResult FindSelfMemberId(const HcclTeamCreateDesc *desc, uint32_t &selfMemberId)
{
    for (uint32_t i = 0; i < desc->rankNum; i++) {
        if (desc->rankIds[i] == desc->selfRankId) {
            selfMemberId = i;
            return HCCL_SUCCESS;
        }
    }
    HCCL_ERROR("[FindSelfMemberId] selfRankId[%u] not found in rankIds", desc->selfRankId);
    return HCCL_E_PARA;
}

/* 从 HcclTeamCreateDesc 填充 HcommTeamCreateDesc（worldMemberIds 直接赋值为 desc->rankIds）。 */
static void FillHcommTeamCreateDesc(const HcclTeamCreateDesc *desc, uint32_t selfMemberId,
    HcommTeamCreateDesc &hcommDesc)
{
    hcommDesc.header.version = HCCL_TEAM_VERSION;
    hcommDesc.header.magicWord = HCCL_TEAM_MAGIC_WORD;
    hcommDesc.header.size = sizeof(HcommTeamCreateDesc);
    hcommDesc.header.reserved = 0;
    hcommDesc.memberNum = desc->rankNum;
    hcommDesc.selfMemberId = selfMemberId;
    hcommDesc.worldMemberIds = desc->rankIds;
    hcommDesc.requirement.signalCount = desc->requirement.signalCount;
    hcommDesc.requirement.counterCount = desc->requirement.counterCount;
    hcommDesc.requirement.barrierCount = desc->requirement.barrierCount;
    hcommDesc.netLayer = desc->netLayer;
    hcommDesc.flags = desc->flags;
}

/* 申请 workspace 本地内存。失败时回滚已创建的 team（HcommTeamDestroy）。 */
static HcclResult AllocTeamWorkspace(HcommTeamHandle *team, uint64_t workSpaceSize, void *&workSpacePtr)
{
    workSpacePtr = nullptr;
    HcclResult mallocRet = hrtMalloc(&workSpacePtr, workSpaceSize);
    if (mallocRet != HCCL_SUCCESS || workSpacePtr == nullptr) {
        HCCL_ERROR("[AllocTeamWorkspace] hrtMalloc failed, ret[%d] size[%llu]", mallocRet, workSpaceSize);
        (void)HcommTeamDestroy(*team);
        *team = nullptr;
        return HCCL_E_MEMORY;
    }
    return HCCL_SUCCESS;
}

HcclResult HcclWorldTeamCreate(HcclComm comm, const HcclTeamCreateDesc *desc, HcommTeamHandle *worldTeam)
{
    CHK_PTR_NULL(comm);
    CHK_PTR_NULL(desc);
    CHK_PTR_NULL(worldTeam);
    CHK_PRT_RET(desc->rankNum == 0, HCCL_ERROR("[%s] rankNum is 0", __func__), HCCL_E_PARA);
    CHK_PRT_RET(desc->rankIds == nullptr, HCCL_ERROR("[%s] rankIds is null", __func__), HCCL_E_PTR);

    auto *hcclComm = static_cast<hccl::hcclComm *>(comm);
    CollComm *collComm = hcclComm->GetCollComm();
    CHK_PTR_NULL(collComm);
    const std::string commId = collComm->GetCommId();

    /* 0. 校验 desc 与通信域匹配：rankNum 等于通信域 rank 数，selfRankId 等于本 rank 在通信域的 rankId。 */
    uint32_t commRankSize = collComm->GetRankSize();
    uint32_t commSelfRankId = collComm->GetMyRankId();
    CHK_PRT_RET(desc->rankNum != commRankSize,
        HCCL_ERROR("[%s] rankNum[%u] and commRankSize[%u] is not equal, comm[%s]", __func__, desc->rankNum,
            commRankSize, commId.c_str()),
        HCCL_E_PARA);
    CHK_PRT_RET(desc->selfRankId != commSelfRankId,
        HCCL_ERROR("[%s] selfRankId[%u] and commMyRankId[%u] is not equal, comm[%s]", __func__, desc->selfRankId,
            commSelfRankId, commId.c_str()),
        HCCL_E_PARA);

    /* 1. selfRankId 是本 rank 的实际 rankId，需在 rankIds 中查找其下标作为 memberId。 */
    uint32_t selfMemberId = 0;
    CHK_RET(FindSelfMemberId(desc, selfMemberId));

    /* 2. 填充 HcommTeamCreateDesc，world team 无父 team，第一参传 nullptr。 */
    HcommTeamCreateDesc hcommDesc = {};
    FillHcommTeamCreateDesc(desc, selfMemberId, hcommDesc);

    /* 3. 调用 Hcomm 层创建 world team，outWorkSpaceSize 为需要本地申请的 workspace 字节数。 */
    uint64_t workSpaceSize = 0;
    HcommResult ret = HcommTeamCreate(nullptr, &hcommDesc, worldTeam, &workSpaceSize);
    CHK_PRT_RET(ret != 0 || *worldTeam == nullptr,
        HCCL_ERROR("[%s] HcommTeamCreate failed, comm[%s] ret[%d] rankNum[%u] selfRankId[%u]",
            __func__, commId.c_str(), ret, desc->rankNum, desc->selfRankId),
        (ret != 0) ? static_cast<HcclResult>(ret) : HCCL_E_INTERNAL);
    CHK_PRT_RET(workSpaceSize == 0, HCCL_ERROR("[%s] workSpaceSize is 0", __func__), HCCL_E_PARA);

    /* 4. 申请 workspace 本地内存，后续基于 channel 交换。失败时回滚已创建的 team。 */
    void *workSpacePtr = nullptr;
    CHK_RET(AllocTeamWorkspace(worldTeam, workSpaceSize, workSpacePtr));

    /* 5. 注册 worldTeam 到 HcclTeamMgr（存 workspace + collComm 反查），供 HcclSubTeamCreate/HcclTeamDestroy 反查。 */
    HcclResult regRet = HcclTeamMgr::GetInstance().RegisterWorldTeam(*worldTeam, collComm, workSpacePtr, workSpaceSize);
    if (regRet != HCCL_SUCCESS) {
        HCCL_ERROR("[%s] RegisterWorldTeam failed, comm[%s] ret[%d]", __func__, commId.c_str(), regRet);
        (void)HcommTeamDestroy(*worldTeam);
        *worldTeam = nullptr;
        return regRet;
    }

    HCCL_INFO("[%s] success, comm[%s] rankNum[%u] selfRankId[%u] selfMemberId[%u] workSpaceSize[%llu]",
        __func__, commId.c_str(), desc->rankNum, desc->selfRankId, selfMemberId, workSpaceSize);
    return HCCL_SUCCESS;
}

HcclResult HcclSubTeamCreate(HcommTeamHandle worldTeam, const HcclTeamCreateDesc *desc, HcommTeamHandle *team)
{
    CHK_PTR_NULL(worldTeam);
    CHK_PTR_NULL(desc);
    CHK_PTR_NULL(team);

    CHK_PRT_RET(desc->rankNum == 0, HCCL_ERROR("[%s] rankNum is 0", __func__), HCCL_E_PARA);
    CHK_PRT_RET(desc->rankIds == nullptr, HCCL_ERROR("[%s] rankIds is null", __func__), HCCL_E_PTR);

    /* selfRankId 是本 rank 的实际 rankId，需在 rankIds 中查找其下标作为 memberId。 */
    uint32_t selfMemberId = 0;
    CHK_RET(FindSelfMemberId(desc, selfMemberId));

    /* 1. 填充 HcommTeamCreateDesc：成员为 desc 的子集，父 team 为 worldTeam。 */
    HcommTeamCreateDesc hcommDesc = {};
    FillHcommTeamCreateDesc(desc, selfMemberId, hcommDesc);

    /* 2. 调用 Hcomm 层创建 sub team，outWorkSpaceSize 为需要本地申请的 workspace 字节数。 */
    uint64_t workSpaceSize = 0;
    HcommResult ret = HcommTeamCreate(worldTeam, &hcommDesc, team, &workSpaceSize);
    CHK_PRT_RET(ret != 0 || *team == nullptr,
        HCCL_ERROR("[%s] HcommTeamCreate failed, ret[%d] rankNum[%u] selfRankId[%u]",
            __func__, ret, desc->rankNum, desc->selfRankId),
        (ret != 0) ? static_cast<HcclResult>(ret) : HCCL_E_INTERNAL);
    CHK_PRT_RET(workSpaceSize == 0, HCCL_ERROR("[%s] workSpaceSize is 0", __func__), HCCL_E_PARA);

    /* 3. 申请 workspace 本地内存。失败时回滚已创建的 sub team。 */
    void *workSpacePtr = nullptr;
    CHK_RET(AllocTeamWorkspace(team, workSpaceSize, workSpacePtr));

    /* 4. 注册 sub team 到 HcclTeamMgr（建父子关系 + 存 workspace，collComm 取自 worldTeam 条目）。 */
    HcclResult regRet = HcclTeamMgr::GetInstance().RegisterSubTeam(worldTeam, *team, workSpacePtr, workSpaceSize);
    if (regRet != HCCL_SUCCESS) {
        HCCL_ERROR("[%s] RegisterSubTeam failed, ret[%d]", __func__, regRet);
        (void)HcommTeamDestroy(*team);
        *team = nullptr;
        return regRet;
    }

    HCCL_INFO("[%s] success, rankNum[%u] selfRankId[%u] selfMemberId[%u] workSpaceSize[%llu]",
        __func__, desc->rankNum, desc->selfRankId, selfMemberId, workSpaceSize);
    return HCCL_SUCCESS;
}

HcclResult HcclTeamDestroy(HcommTeamHandle team)
{
    CHK_PTR_NULL(team);

    /* 释放该 team 的 workspace（hrtFree）+ erase 条目。 */
    HcclTeamMgr::GetInstance().UnregisterTeam(team);

    HcommResult ret = HcommTeamDestroy(team);
    CHK_PRT_RET(ret != 0, HCCL_ERROR("[%s] HcommTeamDestroy failed, ret[%d]", __func__, ret),
        static_cast<HcclResult>(ret));

    HCCL_INFO("[%s] success", __func__);
    return HCCL_SUCCESS;
}

HcclResult HcclTeamMemberIdToRankId(HcommTeamHandle team, uint32_t memberId, uint32_t *rankId)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(rankId);

    uint32_t *worldTeamIds = nullptr;
    uint32_t memberNum = 0;
    HcommResult ret = HcommTeamGetWorldTeamIds(team, &worldTeamIds, &memberNum);
    CHK_PRT_RET(ret != 0 || worldTeamIds == nullptr,
        HCCL_ERROR("[%s] HcommTeamGetWorldTeamIds failed, team[%p] ret[%d]", __func__, team, ret),
        (ret != 0) ? static_cast<HcclResult>(ret) : HCCL_E_INTERNAL);
    CHK_PRT_RET(memberId >= memberNum,
        HCCL_ERROR("[%s] memberId[%u] >= memberNum[%u], team[%p]", __func__, memberId, memberNum, team), HCCL_E_PARA);

    *rankId = worldTeamIds[memberId];
    HCCL_INFO("[%s] success, team[%p] memberId[%u] rankId[%u]", __func__, team, memberId, *rankId);
    return HCCL_SUCCESS;
}

/* 注册 team 的 workspace 内存（team 粒度，仅首次注册一次）。
 * wsMemHandle 已存在则跳过注册；wsHandle 出参返回当前句柄（首次或已存在），供调用方日志使用。 */
static HcclResult RegisterTeamWorkspace(HcommTeamHandle team, const std::string &commId, CommMems *commMem,
    HcclMemHandle &wsHandle)
{
    wsHandle = HcclTeamMgr::GetInstance().GetTeamWsMemHandle(team);
    if (wsHandle != nullptr) {
        return HCCL_SUCCESS;
    }
    void *wsPtr = HcclTeamMgr::GetInstance().GetWorkSpacePtr(team);
    uint64_t wsSize = HcclTeamMgr::GetInstance().GetWorkSpaceSize(team);
    if (wsPtr == nullptr || wsSize == 0) {
        return HCCL_SUCCESS;
    }
    CommMem wsMem{};
    wsMem.type = COMM_MEM_TYPE_DEVICE;
    wsMem.addr = wsPtr;
    wsMem.size = wsSize;
    const std::string wsTag = HCCL_TEAM_WORKSPACE_TAG_PREFIX + commId + "_team_" +
        std::to_string(reinterpret_cast<uintptr_t>(team)) + "_addr_" +
        std::to_string(reinterpret_cast<uintptr_t>(wsPtr)) + "_size_" + std::to_string(wsSize);
    HcclResult ret = commMem->CommRegMem(wsTag, wsMem, &wsHandle);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[RegisterTeamWorkspace] register workspace failed, comm[%s] ret[%d] size[%llu]",
            commId.c_str(), ret, wsSize),
        ret);
    HcclTeamMgr::GetInstance().SetTeamWsMemHandle(team, wsHandle, wsTag);
    return HCCL_SUCCESS;
}

/* 重复注册检测：worldTeam 已注册过 window 且本次 localMem 是某 window 的 registeredLocalMem 的子集，则复用。
 * 命中复用时设 *window 并返回 true；否则返回 false。 */
static bool TryReuseWindow(HcommTeamHandle worldTeam, const CommMem &localMem, const std::string &commId,
    HcommTeamHandle team, HcommWindowHandle *window)
{
    HcommWindowHandle reusableWindow = nullptr;
    if (!HcclTeamMgr::GetInstance().FindReusableWindow(worldTeam, localMem, reusableWindow)) {
        return false;
    }
    *window = reusableWindow;
    HCCL_INFO("[TryReuseWindow] reuse registered window, comm[%s] team[%p] worldTeam[%p] window[%p]",
        commId.c_str(), team, worldTeam, *window);
    return true;
}

/* 非复用路径：在 worldTeam 上创建业务 window，注册 localMem（失败回滚 window），记录到 worldTeam 的 window 列表。 */
static HcclResult CreateNewWindow(HcommTeamHandle worldTeam, const CommMem &localMem, const std::string &commId,
    CommMems *commMem, HcommWindowHandle *window)
{
    HcommResult hRet = HcommTeamWindowRegister(worldTeam, window);
    if (hRet != 0 || *window == nullptr) {
        HCCL_ERROR("[CreateNewWindow] HcommTeamWindowRegister failed, comm[%s] worldTeam[%p] ret[%d]",
            commId.c_str(), worldTeam, hRet);
        *window = nullptr;
        return (hRet != 0) ? static_cast<HcclResult>(hRet) : HCCL_E_INTERNAL;
    }
    const std::string userTag = HCCL_TEAM_USERMEM_TAG_PREFIX + commId + "_addr_" +
        std::to_string(reinterpret_cast<uintptr_t>(localMem.addr)) + "_size_" + std::to_string(localMem.size);
    HcclMemHandle userHandle = nullptr;
    HcclResult ret = commMem->CommRegMem(userTag, localMem, &userHandle);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[CreateNewWindow] register localMem failed, comm[%s] ret[%d]", commId.c_str(), ret);
        (void)HcommTeamWindowDestroy(*window);
        *window = nullptr;
        return ret;
    }
    HcclTeamMgr::GetInstance().AddWorldTeamWindow(worldTeam, *window, localMem, userHandle, userTag);
    return HCCL_SUCCESS;
}

HcclResult HcclTeamWindowRegister(HcclComm comm, HcommTeamHandle team, const CommMem localMem,
    HcommWindowHandle *window)
{
    CHK_PTR_NULL(comm);
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(window);
    CHK_PRT_RET((localMem.type != COMM_MEM_TYPE_DEVICE) && (localMem.type != COMM_MEM_TYPE_HOST),
        HCCL_ERROR("[%s] localMem type[%d] must be device or host", __func__, localMem.type), HCCL_E_PARA);
    CHK_PRT_RET(localMem.addr == nullptr, HCCL_ERROR("[%s] localMem addr is null", __func__), HCCL_E_PTR);
    CHK_PRT_RET(localMem.size == 0, HCCL_ERROR("[%s] localMem size is 0", __func__), HCCL_E_PARA);

    auto *hcclComm = static_cast<hccl::hcclComm *>(comm);
    CollComm *collComm = hcclComm->GetCollComm();
    CHK_PTR_NULL(collComm);
    const std::string commId = collComm->GetCommId();

    /* 取入参 team 对应的 worldTeam，并校验 team 属于 comm 对应的 worldTeam。 */
    HcommTeamHandle worldTeam = HcclTeamMgr::GetInstance().FindWorldTeam(team);
    CHK_PRT_RET(worldTeam == nullptr,
        HCCL_ERROR("[%s] FindWorldTeam failed, team[%p] not registered", __func__, team), HCCL_E_PARA);
    CollComm *worldCollComm = HcclTeamMgr::GetInstance().FindCollComm(worldTeam);
    CHK_PRT_RET(worldCollComm->GetCommId() != commId,
        HCCL_ERROR("[%s] team[%p] not belong to comm[%s] worldTeam[%p]", __func__, team, commId.c_str(), worldTeam),
        HCCL_E_PARA);

    auto myRank = collComm->GetMyRank();
    CHK_PTR_NULL(myRank);
    CommMems *commMem = myRank->GetCommMems();

    HcclMemHandle wsHandle = nullptr;
    CHK_RET(RegisterTeamWorkspace(team, commId, commMem, wsHandle));

    if (TryReuseWindow(worldTeam, localMem, commId, team, window)) {
        return HCCL_SUCCESS;
    }

    CHK_RET(CreateNewWindow(worldTeam, localMem, commId, commMem, window));

    HCCL_INFO("[%s] success, comm[%s] team[%p] worldTeam[%p] wsHandle[%p] window[%p]", __func__, commId.c_str(),
        team, worldTeam, wsHandle, *window);
    return HCCL_SUCCESS;
}

HcclResult HcclTeamWindowDeregister(HcommTeamHandle team, HcommWindowHandle window)
{
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(window);

    /* 1. 取入参 team 对应的 worldTeam。 */
    HcommTeamHandle worldTeam = HcclTeamMgr::GetInstance().FindWorldTeam(team);
    CHK_PRT_RET(worldTeam == nullptr,
        HCCL_ERROR("[%s] FindWorldTeam failed, team[%p] not registered", __func__, team), HCCL_E_PARA);

    /* 2. 从 worldTeam 的 window 列表移除该 window 的记录（WindowInfo）。
     *    注：不注销 localMem 的 MemReg（由通信域析构兜底清理）；不处理 workspace（team 粒度，team 销毁时释放）。 */
    HcclTeamMgr::GetInstance().RemoveWorldTeamWindow(worldTeam, window);

    /* 3. 销毁 Hcomm 层 window。 */
    HcommResult ret = HcommTeamWindowDestroy(window);
    CHK_PRT_RET(ret != 0, HCCL_ERROR("[%s] HcommTeamWindowDestroy failed, ret[%d]", __func__, ret),
        static_cast<HcclResult>(ret));

    HCCL_INFO("[%s] success, team[%p] worldTeam[%p] window[%p]", __func__, team, worldTeam, window);
    return HCCL_SUCCESS;
}

/* 查询本rank到peerRank的link，填充 HcclChannelDesc 的 endpoint/protocol 字段。*/
static HcclResult FillChannelDescForPeer(HcclComm comm, HcommTeamHandle team, uint32_t selfRank, uint32_t peerRank, HcclChannelDesc &desc)
{
    uint32_t netLayer = 0;
    HcommResult hRet = HcommTeamGetNetLayer(team, &netLayer);
    CHK_PRT_RET(hRet != 0,
        HCCL_ERROR("[%s] HcommTeamGetNetLayer failed, ret[%d]", __func__, hRet),
        (hRet != 0) ? static_cast<HcclResult>(hRet) : HCCL_E_INTERNAL);

    CommLink *links = nullptr;
    uint32_t linkNum = 0;
    HcclResult ret = HcclRankGraphGetLinks(comm, netLayer, selfRank, peerRank, &links, &linkNum);
    if (ret != HCCL_SUCCESS || links == nullptr || linkNum == 0) {
        HCCL_ERROR("[%s] no link found from rank[%u] to rank[%u]", __func__, selfRank, peerRank);
        return HCCL_E_NOT_FOUND;
    }
    const CommLink &link = links[0];
    desc.remoteRank = peerRank;
    desc.channelProtocol = link.linkAttr.linkProtocol;
    desc.localEndpoint = link.srcEndpointDesc;
    desc.remoteEndpoint = link.dstEndpointDesc;
    return HCCL_SUCCESS;
}

HcclResult HcclTeamChannelsCreate(HcclComm comm, HcommTeamHandle team, const HcclTeamCreateChannelDesc *desc)
{
    CHK_PTR_NULL(comm);
    CHK_PTR_NULL(team);
    CHK_PTR_NULL(desc);
    CHK_PRT_RET(desc->channelCnt == 0, HCCL_ERROR("[%s] channelCnt is 0", __func__), HCCL_E_PARA);

    auto *hcclComm = static_cast<hccl::hcclComm *>(comm);
    CollComm *collComm = hcclComm->GetCollComm();
    CHK_PTR_NULL(collComm);
    const std::string commId = collComm->GetCommId();

    /* 1. 从 Hcomm 层取 team 成员信息：memberNum、worldTeamIds（下标=memberId，值=rankId）、selfMemberId。 */
    uint32_t *worldTeamIds = nullptr;
    uint32_t memberNum = 0;
    HcommResult getIdRet = HcommTeamGetWorldTeamIds(team, &worldTeamIds, &memberNum);
    CHK_PRT_RET(getIdRet != 0 || worldTeamIds == nullptr,
        HCCL_ERROR("[%s] HcommTeamGetWorldTeamIds failed, team[%p] ret[%d]", __func__, team, getIdRet),
        (getIdRet != 0) ? static_cast<HcclResult>(getIdRet) : HCCL_E_INTERNAL);
    CHK_PRT_RET(memberNum == 0, HCCL_ERROR("[%s] team[%p] memberNum is 0", __func__, team), HCCL_E_PARA);
    uint32_t selfRank = collComm->GetMyRankId();
    uint32_t selfMemberId = 0;
    bool selfFound = false;
    for (uint32_t m = 0; m < memberNum; m++) {
        if (worldTeamIds[m] == selfRank) {
            selfMemberId = m;
            selfFound = true;
            break;
        }
    }
    CHK_PRT_RET(!selfFound,
        HCCL_ERROR("[%s] selfRank[%u] not in team members", __func__, selfRank), HCCL_E_PARA);

    /* 2. 取 worldTeam 及其所有 window；收集 memHandles（team 的 wsMemHandle + 所有 window 的 localMemHandle）用于 channel 交换。 */
    HcommTeamHandle worldTeam = HcclTeamMgr::GetInstance().FindWorldTeam(team);
    CHK_PRT_RET(worldTeam == nullptr,
        HCCL_ERROR("[%s] FindWorldTeam failed, team[%p]", __func__, team), HCCL_E_PARA);
    std::vector<WindowInfo> windows = HcclTeamMgr::GetInstance().GetWorldTeamWindows(worldTeam);
    std::string wsMemTag = HcclTeamMgr::GetInstance().GetTeamWsMemTag(team);
    std::vector<HcclMemHandle> memHandles;
    {
        HcclMemHandle wsHandle = HcclTeamMgr::GetInstance().GetTeamWsMemHandle(team);
        if (wsHandle != nullptr) {
            memHandles.push_back(wsHandle);
        }
        for (const auto &win : windows) {
            if (win.localMemHandle != nullptr) {
                memHandles.push_back(win.localMemHandle);
            }
        }
    }

    /* 2.1 取 worldTeam 维度信息：window.mems 维度为 worldTeam memberNum，需把当前 team 的 memberId
     *     映射到 worldTeam 维 memberId（worldMemberId）。worldSelfMemberId 为本 rank 在 worldTeam 的下标。 */
    uint32_t *worldWorldTeamIds = nullptr;
    uint32_t worldMemberNum = 0;
    HcommResult worldIdRet = HcommTeamGetWorldTeamIds(worldTeam, &worldWorldTeamIds, &worldMemberNum);
    CHK_PRT_RET(worldIdRet != 0 || worldWorldTeamIds == nullptr,
        HCCL_ERROR("[%s] HcommTeamGetWorldTeamIds failed for worldTeam[%p] ret[%d]", __func__, worldTeam, worldIdRet),
        (worldIdRet != 0) ? static_cast<HcclResult>(worldIdRet) : HCCL_E_INTERNAL);
    CHK_PRT_RET(worldMemberNum == 0, HCCL_ERROR("[%s] worldTeam[%p] memberNum is 0", __func__, worldTeam), HCCL_E_PARA);
    uint32_t worldSelfMemberId = 0;
    bool worldSelfFound = false;
    for (uint32_t w = 0; w < worldMemberNum; w++) {
        if (worldWorldTeamIds[w] == selfRank) {
            worldSelfMemberId = w;
            worldSelfFound = true;
            break;
        }
    }
    CHK_PRT_RET(!worldSelfFound,
        HCCL_ERROR("[%s] selfRank[%u] not in worldTeam members", __func__, selfRank), HCCL_E_PARA);
    // curToWorld[m] = 当前 team memberId m 对应的 worldMemberId（按 world rank 反查 worldTeam 列表）
    std::vector<uint32_t> curToWorld(memberNum, 0);
    for (uint32_t m = 0; m < memberNum; m++) {
        uint32_t rank = worldTeamIds[m];
        for (uint32_t w = 0; w < worldMemberNum; w++) {
            if (worldWorldTeamIds[w] == rank) {
                curToWorld[m] = w;
                break;
            }
        }
    }

    /* 3. 对每个 peer member 创建 channelCnt 个 channel。
     *    channelsByMember[memberId] 存该 member 的 channel 句柄数组（self 为空）。 */
    uint32_t channelCnt = desc->channelCnt;
    std::vector<std::vector<ChannelHandle>> channelsByMember(memberNum);
    for (uint32_t m = 0; m < memberNum; m++) {
        if (m == selfMemberId) {
            continue; // 本 member 不建到自己的 channel
        }
        uint32_t peerRank = worldTeamIds[m];

        std::vector<HcclChannelDesc> channelDescs(channelCnt);
        HcclResult ret = HcclChannelDescInit(channelDescs.data(), channelCnt);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s] HcclChannelDescInit failed, ret[%d]", __func__, ret), ret);
        for (uint32_t c = 0; c < channelCnt; c++) {
            ret = FillChannelDescForPeer(comm, team, selfRank, peerRank, channelDescs[c]);
            CHK_PRT_RET(ret != HCCL_SUCCESS,
                HCCL_ERROR("[%s] FillChannelDescForPeer failed, peerRank[%u] ret[%d]", __func__, peerRank, ret), ret);
            channelDescs[c].notifyNum = desc->notifyNum;
            if (!memHandles.empty()) {
                channelDescs[c].memHandles = memHandles.data();
                channelDescs[c].memHandleNum = static_cast<uint32_t>(memHandles.size());
            }
        }

        channelsByMember[m].assign(channelCnt, 0);
        ret = HcclChannelAcquire(comm, desc->engine, channelDescs.data(), channelCnt, channelsByMember[m].data());
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s] HcclChannelAcquire failed, peerMember[%u] peerRank[%u] ret[%d]", __func__, m, peerRank,
                ret),
            ret);
    }

    /* 4. 构造 HcommTeamBindChannelsDesc，绑定 team 与 channel。 */
    std::vector<uint64_t> channelNumPerMember(memberNum, 0);
    std::vector<uint64_t *> channelsByMemberIdPtrs(memberNum, nullptr);
    // 保持各 member 的 channel 数组生命周期覆盖 BindChannels 调用
    for (uint32_t m = 0; m < memberNum; m++) {
        channelNumPerMember[m] = channelsByMember[m].size();
        channelsByMemberIdPtrs[m] = channelsByMember[m].data();
    }

    HcommTeamBindChannelsDesc bindDesc = {};
    bindDesc.header.version = HCCL_TEAM_VERSION;
    bindDesc.header.magicWord = HCCL_TEAM_MAGIC_WORD;
    bindDesc.header.size = sizeof(HcommTeamBindChannelsDesc);
    bindDesc.header.reserved = 0;
    bindDesc.memberNum = memberNum;
    bindDesc.channelNumPerMember = channelNumPerMember.data();
    bindDesc.channelsByMemberId = channelsByMemberIdPtrs.data();
    bindDesc.flags = desc->flags;

    HcommResult hRet = HcommTeamBindChannels(team, &bindDesc);
    CHK_PRT_RET(hRet != 0,
        HCCL_ERROR("[%s] HcommTeamBindChannels failed, comm[%s] ret[%d] memberNum[%u]", __func__, commId.c_str(), hRet,
            memberNum),
        static_cast<HcclResult>(hRet));

    /* 5. 收集所有 peer channel 的远端内存+tag，按 tag 区分：
     *    - workspace 远端（tag 匹配 team 的 wsMemTag）→ wsRemoteMems[memberId]（功能6 用）；
     *    - 各 window 的 localMem 远端（tag 匹配该 window 的 localMemTag）→ 按 (memberId, window) 索引存放。
     *    remoteMemsByWindow[windowIndex][memberId] = 该 peer 的远端 CommMem。
     *    wsRemoteMems 下标为 team memberId，长度=memberNum：selfMemberId 槽填本地 workspace 内存，其余槽填 peer 远端。 */
    std::vector<CommMem> wsRemoteMems(memberNum);
    // selfMemberId 槽填本地 workspace 内存
    void *localWsPtr = HcclTeamMgr::GetInstance().GetWorkSpacePtr(team);
    uint64_t localWsSize = HcclTeamMgr::GetInstance().GetWorkSpaceSize(team);
    if (localWsPtr != nullptr && localWsSize > 0) {
        wsRemoteMems[selfMemberId].type = COMM_MEM_TYPE_DEVICE;
        wsRemoteMems[selfMemberId].addr = localWsPtr;
        wsRemoteMems[selfMemberId].size = localWsSize;
    }
    // window.mems 维度为 worldTeam memberNum，peer 槽按 worldMemberId 索引，供 HcommTeamBindWindow 累加合并。
    std::vector<std::vector<CommMem>> remoteMemsByWindow(windows.size(), std::vector<CommMem>(worldMemberNum));
    for (uint32_t m = 0; m < memberNum; m++) {
        if (m == selfMemberId || channelsByMember[m].empty()) {
            continue;
        }
        uint32_t peerWorldMemberId = curToWorld[m]; // 当前 team memberId → worldTeam 维 memberId
        for (ChannelHandle channel : channelsByMember[m]) {
            if (channel == 0) {
                continue;
            }
            uint32_t memNum = 0;
            CommMem *remoteMems = nullptr;
            char **memTags = nullptr;
            HcclResult gRet = HcclChannelGetRemoteMems(comm, channel, &memNum, &remoteMems, &memTags);
            CHK_PRT_RET(gRet != HCCL_SUCCESS,
                HCCL_ERROR("[%s] HcclChannelGetRemoteMems failed, member[%u] ret[%d]", __func__, m, gRet), gRet);
            // 远端 rank 的 memTag 含远端 team 指针/addr，与本 rank 不同，不能精确匹配本 rank 的 wsMemTag/
            // localMemTag。按保留前缀区分：workspace 前缀 → wsRemoteMems[memberId]；usermem 前缀 → 按 peer 取首个填入
            uint32_t userMemFilled = 0; // 该 peer 已填入的 usermem 远端内存计数，对应 window 下标
            for (uint32_t r = 0; r < memNum; r++) {
                std::string tag = (memTags != nullptr && memTags[r] != nullptr) ? std::string(memTags[r]) : std::string();
                if (!wsMemTag.empty() &&
                    tag.compare(0, strlen(HCCL_TEAM_WORKSPACE_TAG_PREFIX), HCCL_TEAM_WORKSPACE_TAG_PREFIX) == 0) {
                    wsRemoteMems[m] = remoteMems[r]; // workspace 远端地址，按下标 memberId 存
                    continue;
                }
                // 匹配各 window 的 localMemTag
                if (userMemFilled < windows.size() &&
                    tag.compare(0, strlen(HCCL_TEAM_USERMEM_TAG_PREFIX), HCCL_TEAM_USERMEM_TAG_PREFIX) == 0) {
                    // 按peer遍历到的usermem远端内存顺序填入各window（集合一致性保证各rank window数相同）
                    // 槽位为 worldMemberId 维，供 window.mems 累加合并
                    remoteMemsByWindow[userMemFilled][peerWorldMemberId] = remoteMems[r];
                    userMemFilled++;
                }
            }
        }
    }

    /* 6. 对每个 window 调 HcommTeamBindWindow：peer 槽填该 window 的远端 user mem（worldMemberId 维），
     *    self 槽填本地 localMemHandle（worldSelfMemberId）。window.mems 为 worldTeam memberNum 维，支持多 team 累加。 */
    for (size_t w = 0; w < windows.size(); w++) {
        std::vector<CommMem> windowMems(worldMemberNum);
        // peer 槽：按 worldMemberId 填，非本 team peer 的槽为零值（由其他 team 的 ChannelsCreate 累加填充）
        for (uint32_t m = 0; m < worldMemberNum; m++) {
            if (m == worldSelfMemberId) {
                continue;
            }
            windowMems[m] = remoteMemsByWindow[w][m];
        }
        // self 槽填本地 localMemHandle（worldSelfMemberId 维）
        if (windows[w].localMemHandle != nullptr) {
            windowMems[worldSelfMemberId].type = COMM_MEM_TYPE_DEVICE;
            windowMems[worldSelfMemberId].addr = static_cast<void *>(windows[w].localMemHandle);
            windowMems[worldSelfMemberId].size = 0;
        }

        HcommTeamBindWindowDesc winDesc = {};
        winDesc.header.version = HCCL_TEAM_VERSION;
        winDesc.header.magicWord = HCCL_TEAM_MAGIC_WORD;
        winDesc.header.size = sizeof(HcommTeamBindWindowDesc);
        winDesc.header.reserved = 0;
        winDesc.bindType = HCOMM_WINDOW_BIND_MEM_HANDLE;
        winDesc.mems = windowMems.data();
        winDesc.memberNum = worldMemberNum;
        winDesc.flags = 0;
        HcommWindowHandle winHandle = windows[w].handle;
        HcommResult bindWinRet = HcommTeamBindWindow(team, winHandle, &winDesc);
        CHK_PRT_RET(bindWinRet != 0,
            HCCL_ERROR("[%s] HcommTeamBindWindow failed, comm[%s] team[%p] window[%p] ret[%d]", __func__,
                commId.c_str(), team, windows[w].handle, bindWinRet),
            static_cast<HcclResult>(bindWinRet));
    }

    /* 7. 功能4：调 HcommTeamBindWorkSpace 把收集的 workspace 远端内存绑定到 workspace。 */
    HcommTeamBindWorkSpaceDesc wsDesc = {};
    wsDesc.header.version = HCCL_TEAM_VERSION;
    wsDesc.header.magicWord = HCCL_TEAM_MAGIC_WORD;
    wsDesc.header.size = sizeof(HcommTeamBindWorkSpaceDesc);
    wsDesc.header.reserved = 0;
    wsDesc.remoteMems = wsRemoteMems.data();
    wsDesc.remoteMemNum = wsRemoteMems.size();
    wsDesc.flags = 0;
    HcommResult bindWsRet = HcommTeamBindWorkSpace(team, &wsDesc);
    CHK_PRT_RET(bindWsRet != 0,
        HCCL_ERROR("[%s] HcommTeamBindWorkSpace failed, comm[%s] team[%p] ret[%d] remoteMemNum[%zu]", __func__,
            commId.c_str(), team, bindWsRet, wsRemoteMems.size()),
        static_cast<HcclResult>(bindWsRet));

    HCCL_INFO("[%s] success, comm[%s] team[%p] memberNum[%u] channelCnt[%u] windowNum[%zu] wsRemoteMemNum[%zu]",
        __func__, commId.c_str(), team, memberNum, channelCnt, windows.size(), wsRemoteMems.size());
    return HCCL_SUCCESS;
}
