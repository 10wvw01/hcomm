/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
// hcomm_test API 抽象层：始终 include 真实头获取类型（消除 MOCK 模式类型重复声明，检视 437a1f4c）。
// HcclAllocNotify/HcommFreeNotify 及 NotifyType/NotifyHandle 未在 master include（O2），仅 MOCK 模式定义。
#pragma once

#include <cstdint>
#include <cstddef>

// 始终 include 真实头：CommEngine/HcclCommConfig/HcclChannelDesc/CommMem 等类型由真实头提供，避免重复声明
#include "hccl/hccl_comm.h"
#include "hccl/hccl_res.h"
#include "hcomm_res.h"
#include "hcomm_res_defs.h"
#include "hcomm_primitives.h"
#if MOCK_HCOMM
// NotifyType/NotifyHandle 未在 master include（HcclAllocNotify 亦未声明），MOCK 模式自定义
typedef enum {
    NOTIFY_TYPE_RESERVED = -1,
    NOTIFY_TYPE_RTS_NOTIFY = 0,
    NOTIFY_TYPE_RTS_EVENT = 1,
    NOTIFY_TYPE_DEVICE_MEM = 2
} NotifyType;
typedef uint64_t NotifyHandle;

extern "C" {
HcclResult HcclAllocNotify(HcclComm comm, CommEngine commEngine, NotifyType notifyType, uint32_t notifyNum,
                           NotifyHandle **notifyHandleList);
int32_t HcommFreeNotify(HcclComm comm, uint32_t notifyNum, NotifyHandle *notifyHandleList);
}
#endif
