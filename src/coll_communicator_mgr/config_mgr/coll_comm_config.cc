/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "coll_comm_config_mgr.h"

static HcclResult GetHcclCommConfigVersion(const HcclCommConfig *config, uint32_t &version)
{
    CHK_PTR_NULL(config);

    typedef struct {
        size_t size;
        uint32_t magicWord;
        uint32_t version;
        uint64_t reserved;
    } configInfo_t;
    configInfo_t *info = (configInfo_t *)config;
    version = info->version;
    return HCCL_SUCCESS;
}

namespace hccl {
HcclResult ApplyHcclQos(const HcclCommConfig *hcclCommConfig, CommConfig &commConfig)
{
    if (hcclCommConfig == nullptr) {
        return HCCL_SUCCESS;
    }

    // hcclQos 自 CommConfig version 10 起引入；低版本按未配置处理
    uint32_t configVersion = 0U;
    CHK_RET(GetHcclCommConfigVersion(hcclCommConfig, configVersion));
    if (configVersion < HCCL_COMM_CONFIG_VERSION) {
        HCCL_INFO("[ApplyHcclQos] skip hcclQos by version, configVersion[%u] < HCCL_COMM_CONFIG_VERSION[%u]",
            configVersion, HCCL_COMM_CONFIG_VERSION);
        CHK_RET(commConfig.SetConfigHcclQos(HCCL_COMM_QOS_CONFIG_NOT_SET));
        return HCCL_SUCCESS;
    }

    u32 qos = hcclCommConfig->hcclQos;
    CHK_PRT_RET((qos != HCCL_COMM_QOS_CONFIG_NOT_SET) && (qos > 7u),
        HCCL_ERROR("[ApplyHcclQos]errNo[0x%016llx] invalid hcclQos[%u], must be 0xFFFFFFFF or in [0,7]",
            HCCL_ERROR_CODE(HCCL_E_PARA), qos),
        HCCL_E_PARA);
    CHK_RET(commConfig.SetConfigHcclQos(qos));
    HCCL_INFO("[ApplyHcclQos] hcclQos[%u]", qos);
    return HCCL_SUCCESS;
}
}  // namespace hccl
