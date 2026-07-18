/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
 
#ifndef HCOMM_RES_H
#define HCOMM_RES_H
 
#include "hcomm_res_defs.h"
#include "hccl/hccl_res.h"
 
#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

extern HcommResult HcommEndpointCreate(const EndpointDesc *endpoint, EndpointHandle *endpointHandle);

extern HcommResult HcommEndpointDestroy(EndpointHandle endpointHandle);

extern HcommResult HcommMemReg(EndpointHandle endpointHandle, const char *memTag, const CommMem *mem, HcommMemHandle *memHandle);

extern HcommResult HcommMemUnreg(EndpointHandle endpointHandle, HcommMemHandle memHandle);

extern HcommResult HcommMemExport(EndpointHandle endpointHandle, HcommMemHandle memHandle, void **memDesc, uint32_t *memDescLen);

extern HcommResult HcommMemImport(EndpointHandle endpointHandle, const void *memDesc, uint32_t descLen, CommMem *outMem);

extern HcommResult HcommMemUnimport(EndpointHandle endpointHandle, const void *memDesc, uint32_t descLen);

extern HcommResult HcommChannelCreate(EndpointHandle endpointHandle, CommEngine engine, HcommChannelDesc *channelDescs,
    uint32_t channelNum, ChannelHandle *channels);

extern HcommResult HcommChannelGetStatus(const ChannelHandle *channelList, uint32_t listNum, int32_t *statusList);

extern HcommResult HcommChannelDestroy(const ChannelHandle *channels, uint32_t channelNum);

extern HcommResult HcommThreadAlloc(CommEngine engine, uint32_t threadNum, const uint32_t *notifyNumPerThread, ThreadHandle *threads);

extern HcommResult HcommThreadFree(const ThreadHandle *threads, uint32_t threadNum);

/**
 * @brief 获取进程粒度 Thread 的底层资源信息（如 stream），不依赖通信域
 *
 * 仿照 HcclThreadResGetInfo 设计，但操作的是 HcommThreadAlloc /
 * HcommThreadAllocWithStream 创建的进程粒度线程（注册在全局映射表中，
 * 不属于任何通信域的 ThreadMgr）。
 *
 * @param[in] thread 线程句柄（由 HcommThreadAlloc/HcommThreadAllocWithStream 创建）
 * @param[in] resType 底层资源类型（如 THREAD_RES_TYPE_STREAM）
 * @param[in] infoLen 目标资源信息长度，须等于目标资源类型大小
 * @param[out] info 资源信息输出缓冲区
 * @return int32_t 执行结果状态码（0 成功）
 *
 * WARNING: experimental API, No compatibility is currently guaranteed for this API
 */
extern HcommResult HcommThreadResGetInfo(ThreadHandle thread, ThreadResType resType, uint32_t infoLen, void **info);

extern HcommResult HcommEndpointGetListenPort(EndpointHandle endpointHandle, uint32_t *port);

extern HcommResult HcommEndpointCheckFeature(HcommEndpointFeatureType featureType, const EndpointDesc *endpointDesc, bool *value);

#ifdef __cplusplus
}
#endif // __cplusplus
#endif // HCOMM_RES_H
