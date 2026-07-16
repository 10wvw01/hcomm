/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_AICPU_TASK_CACHE_UTILS_H
#define HCOMM_AICPU_TASK_CACHE_UTILS_H

#include <cstdint>

#include "log.h"
#include "sqe_v82.h"
#include "udma_data_struct.h"

// 确认ptr应该为空
#define CHK_PTR_NOTNULL(ptr) \
    do { \
        if (UNLIKELY((ptr) != nullptr)) { \
            HCCL_ERROR("[%s] errNo[0x%016llx] ptr[%s] is 0x%016llx (should be null), return HCCL_E_INTERNAL", \
                __func__, HCCL_ERROR_CODE(HCCL_E_INTERNAL), #ptr, (ptr)); \
            return HCCL_E_INTERNAL; \
        } \
    } while (0)

// 确认ptrPtr不应该为空, 但*ptrPtr应该为空
#define CHK_PTRPTR_NULL(ptrPtr) \
    do { \
        CHK_PTR_NULL(ptrPtr); \
        CHK_PTR_NOTNULL(*(ptrPtr)); \
    } while (0)

using Hccl::Rt91095StarsSqeHeader;
using Hccl::UdmaSqeCommon;

namespace hcomm {

static u64 g_hcclDebugConfig = 0;
constexpr u64 HCOMM_PLF_TASK = 0x1ULL << 1;

#define HCOMM_PLF_CONFIG_DEBUG(config, format,...) do {                                             \
    if (UNLIKELY(g_hcclDebugConfig & config)) {                                   \
        const char* configName = #config;                                                     \
        LOG_FUNC(HCCL | RUN_LOG_MASK, HCCL_LOG_INFO, "[%s:%d] [%u] [%s]: " format,            \
            __FILE__, __LINE__, syscall(SYS_gettid), configName, ##__VA_ARGS__);              \
    } else if (UNLIKELY(HcclCheckLogLevel(HCCL_LOG_DEBUG))) {                                 \
        HCCL_LOG_PRINT(HCCL, HCCL_LOG_DEBUG, format, ##__VA_ARGS__);                          \
    }                                                                                         \
} while(0)

class AicpuTaskCacheUtils {
public:
    // GLOBAL_LOG_LEVEL=0或者HCCL_DEBUG_CONFIG="TASK"时, 打印task内容
    // 注意: 作为cache调试的关键DFX能力, 用于打印正常展开与cache刷新的task内容进行比对, 确保刷新数量与内容正确
    static HcclResult DumpSqeContent(const uint8_t *sqePtr, uint64_t debugConfig);
    static HcclResult DumpWqeContent(const uint8_t *wqePtr, uint64_t debugConfig);
private:
    static HcclResult DumpSqeHeader_(const Rt91095StarsSqeHeader& sqeHeader);
    static HcclResult DumpWqeHeader_(const UdmaSqeCommon& wqeHeader);
};

} // namespace hcomm

#endif