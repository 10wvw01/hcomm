/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef CONFIG_LOG_H
#define CONFIG_LOG_H

#include "log.h" // 使用950代码, 编译hccl_v2

namespace Hccl {
#ifndef CCL_KERNEL // ccl_kernel应该使用910代码

constexpr u64 HCCL_ALG = 0x1ULL << 0;
constexpr u64 HCCL_TASK = 0x1ULL << 1;
constexpr u64 HCCL_RES = 0x1ULL << 2;

u64 GetDebugConfig();
void InitDebugConfigByValue(u64 config);

#define HCCL_CONFIG_DEBUG(config, format,...) do {                                             \
    if (UNLIKELY(Hccl::GetDebugConfig() & config)) {                                   \
        const char* configName = #config;                                                     \
        LOG_FUNC(HCCL | RUN_LOG_MASK, Hccl::HCCL_LOG_INFO, "[%s:%d] [%u] [%s]: " format,            \
            __FILE__, __LINE__, syscall(SYS_gettid), configName, ##__VA_ARGS__);              \
    } else if (UNLIKELY(Hccl::HcclCheckLogLevel(Hccl::HCCL_LOG_DEBUG))) {                                 \
        HCCL_LOG_PRINT(HCCL, Hccl::HCCL_LOG_DEBUG, format, ##__VA_ARGS__);                          \
    }                                                                                         \
} while(0)

#endif
} // namespace hcomm

#endif
