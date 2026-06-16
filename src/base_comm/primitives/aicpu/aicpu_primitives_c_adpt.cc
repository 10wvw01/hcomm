/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "aicpu_primitives_c_adpt.h"
#include "ub_transport_lite_impl.h"
#include "symmetric_memory.h"

/**
 * @note 职责：aicpu通信引擎的数据面接口（通信原语）的C到C++适配
 */

struct HcclDevCommReq {
    CommAbiHeader abiHeader;
    HcclDevResReq *resReqList; // 链表
    uint32_t wordBarrierCount;
    uint32_t railBarrierCount;
    uint32_t customBarrierCount;
    uint32_t signalCount; // 多少个uint64
    uint32_t counterCount; // 多少个uint64
    HcclConnectType connType;
};

typedef uint32_t HcclAinSignal_t; //当前通信域内的signal id

typedef uint32_t HcclAinCounter_t; //当前通信域内的counter id

typedef struct {
    HcclDevResReq_t *next;
    size_t bufferSize;
    size_t bufferAlign;
    uint32_t *outBufferHandle; // nullptr表示不申请buffer
    uint32_t signalCount;
    uint32_t counterCount;
    HcclAinSignal_t *outSignalStart;
    HcclAinCounter_t *outCounterStart;
} HcclDevResReq_t;

struct HcclDevComm {
    CommAbiHeader abiHeader;
    uint32_t rankSize; // 当前通信域内的rank数量
    uint32_t rankId; // 当前rank的全局rankId
    void *AicpuRes; // aicpu + urma场景填写，不涉及填写为nullptr
    void *AivRes; // aiv + urma场景填写，不涉及填写为nullptr
    void *HostDpuRes; // host dpu场景填写，不涉及填写为nullptr
    void *CcuRes; // ccu场景填写，不涉及填写为nullptr
    uint8_t reserved[256];
};

struct HcclAinBarrierHandle {
    HcclAinSignal_t signal0;
    uint32_t reserved;
};

struct AicpuRes {
    CommAbiHeader abiHeader;
    std::vector<std::vector<ChannelInfo>> channels;
    uint8_t reserved[256];
};

struct AivRes {
    CommAbiHeader abiHeader;
    ChannelEntity **entity; // 第一个下标是rankId，第二个下标是每个rank有几个channel
    uint32_t *entityNumPerRank; // 指示每个rank对应的ChannelEntity数量
    uint32_t ainSignalCount; // 控制面申请的signal资源数量
    uint32_t ainCounterCount; // 控制面申请的counter资源数量
    uint64_t *ainSignalShadows; // 开辟一段device侧的sizeof(uint64_t * rankSize)大的内存，地址指针赋给该Shadows
    HcclAinBarrierHandle ainWorldBarrier;
    HcclAinBarrierHandle ainRailBarrier;
    HcclAinBarrierHandle ainCustomBarrier;
    uint64_t *symMemPool; // 存barrier内存的地址
    uint8_t reserved[256];
};

struct HostDpuRes {
    CommAbiHeader abiHeader;
    void *npu2DpuShmemPtr = nullptr;
    void *dpu2NpuShmemPtr = nullptr;
    uint8_t reserved[256];
};

struct CcuRes {
    CommAbiHeader abiHeader;
    std::vector<uint32_t> ccuKernelNum;
    std::vector<CcuKernelHandle> ccuKernels;
    uint32_t topoInfoSeqSize = 0;
    uint8_t reserved[256];
};

// 对外结构体
struct HcclTeam {
    uint32_t nRanks; // team内的rank数量
    uint32_t rank; // 当前rank在team内的编号
    uint32_t stride; // 步长，0表示无固定步长
    void *ranks; // 可变长rank数组，存储通信域内的rankId，算子自己处理生命周期
};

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

    devCommHost->abiHeader = reqs->abiHeader;
    devCommHost->rankSize = rankSize;
    devCommHost->rankId = collComm->GetMyRankId();
    HCCL_INFO("[%s] comm[%s], rankSize[%u], rankId[%u]",
        __func__, collComm->GetCommId(), rankSize, devCommHost->rankId);

    std::unordered_map<uint32_t, std::vector<ChannelHandle>> rankChannels;
    CHK_RET(collComm->GetAllSymmetricChannelHandles(rankChannels)); // 每次都会返回所有的channel

    std::vector<ChannelEntity *> hostEntityArray(rankSize, nullptr);
    std::vector<uint32_t> hostEntityNumPerRank(rankSize, 0);
    std::vector<std::shared_ptr<DevBuffer>> devRankEntityBuffers;
    bool hasAivChannel = false;

    for (auto &entry : rankChannels) {
        uint32_t remoteRank = entry.first;
        std::vector<ChannelHandle> &channelHandles = entry.second;

        if (remoteRank >= rankSize || channelHandles.empty()) {
            continue;
        }

        std::vector<ChannelEntity *> devEntitiesForRank;
        for (ChannelHandle handle : channelHandles) {
            ChannelEntity *devEntityPtr =
                reinterpret_cast<ChannelEntity *>(static_cast<uintptr_t>(handle));
            CHK_PTR_NULL(devEntityPtr);

            if (devEntityPtr->protocol != COMM_PROTOCOL_URMA) {
                continue;
            }
            if (devEntityPtr->engine == COMM_ENGINE_AIV) {
                hasAivChannel = true;
            }
            devEntitiesForRank.push_back(devEntityPtr);
        }

        if (devEntitiesForRank.empty()) {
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
                RT_MEMCPY_DEVICE_TO_DEVICE);
        }

        hostEntityArray[remoteRank] =
            reinterpret_cast<ChannelEntity *>(static_cast<uintptr_t>(devRankEntity->GetAddr()));
    }

    size_t entityArraySize = rankSize * sizeof(ChannelEntity *);
    std::shared_ptr<DevBuffer> devEntityArray = std::make_shared<DevBuffer>(entityArraySize);
    CHK_SMART_PTR_NULL(devEntityArray);

    size_t entityNumPerRankSize = rankSize * sizeof(uint32_t);
    std::shared_ptr<DevBuffer> devEntityNumPerRank = std::make_shared<DevBuffer>(entityNumPerRankSize);
    CHK_SMART_PTR_NULL(devEntityNumPerRank);

    HrtMemcpy(reinterpret_cast<void *>(devEntityArray->GetAddr()), entityArraySize,
        hostEntityArray.data(), entityArraySize, RT_MEMCPY_HOST_TO_DEVICE);
    HrtMemcpy(reinterpret_cast<void *>(devEntityNumPerRank->GetAddr()), entityNumPerRankSize,
        hostEntityNumPerRank.data(), entityNumPerRankSize, RT_MEMCPY_HOST_TO_DEVICE);

    if (hasAivChannel) { // 需要在AivRes中追加channel信息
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
            RT_MEMCPY_HOST_TO_DEVICE);
    }

    // 创建一块device内存存放HcclDevComm
    if (*devComm == nullptr) {
        std::shared_ptr<DevBuffer> devMem = std::make_shared<DevBuffer>(sizeof(HcclDevComm));
        CHK_SMART_PTR_NULL(devMem);
        *devComm = reinterpret_cast<HcclDevComm *>(devMem->GetAddr());
    }

    // 将devComm拷贝到device侧
    HrtMemcpy(reinterpret_cast<void *>(*devComm), sizeof(HcclDevComm), &devCommHost, sizeof(HcclDevComm),
        RT_MEMCPY_HOST_TO_DEVICE);

    HCCL_RUN_INFO("[%s] Create devComm success, devComm[%p]", __func__, *devComm);
    return HCCL_SUCCESS;
}

// 使用UBMEM协议初始化Team，暂不使用
HcclTeam HcclTeamLsa(HcclComm comm)
{

}

// 使用URMA协议初始化Team
HcclTeam HcclTeamNet(HcclComm comm)
{

}

HcclTeam HcclTeamWorld(HcclComm comm)
{
    CHK_PTR_NULL(comm);
    hccl::hcclComm* hcclComm = static_cast<hccl::hcclComm *>(comm);
    hccl::CollComm* collComm = hcclComm->GetCollComm();
    CHK_PTR_NULL(collComm);

    HcclTeam team;
    team.nRanks = collComm->GetRankSize();
    team.rank = collComm->GetMyRankId();
    team.stride = 1;
    team.ranks = nullptr;

    // CHK_RET(collComm->SetHcclTeam(team)); // Team在通信域里怎么存
    return team;
}

HcclTeam HcclTeamWorld(HcclDevComm *comm) // device侧调用
{
    CHK_PTR_NULL(comm);

}
// Team要挂在通信域下，要有个名字区分不同的Team
// 如果算子自己把Team带下去，就不需要用名字区分不同的team

HcclResult HcclTeamRankToWorld(const HcclDevComm &comm, HcclTeam team, uint32_t rank, uint32_t &worldRank)
{
    worldRank = comm.rankId + (rank - team.rank) * team.stride;
    return HCCL_SUCCESS;
}
