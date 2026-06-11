/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hccl_comm_socket_c_adpt.h"
#include "hcomm_res_mgr.h"
#include "socket_process.h"

namespace {
HcclResult GetRuntimeResourceId(uint32_t &resourceId)
{
    bool noDevice = false;
    CHK_RET(hcomm::ResolveRuntimeDevicePhyId(resourceId, noDevice));
    return HCCL_SUCCESS;
}
}

HcclResult SocketCreate(SocketDesc *socketDesc, SocketHandler *socketHandle)
{
    CHK_PTR_NULL(socketDesc);
    CHK_PTR_NULL(socketHandle);

    uint32_t resourceId = 0;
    CHK_RET(GetRuntimeResourceId(resourceId));
    return hcomm::SocketProcess::GetInstance(static_cast<s32>(resourceId)).GetSocket(socketDesc, *socketHandle);
}

HcclResult SocketRelease(SocketHandler *socketHandle)
{
    CHK_PTR_NULL(socketHandle);
    uint32_t resourceId = 0;
    CHK_RET(GetRuntimeResourceId(resourceId));
    return hcomm::SocketProcess::GetInstance(static_cast<s32>(resourceId)).PutSocket(*socketHandle);
}

HcclResult SocketDestroy(SocketHandler socketHandle)
{
    CHK_PTR_NULL(socketHandle);
    uint32_t resourceId = 0;
    CHK_RET(GetRuntimeResourceId(resourceId));
    return hcomm::SocketProcess::GetInstance(static_cast<s32>(resourceId)).DestroySocketHandle(socketHandle);
}

HcclResult SocketGetStatus(SocketHandler socketHandle, SocketStates *status)
{
    CHK_PTR_NULL(socketHandle);
    CHK_PTR_NULL(status);
    uint32_t resourceId = 0;
    CHK_RET(GetRuntimeResourceId(resourceId));
    return hcomm::SocketProcess::GetInstance(static_cast<s32>(resourceId)).GetStatus(socketHandle, *status);
}

HcclResult SocketSendNb(
    SocketHandler socketHandle, void *sendbuffer, uint64_t sendSize, uint64_t *sentSize)
{
    CHK_PTR_NULL(socketHandle);
    CHK_PTR_NULL(sendbuffer);
    CHK_PTR_NULL(sentSize);
    uint32_t resourceId = 0;
    CHK_RET(GetRuntimeResourceId(resourceId));
    return hcomm::SocketProcess::GetInstance(static_cast<s32>(resourceId))
        .SendNoBlock(socketHandle, sendbuffer, sendSize, reinterpret_cast<u64 *&>(sentSize));
}

HcclResult SocketRecvNb(
    SocketHandler socketHandle, void *recvBuffer, uint64_t recvSize, uint64_t *recvedSize)
{
    CHK_PTR_NULL(socketHandle);
    CHK_PTR_NULL(recvBuffer);
    CHK_PTR_NULL(recvedSize);
    uint32_t resourceId = 0;
    CHK_RET(GetRuntimeResourceId(resourceId));
    return hcomm::SocketProcess::GetInstance(static_cast<s32>(resourceId))
        .RecvNoBlock(socketHandle, recvBuffer, recvSize, reinterpret_cast<u64 *&>(recvedSize));
}
