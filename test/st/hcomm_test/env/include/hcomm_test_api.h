// -----------------------------------------------------------------------------------------------------------
// Copyright (c) 2026 Huawei Technologies Co., Ltd.
// This program is free software, you can redistribute it and/or modify it under the terms and conditions of
// CANN Open Software License Agreement Version 2.0 (the "License").
// Please refer to the License for details. You may not use this file except in compliance with the License.
// THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
// INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
// See LICENSE in the root of the software repository for the full text of the License.
// -----------------------------------------------------------------------------------------------------------
// hcomm_test API 抽象层：MOCK 模式提供最小类型 + API 声明；非 MOCK 模式 include 真实头。
// 用例与框架统一 include 本头。HcclAllocNotify/HcommFreeNotify 未在 master include，非 MOCK 模式 weak 声明。
// -----------------------------------------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <cstddef>

#if MOCK_HCCL
// ============================ MOCK 模式：最小类型定义（字段名对齐真实头） ============================
typedef int32_t HcclResult;
typedef void *HcclComm;
typedef uint64_t ThreadHandle;
typedef uint64_t ChannelHandle;
typedef uint64_t NotifyHandle;
typedef void *HcclMemHandle;

#ifndef HCCL_SUCCESS
#define HCCL_SUCCESS 0
#endif
#ifndef HCCL_E_INTERNAL
#define HCCL_E_INTERNAL 4
#endif
#ifndef HCCL_E_PARA
#define HCCL_E_PARA 1
#endif

typedef enum {
    COMM_ENGINE_RESERVED = -1,
    COMM_ENGINE_CPU = 0,
    COMM_ENGINE_CPU_TS = 1,
    COMM_ENGINE_AICPU = 2,
    COMM_ENGINE_AICPU_TS = 3,
    COMM_ENGINE_AIV = 4,
    COMM_ENGINE_CCU = 5
} CommEngine;

typedef enum {
    NOTIFY_TYPE_RESERVED = -1,
    NOTIFY_TYPE_RTS_NOTIFY = 0,
    NOTIFY_TYPE_RTS_EVENT = 1,
    NOTIFY_TYPE_DEVICE_MEM = 2
} NotifyType;

typedef enum {
    COMM_MEM_TYPE_RESERVED = -1,
    COMM_MEM_TYPE_DEVICE = 0,
    COMM_MEM_TYPE_HOST = 1
} CommMemType;

typedef struct {
    uint32_t hcclBufferSize;
    int commEngine;
    uint32_t threadNum;
    uint32_t notifyNumPerThread;
    char hcclCommName[128];
} HcclCommConfig;

typedef struct {
    uint32_t remoteRank;
    int channelProtocol;
    uint32_t notifyNum;
    HcclMemHandle memHandles;
} HcclChannelDesc;

typedef struct {
    CommMemType type;
    void *addr;
    uint64_t size;
} CommMem;

extern "C" {
HcclResult HcclCommInitClusterInfoConfig(const char *clusterInfo, uint32_t rank, HcclCommConfig *config, HcclComm *comm);
HcclResult HcclCommDestroy(HcclComm comm);
void HcclCommConfigInit(HcclCommConfig *config);
void HcclChannelDescInit(HcclChannelDesc *channelDesc, uint32_t descNum);
HcclResult HcclThreadAcquire(HcclComm comm, CommEngine engine, uint32_t threadNum, uint32_t notifyNumPerThread,
                             ThreadHandle *threads);
HcclResult HcclChannelAcquire(HcclComm comm, CommEngine engine, const HcclChannelDesc *channelDescs, uint32_t descNum,
                              ChannelHandle *channels);
HcclResult HcclAllocNotify(HcclComm comm, CommEngine commEngine, NotifyType notifyType, uint32_t notifyNum,
                           NotifyHandle **notifyHandleList);
HcclResult HcclGetHcclBuffer(HcclComm comm, void **buffer, uint64_t *size);
HcclResult HcclChannelGetHcclBuffer(HcclComm comm, ChannelHandle channel, void **buffer, uint64_t *size);
int32_t HcommWriteOnThread(ThreadHandle thread, ChannelHandle channel, void *dst, const void *src, uint64_t len);
int32_t HcommReadOnThread(ThreadHandle thread, ChannelHandle channel, void *dst, const void *src, uint64_t len);
int32_t HcommFreeNotify(HcclComm comm, uint32_t notifyNum, NotifyHandle *notifyHandleList);
}

#else
// ============================ 非 MOCK 模式：真实头 ============================
#include "hccl/hccl_comm.h"
#include "hccl/hccl_res.h"
#include "hcomm_res.h"
#include "hcomm_res_defs.h"
#include "hcomm_primitives.h"
// 注：HcclAllocNotify/HcommFreeNotify 及 NotifyType/NotifyHandle 未在 master include/ 中声明（O2），
// 相关用例（alloc_notify_*）仅在 MOCK 模式编译（见 case_coll_notify.cpp 的 #if MOCK_HCCL 守卫）。
#endif
