/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef HCCLV2_ORDER_LAUNCH_THREAD_MGR_H
#define HCCLV2_ORDER_LAUNCH_THREAD_MGR_H

#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <climits>
#include "hccl/base.h"
#include "hccl/hccl_types.h"
#include "hcomm_res.h"

namespace Hccl {

static constexpr u64 INVALID_U64 = UINT64_MAX;
static constexpr u32 MAX_MODULE_DEVICE_NUM = 65U;
static constexpr u32 MAX_DEVICE_ORDER_THREAD_NUM = 6U;

/** 保序 thread 模式：单算子 / aclgraph（内部使用） */
enum class OrderThreadMode : u8 {
    OPBASE,   /**< 单算子模式保序 thread */
    ACLGRAPH, /**< aclgraph 模式保序 thread */
};

/**
 * @brief 单个 context 下的保序资源描述。
 *
 * thread 通过 HcommThreadAlloc 创建（进程粒度，不与通信域绑定），
 * 注册到全局映射表。thread 的生命周期由本结构通过 HcommThreadFree 管理。
 */
struct OrderLaunchContextRes {
    u64 context{INVALID_U64};
    ThreadHandle opbaseThread{0};
    ThreadHandle aclgraphThread{0};
    bool resValid{false};
    bool contextInitialized{false};

    bool IsCtxMatch(u64 currentContext) const { return context == currentContext && resValid; }

    void UpdateContext(u64 newContext)
    {
        if (context != newContext) {
            HCCL_INFO("[OrderLaunchContextRes] context updated: [0x%llx] -> [0x%llx]", context, newContext);
            context = newContext;
            resValid = false;
        }
    }

    void MarkContextInitialized(u64 newContext)
    {
        if (context == INVALID_U64 || context != newContext) {
            HCCL_INFO("[OrderLaunchContextRes] Mark context initialized: [0x%llx] -> [0x%llx]", context, newContext);
            context = newContext;
            contextInitialized = true;
            resValid = false;
        }
    }

    void DestroyResources();
};

/**
 * @brief 保序资源管理器（资源管理面，进程粒度）。
 *
 * thread 通过 HcommThreadAlloc/HcommThreadFree 管理生命周期，不与通信域绑定。
 * 可通过 HcommThreadExportToCommEngine 导出到目标引擎。
 */
class OrderLaunchThreadMgr {
public:
    static OrderLaunchThreadMgr &GetInstance(s32 deviceLogicId);
    ~OrderLaunchThreadMgr();

    HcclResult RegisterOrderLaunch(const std::string &group);
    HcclResult UnRegisterOrderLaunch(const std::string &group);

    HcclResult SetAttachedStream(const std::string &group, u32 graphId, void *stream);
    HcclResult EnsureOrderThread(OrderThreadMode mode, uint32_t notifyNumPerThread, ThreadHandle &thread);
    HcclResult EnsureDeviceOrderThread(uint32_t notifyNumPerThread, ThreadHandle &thread);
    ThreadHandle GetHcomThreadByGroup(const std::string &group);
    HcclResult OrderLaunchThreadAcquire(HcclDedicatedThreadType useType,
        const std::string &group, uint8_t notifyNumPerThread, ThreadHandle &thread);

    void Destroy();

private:
    OrderLaunchThreadMgr();
    HcclResult GetCurrentContext(u64 &currentContext);
    HcclResult EnsureContextRes(u64 context);

    std::mutex mutex_;
    std::unordered_map<std::string, u64> groupCtxMap_;
    std::unordered_map<u64, std::unordered_set<std::string>> contextGroupsMap_;
    std::unordered_map<u64, OrderLaunchContextRes> contextResMap_;
    std::unordered_map<u32, ThreadHandle> hcomStreamMap_;  // graphId -> 附属从 thread（图模式使用）
    std::unordered_map<std::string, u32> groupGraphMap_;   // group -> graphId 映射
    std::unordered_map<u8, ThreadHandle> deviceOrderThreadMap_; // idx -> device 级保序 thread
    u8 nextDeviceOrderIdx_{0};                                 // 下一个可分配的 device 保序流索引（环形）
    bool initialized_{true};
};

} // namespace Hccl

#endif // HCCLV2_ORDER_LAUNCH_THREAD_MGR_H
