/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "aicpu_desc_cache.h"
#include "aicpu_desc_cache_c_adpt.h"

namespace {
HcclResult ToHcclResult(bool result)
{
    return result ? HCCL_SUCCESS : HCCL_E_INTERNAL;
}
} // namespace

extern "C" {

__attribute__((visibility("default"))) HcclResult HcommAicpuDescCacheBegin(uint32_t repeatCount)
{
    return ToHcclResult(hcomm::AicpuDescCache::GetInstance().Begin(repeatCount));
}

__attribute__((visibility("default"))) HcclResult HcommAicpuDescCacheBeginRound(uint32_t roundIndex)
{
    return ToHcclResult(hcomm::AicpuDescCache::GetInstance().BeginRound(roundIndex));
}

__attribute__((visibility("default"))) HcclResult HcommAicpuDescCacheEndRound(void)
{
    return ToHcclResult(hcomm::AicpuDescCache::GetInstance().EndRound());
}

__attribute__((visibility("default"))) HcclResult HcommAicpuDescCacheEnd(void)
{
    hcomm::AicpuDescCache::GetInstance().End();
    return HCCL_SUCCESS;
}

__attribute__((visibility("default"))) HcclResult HcommAicpuDescCacheAbort(void)
{
    hcomm::AicpuDescCache::GetInstance().Abort();
    return HCCL_SUCCESS;
}

} // extern "C"
