/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "hccl_channel_config.h"
#include "log.h"
#include "exception_handler.h"

namespace hccl {

HcclResult HcclChannelConfigCreate(void **config)
{
    CHK_PTR_NULL(config);
    EXCEPTION_CATCH(
        *config = new (std::nothrow) HcclChannelConfig(),
        return HCCL_E_PTR);
    return HCCL_SUCCESS;
}

HcclResult HcclChannelConfigDestroy(void *config)
{
    if (config == nullptr) {
        return HCCL_SUCCESS;
    }
    auto *cfg = static_cast<HcclChannelConfig *>(config);
    delete cfg;
    return HCCL_SUCCESS;
}

HcclResult HcclChannelConfigSetInt(void *config, uint32_t type, uint32_t value)
{
    CHK_PTR_NULL(config);
    auto *cfg = static_cast<HcclChannelConfig *>(config);
    switch (static_cast<HcclChannelConfigAttrType>(type)) {
        case HCCL_CHANNEL_CONFIG_IS_SHARED_QUEUE:
            cfg->isSharedQueue = (value != 0);
            HCCL_INFO("[%s] set IS_SHARED_QUEUE=%d.", __func__, static_cast<int>(cfg->isSharedQueue));
            break;
        default:
            HCCL_ERROR("[%s] invalid int config type[%u].", __func__, type);
            return HCCL_E_PARA;
    }
    return HCCL_SUCCESS;
}

HcclResult HcclChannelConfigSetStr(void *config, uint32_t type, const char *value)
{
    CHK_PTR_NULL(config);
    CHK_PTR_NULL(value);
    auto *cfg = static_cast<HcclChannelConfig *>(config);
    switch (static_cast<HcclChannelConfigAttrType>(type)) {
        case HCCL_CHANNEL_CONFIG_SHARED_QUEUE_TAG:
            cfg->sharedQueueTag = std::string(value);
            HCCL_INFO("[%s] set SHARED_QUEUE_TAG=%s.", __func__, cfg->sharedQueueTag.c_str());
            break;
        default:
            HCCL_ERROR("[%s] invalid str config type[%u].", __func__, type);
            return HCCL_E_PARA;
    }
    return HCCL_SUCCESS;
}

} // namespace hccl
