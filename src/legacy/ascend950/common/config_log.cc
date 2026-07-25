/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "config_log.h"

namespace Hccl {
#ifndef CCL_KERNEL // ccl_kernel应该使用910代码

static u64 g_debugConfig = 0ULL;

u64 GetDebugConfig()
{
    return g_debugConfig;
}

void InitDebugConfigByValue(u64 config)
{
    g_debugConfig = config;
    HCCL_INFO("set debugConfig[0x%llx] by value", g_debugConfig);
}

#endif
} // namespace Hccl
