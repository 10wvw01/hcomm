/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "plf_debug_config.h"
#include "env_config.h"
#include "config_plf_log.h"

namespace Hccl {

void EnvPlfDebugConfig::Parse()
{
    char* env = getenv("HCCL_DEBUG_CONFIG");
    if (env == nullptr) {
        return;
    }

    bool invert = (env[0] == '^');
    g_plfDebugConfig_ = invert ? ~0ULL : 0ULL;

    char* configDup = strdup(env[0] == '^' ? env + 1 : env);
    if (configDup == nullptr) {
        HCCL_ERROR("[EnvPlfDebugConfig][Parse] strdup failed, env[%s]", env);
        return;
    }
    char* left = nullptr;
    char* subConfig = strtok_r(configDup, ",", &left);
    while (subConfig != nullptr) {
        u64 mask = 0;
        if (strcasecmp(subConfig, "TASK") == 0) {
            mask = PLF_TASK;
        } else if (strcasecmp(subConfig, "DATA_OP") == 0) {
            mask = PLF_DATA_OP;
        } else if (strcasecmp(subConfig, "ALG") == 0) {
            mask = PLF_ALG;
        } else if (strcasecmp(subConfig, "RESOURCE") == 0) {
            mask = PLF_RES;
        } else {
            HCCL_ERROR("HCCL_DEBUG_CONFIG:%s is invalid, subConfig:%s is not supported", env, subConfig);
            free(configDup);
            return;
        }

        g_plfDebugConfig_ = invert ? (g_plfDebugConfig_ & ~mask) : (g_plfDebugConfig_ | mask);
        subConfig = strtok_r(nullptr, ",", &left);
    }
    free(configDup);
    HCCL_RUN_INFO("[HCCL_ENV] HCCL_DEBUG_CONFIG[%s], set plfDebugConfig[0x%llx]", env, g_plfDebugConfig_);
}

u64 EnvPlfDebugConfig::GetConfigValue() const
{
    return g_plfDebugConfig_;
}

u64 GetPlfDebugConfigValue()
{
    return EnvConfig::GetInstance().GetPlfDebugConfig().GetConfigValue();
}

void SetPlfDebugConfigValue(u64 value)
{
    (void)value;
}

}  // namespace Hccl
