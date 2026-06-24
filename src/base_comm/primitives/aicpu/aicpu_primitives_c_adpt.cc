/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hccl_ain.h"
#include "aicpu_primitives_c_adpt.h"
#include "hcomm_res_entity_defs.h"
#include "ub_transport_lite_impl.h"
#include "symmetric_memory.h"
#include "dev_buffer.h"
#include "orion_adapter_rts.h"

/**
 * @note 职责：aicpu通信引擎的数据面接口（通信原语）的C到C++适配
 */

using namespace Hccl;

// GetAllSymmetricChannelHandles每次返回累积的所有channel（新channel追加到末尾），
// 用此表记录每个comm各remoteRank已处理过的数组长度，下次只取尾部新增部分。
static std::unordered_map<void*, std::unordered_map<uint32_t, uint32_t>> g_devCommChannelOffset;
static std::mutex g_devCommChannelOffsetMutex;

HcclResult HcclDevCommCreate(HcclComm comm, const HcclDevCommReq *reqs, HcclDevComm *devComm)
{
    CHK_PTR_NULL(comm);
    CHK_PTR_NULL(reqs);
    CHK_PTR_NULL(devComm);
    hccl::hcclComm* hcclComm = static_cast<hccl::hcclComm *>(comm);
    hccl::CollComm* collComm = hcclComm->GetCollComm();
    CHK_PTR_NULL(collComm);

    HcclDevComm *devCommHost = collComm->GetDevCommHost();
    CHK_PTR_NULL(devCommHost);
    uint32_t rankSize = collComm->GetRankSize();
    uint32_t rankId = collComm->GetMyRankId();

    devCommHost->abiHeader = reqs->abiHeader;
    devCommHost->rankSize = rankSize;
    devCommHost->rankId = rankId;
    HCCL_INFO("[%s] start, comm[%s], rankSize[%u], rankId[%u]",
        __func__, collComm->GetCommId(), rankSize, rankId);

    std::unordered_map<uint32_t, std::vector<ChannelHandle>> rankChannels;
    CHK_RET(collComm->GetAllSymmetricChannelHandles(rankChannels)); // 每次都会返回所有的channel

    // 获取该comm已处理的channel偏移表
    std::lock_guard<std::mutex> offsetLock(g_devCommChannelOffsetMutex);
    auto &offsetMap = g_devCommChannelOffset[collComm];

    std::vector<ChannelEntity *> hostEntityArray(rankSize, nullptr);
    std::vector<uint32_t> hostEntityNumPerRank(rankSize, 0);
    std::vector<std::shared_ptr<DevBuffer>> devRankEntityBuffers;
    bool hasAivChannel = false;

    // 遍历所有的rank，只处理本次新增的channel（追加到数组末尾的部分）
    for (auto &entry : rankChannels) {
        uint32_t remoteRank = entry.first;
        std::vector<ChannelHandle> &channelHandles = entry.second;

        if (remoteRank >= rankSize) {
            HCCL_ERROR("[%s] remoteRank[%u] is invalid, rankSize[%u]",
                __func__, remoteRank, rankSize);
            return HCCL_E_PARA;
        }

        uint32_t prevOffset = 0;
        auto offsetIt = offsetMap.find(remoteRank);
        if (offsetIt != offsetMap.end()) {
            prevOffset = offsetIt->second;
        }

        // 没有新增channel，跳过
        if (channelHandles.size() <= prevOffset) {
            continue;
        }

        std::vector<ChannelEntity *> devEntitiesForRank; // 存的是device指针
        for (uint32_t idx = prevOffset; idx < channelHandles.size(); ++idx) {
            ChannelEntity *devEntityPtr =
                reinterpret_cast<ChannelEntity *>(static_cast<uintptr_t>(channelHandles[idx]));
            CHK_PTR_NULL(devEntityPtr);

            // 只处理AIV URMA的channel
            if (devEntityPtr->protocol != COMM_PROTOCOL_UBC_CTP &&
                devEntityPtr->protocol != COMM_PROTOCOL_UBC_TP &&
                devEntityPtr->protocol != COMM_PROTOCOL_UBOE) {
                continue;
            }
            if (devEntityPtr->engine == COMM_ENGINE_AIV) {
                devEntitiesForRank.push_back(devEntityPtr);
                hasAivChannel = true;
            }
        }

        // 记录本次已处理到的位置
        offsetMap[remoteRank] = static_cast<uint32_t>(channelHandles.size());

        if (devEntitiesForRank.empty()) {
            HCCL_INFO("[%s] between localRank[%u] - remoteRank[%u] has no new AIV URMA channel",
                __func__, rankId, remoteRank);
            continue;
        }

        uint32_t numChannels = static_cast<uint32_t>(devEntitiesForRank.size());
        hostEntityNumPerRank[remoteRank] = numChannels;

        size_t rankEntitySize = numChannels * sizeof(ChannelEntity);
        std::shared_ptr<DevBuffer> devRankEntity = std::make_shared<DevBuffer>(rankEntitySize);
        CHK_SMART_PTR_NULL(devRankEntity);
        devRankEntityBuffers.push_back(devRankEntity);

        for (uint32_t i = 0; i < numChannels; ++i) {
            void *dst = reinterpret_cast<void *>(
                devRankEntity->GetAddr() + i * sizeof(ChannelEntity));
            HrtMemcpy(dst, sizeof(ChannelEntity), devEntitiesForRank[i], sizeof(ChannelEntity),
                Hccl::rtMemcpyKind_t::RT_MEMCPY_DEVICE_TO_DEVICE);
        }

        hostEntityArray[remoteRank] =
            reinterpret_cast<ChannelEntity *>(devRankEntity->GetAddr());
    }

    size_t entityArraySize = rankSize * sizeof(ChannelEntity *);
    std::shared_ptr<DevBuffer> devEntityArray = std::make_shared<DevBuffer>(entityArraySize);
    CHK_SMART_PTR_NULL(devEntityArray);

    size_t entityNumPerRankSize = rankSize * sizeof(uint32_t);
    std::shared_ptr<DevBuffer> devEntityNumPerRank = std::make_shared<DevBuffer>(entityNumPerRankSize);
    CHK_SMART_PTR_NULL(devEntityNumPerRank);

    HrtMemcpy(reinterpret_cast<void *>(devEntityArray->GetAddr()), entityArraySize,
        hostEntityArray.data(), entityArraySize, Hccl::rtMemcpyKind_t::RT_MEMCPY_HOST_TO_DEVICE);
    HrtMemcpy(reinterpret_cast<void *>(devEntityNumPerRank->GetAddr()), entityNumPerRankSize,
        hostEntityNumPerRank.data(), entityNumPerRankSize, Hccl::rtMemcpyKind_t::RT_MEMCPY_HOST_TO_DEVICE);

    if (hasAivChannel) {
        if (devCommHost->AivRes == nullptr) {
            std::shared_ptr<DevBuffer> devAivRes = std::make_shared<DevBuffer>(sizeof(AivRes));
            CHK_SMART_PTR_NULL(devAivRes);
            devCommHost->AivRes = reinterpret_cast<void *>(devAivRes->GetAddr());
        }

        // 开辟一段device侧的sizeof(uint64_t * rankSize)大的内存，地址指针赋给该Shadows
        size_t ainSignalShadowsSize = sizeof(uint64_t) * rankSize;
        std::shared_ptr<DevBuffer> devAinSignalShadows = std::make_shared<DevBuffer>(ainSignalShadowsSize);
        CHK_SMART_PTR_NULL(devAinSignalShadows);

        // 申请一块device内存给barrier使用
        size_t barrierBufferSize = (reqs->signalCount + reqs->counterCount) * sizeof(uint64_t);
        std::shared_ptr<DevBuffer> devBarrierBuffer = std::make_shared<DevBuffer>(barrierBufferSize);
        CHK_SMART_PTR_NULL(devBarrierBuffer);

        AivRes aivRes;
        aivRes.abiHeader = reqs->abiHeader;
        aivRes.entity = reinterpret_cast<ChannelEntity **>(devEntityArray->GetAddr());
        aivRes.entityNumPerRank = reinterpret_cast<uint32_t *>(devEntityNumPerRank->GetAddr());
        aivRes.ainSignalCount = reqs->signalCount;
        aivRes.ainCounterCount = reqs->counterCount;
        aivRes.ainSignalShadows = reinterpret_cast<uint64_t *>(devAinSignalShadows->GetAddr());
        aivRes.symMemPool = reinterpret_cast<uint64_t *>(devBarrierBuffer->GetAddr());

        HrtMemcpy(devCommHost->AivRes, sizeof(AivRes), &aivRes, sizeof(AivRes),
            Hccl::rtMemcpyKind_t::RT_MEMCPY_HOST_TO_DEVICE);
    }

    // 创建一块device内存存放HcclDevComm
    if (devComm == nullptr) {
        std::shared_ptr<DevBuffer> devMem = std::make_shared<DevBuffer>(sizeof(HcclDevComm));
        CHK_SMART_PTR_NULL(devMem);
        devComm = reinterpret_cast<HcclDevComm *>(devMem->GetAddr());
    }

    // 将devComm拷贝到device侧
    HrtMemcpy(reinterpret_cast<void *>(devComm), sizeof(HcclDevComm), devCommHost, sizeof(HcclDevComm),
        Hccl::rtMemcpyKind_t::RT_MEMCPY_HOST_TO_DEVICE);

    HCCL_RUN_INFO("[%s] Create devComm success, devComm[%p]", __func__, devComm);
    return HCCL_SUCCESS;
}

// 使用UBMEM协议初始化Team，暂不使用
// HcclTeam HcclTeamLsa(HcclComm comm)
// {

// }

// 使用URMA协议初始化Team，暂不使用
// HcclTeam HcclTeamNet(HcclComm comm)
// {

// }

HcclTeam HcclTeamWorld(HcclComm comm)
{
    HcclTeam team;
    if (comm == nullptr) {
        return team;
    }
    hccl::hcclComm* hcclComm = static_cast<hccl::hcclComm *>(comm);
    hccl::CollComm* collComm = hcclComm->GetCollComm();
    if (collComm == nullptr) {
        return team;
    }

    team.nRanks = collComm->GetRankSize();
    team.rank = collComm->GetMyRankId();
    team.stride = 1;
    team.ranks = nullptr;

    // CHK_RET(collComm->SetHcclTeam(team)); // Team在通信域里怎么存
    return team;
}

// HcclTeam HcclTeamWorld(HcclDevComm *comm) // device侧调用
// {

// }

// Team要挂在通信域下，要有个名字区分不同的Team
// 如果算子自己把Team带下去，就不需要用名字区分不同的team

HcclResult HcclTeamRankToWorld(const HcclDevComm &comm, HcclTeam team, uint32_t rank, uint32_t &worldRank)
{
    worldRank = comm.rankId + (rank - team.rank) * team.stride;
    return HCCL_SUCCESS;
}
