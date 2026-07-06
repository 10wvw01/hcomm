/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
// MOCK 桩实现：仅 MOCK_HCOMM=1 时编译（CMake 条件 add）。提供 11 个 API 的 mock 行为。
// 修正 C4：补全 HcclGetHcclBuffer / HcclChannelGetHcclBuffer / HcommReadOnThread。
// -----------------------------------------------------------------------------------------------------------
#if MOCK_HCOMM

#include "hcomm_test_api.h"
#include "mock_macros.h"
#include "mock_state.h"

#include <cstring>
#include <cstdio>
#include <fstream>
#include <string>

using hcomm_test::MockState;

extern "C" {

HcclResult HcclCommInitClusterInfoConfig(const char *clusterInfo, uint32_t rank, HcclCommConfig *config, HcclComm *comm)
{
    if (comm == nullptr) {
        return HCCL_E_PARA;
    }
    // 简单解析：clusterInfo 作为文件路径打开，失败则当 JSON 字符串（不真正解析，仅兼容流程）
    if (clusterInfo != nullptr) {
        std::ifstream f(clusterInfo);
        (void)f;
    }
    MockState::Instance().EnsureBuffer();
    *comm = reinterpret_cast<HcclComm>(MockState::Instance().AllocHandle());
    (void)rank;
    (void)config;
    return HCCL_SUCCESS;
}

MOCK_RET_SUCCESS(HcclResult, HcclCommDestroy, (HcclComm comm))

HcclResult HcclThreadAcquire(HcclComm comm, CommEngine engine, uint32_t threadNum, uint32_t notifyNumPerThread,
                             ThreadHandle *threads)
{
    if (threads == nullptr) {
        return HCCL_E_PARA;
    }
    *threads = static_cast<ThreadHandle>(MockState::Instance().AllocHandle());
    (void)comm;
    (void)engine;
    (void)threadNum;
    (void)notifyNumPerThread;
    return HCCL_SUCCESS;
}

HcclResult HcclChannelAcquire(HcclComm comm, CommEngine engine, const HcclChannelDesc *channelDescs, uint32_t descNum,
                              ChannelHandle *channels)
{
    if (channels == nullptr) {
        return HCCL_E_PARA;
    }
    for (uint32_t i = 0; i < descNum; i++) {
        channels[i] = static_cast<ChannelHandle>(MockState::Instance().AllocHandle());
    }
    (void)comm;
    (void)engine;
    (void)channelDescs;
    return HCCL_SUCCESS;
}

HcclResult HcclAllocNotify(HcclComm comm, CommEngine commEngine, NotifyType notifyType, uint32_t notifyNum,
                           NotifyHandle **notifyHandleList)
{
    if (notifyHandleList == nullptr) {
        return HCCL_E_PARA;
    }
    if (notifyNum == 0) {
        *notifyHandleList = nullptr;
        return HCCL_SUCCESS;
    }
    *notifyHandleList = static_cast<NotifyHandle *>(std::malloc(sizeof(NotifyHandle) * notifyNum));
    if (*notifyHandleList == nullptr) {
        return HCCL_E_INTERNAL;
    }
    for (uint32_t i = 0; i < notifyNum; i++) {
        (*notifyHandleList)[i] = static_cast<NotifyHandle>(MockState::Instance().AllocHandle());
    }
    (void)comm;
    (void)commEngine;
    (void)notifyType;
    return HCCL_SUCCESS;
}

HcclResult HcclGetHcclBuffer(HcclComm comm, void **buffer, uint64_t *size)
{
    if (buffer == nullptr) {
        return HCCL_E_PARA;
    }
    MockState::Instance().EnsureBuffer();
    *buffer = MockState::Instance().GetBuffer(size);
    (void)comm;
    return HCCL_SUCCESS;
}

HcclResult HcclChannelGetHcclBuffer(HcclComm comm, ChannelHandle channel, void **buffer, uint64_t *size)
{
    if (buffer == nullptr) {
        return HCCL_E_PARA;
    }
    *buffer = MockState::Instance().GetChannelBuffer(size);
    (void)comm;
    (void)channel;
    return HCCL_SUCCESS;
}

int32_t HcommWriteOnThread(ThreadHandle thread, ChannelHandle channel, void *dst, const void *src, uint64_t len)
{
    if (dst != nullptr && src != nullptr && len > 0) {
        std::memcpy(dst, src, static_cast<size_t>(len));
    }
    (void)thread;
    (void)channel;
    return HCCL_SUCCESS;
}

int32_t HcommReadOnThread(ThreadHandle thread, ChannelHandle channel, void *dst, const void *src, uint64_t len)
{
    if (dst != nullptr && src != nullptr && len > 0) {
        std::memcpy(dst, src, static_cast<size_t>(len));
    }
    (void)thread;
    (void)channel;
    return HCCL_SUCCESS;
}

int32_t HcommFreeNotify(HcclComm comm, uint32_t notifyNum, NotifyHandle *notifyHandleList)
{
    if (notifyHandleList != nullptr) {
        std::free(notifyHandleList);
    }
    (void)comm;
    (void)notifyNum;
    return HCCL_SUCCESS;
}


// ---- base_comm(Hcomm*) API mock（检视 c8b8d7e9：补 base_comm 接口验证）----
HcommResult HcommEndpointCreate(const EndpointDesc *endpoint, EndpointHandle *endpointHandle)
{
    if (endpointHandle == nullptr) { return HCCL_E_PARA; }
    *endpointHandle = reinterpret_cast<EndpointHandle>(MockState::Instance().AllocHandle());
    (void)endpoint;
    return HCCL_SUCCESS;
}

HcommResult HcommEndpointDestroy(EndpointHandle endpointHandle)
{
    (void)endpointHandle;
    return HCCL_SUCCESS;
}

HcommResult HcommMemReg(EndpointHandle endpointHandle, const char *memTag, const CommMem *mem, HcommMemHandle *memHandle)
{
    if (memHandle == nullptr) { return HCCL_E_PARA; }
    *memHandle = reinterpret_cast<HcommMemHandle>(MockState::Instance().AllocHandle());
    (void)endpointHandle; (void)memTag; (void)mem;
    return HCCL_SUCCESS;
}

HcommResult HcommMemUnreg(EndpointHandle endpointHandle, HcommMemHandle memHandle)
{
    (void)endpointHandle; (void)memHandle;
    return HCCL_SUCCESS;
}

HcommResult HcommChannelCreate(EndpointHandle endpointHandle, CommEngine engine, HcommChannelDesc *channelDescs,
                               uint32_t channelNum, ChannelHandle *channels)
{
    if (channels == nullptr) { return HCCL_E_PARA; }
    for (uint32_t i = 0; i < channelNum; i++) {
        channels[i] = static_cast<ChannelHandle>(MockState::Instance().AllocHandle());
    }
    (void)endpointHandle; (void)engine; (void)channelDescs;
    return HCCL_SUCCESS;
}

HcommResult HcommChannelGetStatus(const ChannelHandle *channelList, uint32_t listNum, int32_t *statusList)
{
    if (statusList == nullptr) { return HCCL_E_PARA; }
    for (uint32_t i = 0; i < listNum; i++) { statusList[i] = 1; }  // 1=READY
    (void)channelList;
    return HCCL_SUCCESS;
}

HcommResult HcommChannelDestroy(const ChannelHandle *channels, uint32_t channelNum)
{
    (void)channels; (void)channelNum;
    return HCCL_SUCCESS;
}

HcommResult HcommThreadAlloc(CommEngine engine, uint32_t threadNum, const uint32_t *notifyNumPerThread,
                             ThreadHandle *threads)
{
    if (threads == nullptr) { return HCCL_E_PARA; }
    for (uint32_t i = 0; i < threadNum; i++) { threads[i] = static_cast<ThreadHandle>(MockState::Instance().AllocHandle()); }
    (void)engine; (void)notifyNumPerThread;
    return HCCL_SUCCESS;
}

HcommResult HcommThreadFree(const ThreadHandle *threads, uint32_t threadNum)
{
    (void)threads; (void)threadNum;
    return HCCL_SUCCESS;
}

}  // extern "C"

#endif  // MOCK_HCOMM
