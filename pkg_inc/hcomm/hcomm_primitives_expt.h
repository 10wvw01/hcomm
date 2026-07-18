/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_PRIMITIVES_EXPT_H
#define HCOMM_PRIMITIVES_EXPT_H

#include <stdint.h>
#include <securec.h>
#include <arpa/inet.h>
#include "acl/acl_rt.h"
#include "hcomm_primitives.h"
#include "hccl/hccl_res.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief NPU上查询 rtsq任务执行完成的接口（阻塞）
 * @param[in] thread NPU上执行的线程句柄
 * @param[in] timeout 超时时间(秒)
 * @return int32_t 执行结果状态码
 * 
 * WARNING: experimental API, No compatibility is currently guaranteed for this API
 */
extern int32_t HcommThreadJoin(ThreadHandle thread, uint32_t timeout);

/**
 * @brief 获取保序流资源（保序 ThreadHandle），不依赖通信域
 *
 * 由 HcclDedicatedThreadAcquire 在保序场景下（useType 为 ORDER_LAUNCH_*）内部调用。
 * 保序 thread 是 device 级资源，通过当前线程的 runtime context 查找/创建，
 * 不需要通信域句柄。
 * GE 场景下通过 group 索引到对应的 graphId，再返回 HcomSetAttachedStreamV2 注入的附属从 thread。
 *
 * @param[in] useType 使用场景（THREAD_TYPE_AICPU_ORDER_LAUNCH_OPBASE / ACLGRAPH / GE / DEVICE）
 * @param[in] group 通信域 group 名称（GE 场景用于索引 graphId，OPBASE/ACLGRAPH 场景可传 nullptr）
 * @param[in] notifyNumPerThread 每个 thread 中的同步资源（Notify）数量
 * @param[out] thread 保序 ThreadHandle
 * @return int32_t 执行结果状态码（0 成功）
 *
 * WARNING: experimental API, No compatibility is currently guaranteed for this API
 */
extern int32_t HcommDedicatedThreadAcquire(HcclDedicatedThreadType useType,
    const char *group, uint8_t notifyNumPerThread, ThreadHandle *thread);

/**
 * @brief 将进程粒度的通信线程导出到指定通信引擎（进程粒度，不依赖通信域）
 *
 * 仿照 HcclThreadExportToCommEngine 设计，但操作的是 HcommThreadAlloc /
 * HcommThreadAllocWithStream 创建的进程粒度线程（注册在全局映射表中，
 * 不属于任何通信域的 ThreadMgr）。
 *
 * 导出后得到的 ThreadHandle 可用于 HcommThreadNotifyRecordOnThread /
 * HcommThreadNotifyWaitOnThread 等原语在目标引擎上做同步。
 *
 * @param[in] threadNum 线程数量
 * @param[in] threads 源线程句柄列表（由 HcommThreadAlloc/HcommThreadAllocWithStream 创建）
 * @param[in] dstCommEngine 目标通信引擎
 * @param[out] exportedThreads 导出后的线程句柄列表
 * @return int32_t 执行结果状态码（0 成功）
 *
 * WARNING: experimental API, No compatibility is currently guaranteed for this API
 */
extern int32_t HcommThreadExportToCommEngine(uint32_t threadNum, const ThreadHandle *threads,
    CommEngine dstCommEngine, ThreadHandle *exportedThreads);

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
extern int32_t HcommThreadResGetInfo(ThreadHandle thread, ThreadResType resType,
    uint32_t infoLen, void **info);
#ifdef __cplusplus
}
#endif  // __cplusplus

#endif
