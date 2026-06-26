/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCCL_AIN_H
#define HCCL_AIN_H

#include <vector>
#include "hccl/hccl_res.h"
#include "hcomm_res_defs.h"
#include "hcomm_res_entity_defs.h"
#include "ccu_types.h"

#ifdef __cplusplus
extern "C" {
#endif // __cplusplus

// devComm相关结构体
typedef uint32_t HcclAinSignal_t; //当前通信域内的signal id

typedef uint32_t HcclAinCounter_t; //当前通信域内的counter id

typedef struct HcclDevResReq_t {
    struct HcclDevResReq_t *next;
    size_t bufferSize;
    size_t bufferAlign;
    uint32_t *outBufferHandle; // nullptr表示不申请buffer
    uint32_t signalCount;
    uint32_t counterCount;
    HcclAinSignal_t *outSignalStart;
    HcclAinCounter_t *outCounterStart;
} HcclDevResReq_t;

typedef enum {
    HCCL_AIN_CONNETCTION_NONE,
    HCCL_AIN_CONNETCTION_FULL,
    HCCL_AIN_CONNETCTION_RAIL,
} HcclConnectType;

typedef struct HcclDevCommReqDef {
    CommAbiHeader abiHeader;
    HcclDevResReq_t *resReqList; // 链表
    uint32_t worldBarrierCount;
    uint32_t railBarrierCount;
    uint32_t customBarrierCount;
    uint32_t signalCount; // 多少个uint64
    uint32_t counterCount; // 多少个uint64
    HcclConnectType connType;
} HcclDevCommReq;

typedef struct HcclDevCommDef {
    CommAbiHeader abiHeader;
    uint32_t rankSize; // 当前通信域内的rank数量
    uint32_t rankId; // 当前rank的全局rankId
    void *AicpuRes; // aicpu + urma场景填写，不涉及填写为nullptr
    void *AivRes; // aiv + urma场景填写，不涉及填写为nullptr
    void *HostDpuRes; // host dpu场景填写，不涉及填写为nullptr
    void *CcuRes; // ccu场景填写，不涉及填写为nullptr
    uint8_t reserved[256];
} HcclDevComm;

typedef struct HcclAinBarrierHandleDef {
    HcclAinSignal_t signal0;
    uint32_t reserved;
} HcclAinBarrierHandle;

typedef uint32_t ChannelInfo;

typedef struct AicpuResDef {
    CommAbiHeader abiHeader;
    std::vector<std::vector<ChannelInfo>> channels;
    uint8_t reserved[256];
} AicpuRes;

typedef struct AivResDef {
    CommAbiHeader abiHeader;
    ChannelHandle **entity; // 第一个下标是rankId，第二个下标是每个rank有几个channel
    uint32_t *entityNumPerRank; // 指示每个rank对应的Channel数量
    uint32_t ainSignalCount; // 控制面申请的signal资源数量
    uint32_t ainCounterCount; // 控制面申请的counter资源数量
    uint64_t *ainSignalShadows; // 开辟一段device侧的sizeof(uint64_t * rankSize)大的内存，地址指针赋给该Shadows
    HcclAinBarrierHandle ainWorldBarrier;
    HcclAinBarrierHandle ainRailBarrier;
    HcclAinBarrierHandle ainCustomBarrier;
    uint64_t *symMemPool; // 存barrier内存的地址
    uint8_t reserved[256];
} AivRes;

typedef struct HostDpuResDef {
    CommAbiHeader abiHeader;
    void *npu2DpuShmemPtr = nullptr;
    void *dpu2NpuShmemPtr = nullptr;
    uint8_t reserved[256];
} HostDpuRes;

typedef struct CcuResDef {
    CommAbiHeader abiHeader;
    std::vector<uint32_t> ccuKernelNum;
    std::vector<CcuKernelHandle> ccuKernels;
    uint32_t topoInfoSeqSize = 0;
    uint8_t reserved[256];
} CcuRes;

// 对外结构体
typedef struct HcclTeamDef {
    uint32_t nRanks; // team内的rank数量
    uint32_t rank; // 当前rank在team内的编号
    uint32_t stride; // 步长，0表示无固定步长
    void *ranks; // 可变长rank数组，存储通信域内的rankId，算子自己处理生命周期
} HcclTeam;

/**
 * @brief Create device communication resource based on the communication domain.
 *
 * @param comm A pointer identifying the communication resource based on.
 * @param reqs A pointer identifying the device communication request params.
 * @param devComm A pointer identifying the created device communication resource.
 * @return HcclResult
 */
extern HcclResult HcclDevCommCreate(HcclComm comm, const HcclDevCommReq *reqs, void **devComm);

/**
 * @brief Create a team containing all ranks in the communication domain.
 *
 * @param comm A pointer identifying the communication resource based on.
 * @return HcclTeam
 */
extern HcclTeam HcclTeamWorld(HcclComm comm);

#ifdef __cplusplus
}
#endif // __cplusplus


#endif // HCCL_AIN_H