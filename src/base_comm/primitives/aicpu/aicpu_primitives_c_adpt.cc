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

#include <string>

/**
 * @note 职责：aicpu通信引擎的数据面接口（通信原语）的C到C++适配
 */

using namespace Hccl;

HcclResult HcclDevCommCreate(HcclComm comm, const HcclDevCommReq *reqs, void **devComm)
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
        __func__, collComm->GetCommId().c_str(), rankSize, rankId);

    std::unordered_map<uint32_t, std::vector<ChannelHandle>> rankChannels;
    CHK_RET(collComm->GetAllSymmetricChannelHandles(rankChannels)); // 每次都会返回所有的channel

    // host侧收集每个rank的channel handle数组及对应的channel数量
    std::vector<std::vector<ChannelHandle>> hostEntityPerRank(rankSize);
    std::vector<uint32_t> hostEntityNumPerRank(rankSize, 0);
    bool hasAivChannel = true; // TODO: 根据channel类型判断是否需要处理

    // 遍历所有的rank，把需要的channel收集起来
    // 1. 重复channel
    // 2. 无AIV URMA的channel
    // 3. HrtMemcpy可能抛异常
    for (const auto &entry : rankChannels) {
        uint32_t remoteRank = entry.first;
        const std::vector<ChannelHandle> &channelHandles = entry.second;

        if (remoteRank >= rankSize || channelHandles.empty()) {
            HCCL_ERROR("[%s] remoteRank[%u] is invalid or channelHandles is empty",
                __func__, remoteRank);
            return HCCL_E_PARA;
        }

        // for (ChannelHandle handle : channelHandles) {
            
        // }

        // if (devEntitiesForRank.empty()) {
        //     HCCL_INFO("[%s] between localRank[%u] - remoteRank[%u] has no AIV URMA channel",
        //         __func__, rankId, remoteRank);
        //     continue;
        // }

        // 将该remoteRank对应的所有channel handle收集到host侧，并记录channel数量
        hostEntityPerRank[remoteRank] = channelHandles;
        hostEntityNumPerRank[remoteRank] = static_cast<uint32_t>(channelHandles.size());
    }

    // 在device侧为每个rank开辟一段内存存放其channel handle数组(entity[rankId])，
    // 并用hostEntityPtrArray记录每个rank对应device侧channel数组的起始地址。
    // 这些device内存需由collComm保活，避免函数返回后被释放
    std::vector<ChannelHandle *> hostEntityPtrArray(rankSize, nullptr);
    for (uint32_t r = 0; r < rankSize; ++r) {
        // 重复创建时先删除该rank上次的旧buffer，释放device内存
        std::string perRankKey = "entityPerRank_" + std::to_string(r);
        if (hostEntityNumPerRank[r] == 0) {
            continue;
        }
        size_t perRankSize = hostEntityNumPerRank[r] * sizeof(ChannelHandle);
        std::shared_ptr<DevBuffer> devEntityPerRank = std::make_shared<DevBuffer>(perRankSize);
        CHK_SMART_PTR_NULL(devEntityPerRank);
        HrtMemcpy(reinterpret_cast<void *>(devEntityPerRank->GetAddr()), perRankSize,
            hostEntityPerRank[r].data(), perRankSize, Hccl::rtMemcpyKind_t::RT_MEMCPY_HOST_TO_DEVICE);
        hostEntityPtrArray[r] = reinterpret_cast<ChannelHandle *>(devEntityPerRank->GetAddr());
        collComm->AddDevCommDevBuffer(perRankKey, devEntityPerRank);
    }

    // 在device侧开辟一段内存存放channel指针数组(entity)
    size_t entityArraySize = rankSize * sizeof(ChannelHandle *);
    std::shared_ptr<DevBuffer> devEntityArray = std::make_shared<DevBuffer>(entityArraySize);
    CHK_SMART_PTR_NULL(devEntityArray);
    HrtMemcpy(reinterpret_cast<void *>(devEntityArray->GetAddr()), entityArraySize,
        hostEntityPtrArray.data(), entityArraySize, Hccl::rtMemcpyKind_t::RT_MEMCPY_HOST_TO_DEVICE);
    collComm->AddDevCommDevBuffer("entityArray", devEntityArray);

    // 在device侧开辟一段内存存放entityNumPerRank数组
    size_t entityNumPerRankSize = rankSize * sizeof(uint32_t);
    std::shared_ptr<DevBuffer> devEntityNumPerRank = std::make_shared<DevBuffer>(entityNumPerRankSize);
    CHK_SMART_PTR_NULL(devEntityNumPerRank);
    HrtMemcpy(reinterpret_cast<void *>(devEntityNumPerRank->GetAddr()), entityNumPerRankSize,
        hostEntityNumPerRank.data(), entityNumPerRankSize, Hccl::rtMemcpyKind_t::RT_MEMCPY_HOST_TO_DEVICE);
    collComm->AddDevCommDevBuffer("entityNumPerRank", devEntityNumPerRank);

    if (hasAivChannel) {
        if (devCommHost->AivRes == nullptr) {
            std::shared_ptr<DevBuffer> devAivRes = std::make_shared<DevBuffer>(sizeof(AivRes));
            CHK_SMART_PTR_NULL(devAivRes);
            devCommHost->AivRes = reinterpret_cast<void *>(devAivRes->GetAddr());
            collComm->AddDevCommDevBuffer("aivRes", devAivRes);
        }

        // 开辟一段device侧的sizeof(uint64_t * rankSize)大的内存，地址指针赋给该Shadows
        size_t ainSignalShadowsSize = sizeof(uint64_t) * rankSize;
        std::shared_ptr<DevBuffer> devAinSignalShadows = std::make_shared<DevBuffer>(ainSignalShadowsSize);
        CHK_SMART_PTR_NULL(devAinSignalShadows);
        collComm->AddDevCommDevBuffer("ainSignalShadows", devAinSignalShadows);

        // barrier需要的signal数量，每个world barrier需要rankSize个signal(每个rank一个)
        uint32_t barrierSignalCount = reqs->worldBarrierCount * rankSize;

        // 参考NCCL ncclDevrCommCreateInternal实现：遍历resReqList链表，累加所有节点的
        // signalCount/counterCount，并为每个节点分配signal/counter起始索引。
        // ainSignalCount = barrierSignalCount + 链表中所有signalCount之和
        uint32_t signalTotalCount = barrierSignalCount;
        uint32_t counterTotalCount = reqs->counterCount;
        for (HcclDevResReq_t *rr = reqs->resReqList; rr != nullptr; rr = rr->next) {
            if (rr->outSignalStart != nullptr) {
                *rr->outSignalStart = signalTotalCount;
            }
            if (rr->outCounterStart != nullptr) {
                *rr->outCounterStart = counterTotalCount;
            }
            signalTotalCount += rr->signalCount;
            counterTotalCount += rr->counterCount;
        }

        // 申请一块device内存给barrier使用
        size_t barrierBufferSize = signalTotalCount * sizeof(uint64_t);
        std::shared_ptr<DevBuffer> devBarrierBuffer = std::make_shared<DevBuffer>(barrierBufferSize);
        CHK_SMART_PTR_NULL(devBarrierBuffer);
        collComm->AddDevCommDevBuffer("barrierBuffer", devBarrierBuffer);

        AivRes aivRes;
        aivRes.abiHeader = reqs->abiHeader;
        aivRes.entity = reinterpret_cast<ChannelHandle **>(devEntityArray->GetAddr());
        aivRes.entityNumPerRank = reinterpret_cast<uint32_t *>(devEntityNumPerRank->GetAddr());
        aivRes.ainSignalCount = signalTotalCount;
        aivRes.ainCounterCount = counterTotalCount;
        aivRes.ainSignalShadows = reinterpret_cast<uint64_t *>(devAinSignalShadows->GetAddr());
        aivRes.symMemPool = reinterpret_cast<uint64_t *>(devBarrierBuffer->GetAddr());

        HrtMemcpy(devCommHost->AivRes, sizeof(AivRes), &aivRes, sizeof(AivRes),
            Hccl::rtMemcpyKind_t::RT_MEMCPY_HOST_TO_DEVICE);
        
        HCCL_RUN_INFO("[%s] Create AivRes success, AivRes[%p]", __func__, devCommHost->AivRes);
    }

    // 创建一块device内存存放HcclDevComm
    std::shared_ptr<DevBuffer> devMem = std::make_shared<DevBuffer>(sizeof(HcclDevComm));
    CHK_SMART_PTR_NULL(devMem);
    *devComm = reinterpret_cast<void *>(devMem->GetAddr());
    collComm->AddDevCommDevBuffer("devComm", devMem);

    // 将devComm拷贝到device侧
    HrtMemcpy(*devComm, sizeof(HcclDevComm), devCommHost, sizeof(HcclDevComm),
        Hccl::rtMemcpyKind_t::RT_MEMCPY_HOST_TO_DEVICE);

    HCCL_RUN_INFO("[%s] Create devComm success, devComm[%p]", __func__, *devComm);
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
