/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_C_ADPT_COMMON_H
#define HCOMM_C_ADPT_COMMON_H

#include "hccl/hccl_res.h"
#include "hcomm_res_defs.h"
#include "endpoint_map.h"

/* 跨域共享的全局状态：AICPU 内核二进制句柄（channel/thread 域共用） */
namespace hcomm {
extern aclrtBinHandle g_BinHandle;
} // namespace hcomm

/* 跨域共享的全局状态：Endpoint 映射表（endpoint/mem 域共用） */
extern hcomm::HcommEndpointMap g_EndpointMap;

/* 跨域共享的基础设施函数 */
HcclResult EnsureKernelBinLoaded(CommEngine engine);
HcclResult RefreshEndpointContext(const EndpointDesc &endpointDesc);
HcclResult RefreshCommEngineContext(CommEngine engine);

#endif // HCOMM_C_ADPT_COMMON_H
