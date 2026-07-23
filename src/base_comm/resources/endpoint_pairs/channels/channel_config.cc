/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "channel_config.h"
#include "log.h"
#include "exception_handler.h"

namespace hcomm {

HcommResult ChannelConfigCreate(void **config)
{
    CHK_PTR_NULL(config);
    EXCEPTION_CATCH(
        *config = new (std::nothrow) HcommChannelConfig(),
        return HCCL_E_PTR);
    return HCCL_SUCCESS;
}

HcommResult ChannelConfigDestroy(void *config)
{
    if (config == nullptr) {
        return HCCL_SUCCESS;
    }
    auto *cfg = static_cast<HcommChannelConfig *>(config);
    delete cfg;
    return HCCL_SUCCESS;
}

HcommResult ChannelConfigSetInt(void *config, uint32_t type, uint32_t value)
{
    CHK_PTR_NULL(config);
    auto *cfg = static_cast<HcommChannelConfig *>(config);
    switch (static_cast<HcommChannelConfigAttrType>(type)) {
        case HCOMM_CHANNEL_CONFIG_IS_SHARED_QUEUE:
            cfg->isSharedQueue = (value != 0);
            HCCL_INFO("[%s] set IS_SHARED_QUEUE=%d.", __func__, static_cast<int>(cfg->isSharedQueue));
            break;
        default:
            HCCL_ERROR("[%s] invalid int config type[%u].", __func__, type);
            return HCCL_E_PARA;
    }
    return HCCL_SUCCESS;
}

HcommResult ChannelConfigSetStr(void *config, uint32_t type, const char *value)
{
    CHK_PTR_NULL(config);
    auto *cfg = static_cast<HcommChannelConfig *>(config);
    (void)cfg;
    switch (static_cast<HcommChannelConfigAttrType>(type)) {
        default:
            CHK_PTR_NULL(value);
            HCCL_ERROR("[%s] string config type[%u] not supported.", __func__, type);
            return HCCL_E_NOT_SUPPORT;
    }
}

} // namespace hcomm
