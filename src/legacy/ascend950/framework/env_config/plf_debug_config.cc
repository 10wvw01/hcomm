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

u64 EnvPlfDebugConfig::ParseHcclDebugConfig()
{
    constexpr u64 HCCL_MASK = PLF_TASK | PLF_ALG | PLF_RES;

    char* env = getenv("HCCL_DEBUG_CONFIG");
    if (env == nullptr) {
        return 0;
    }

    bool invert = (env[0] == '^');
    // 第一个字符是'^', 使用取反模式，用户配置的项关闭，未配置的项打开
    u64 result = invert ? HCCL_MASK : 0ULL;

    char* configDup = strdup(invert ? env + 1 : env); // 去掉'^'符号
    if (configDup == nullptr) {
        HCCL_ERROR("[%s] strdup failed, env[%s]", __func__, env);
        return result;
    }
    char* left = nullptr;
    char* subConfig = strtok_r(configDup, ",", &left); // 按逗号分割
    while (subConfig != nullptr) {
        u64 mask = 0;
        if (strcasecmp(subConfig, "TASK") == 0) {
            mask = PLF_TASK;
        } else if (strcasecmp(subConfig, "ALG") == 0) {
            mask = PLF_ALG;
        } else if (strcasecmp(subConfig, "RESOURCE") == 0) {
            mask = PLF_RES;
        } else {
            HCCL_WARNING("HCCL_DEBUG_CONFIG:%s subConfig:%s is ignored", env, subConfig);
        }
        if (invert) {
            result &= ~mask;
        } else {
            result |= mask;
        }
        subConfig = strtok_r(nullptr, ",", &left);
    }
    free(configDup);
    HCCL_RUN_INFO("[HCCL_ENV] HCCL_DEBUG_CONFIG[%s], set config[0x%llx]", env, result);
    return result;
}

u64 EnvPlfDebugConfig::ParseHcommDebugConfig()
{
    constexpr u64 HCOMM_MASK = PLF_TASK | PLF_DATA_OP;

    char* env = getenv("HCOMM_DEBUG_CONFIG");
    if (env == nullptr) {
        return 0;
    }

    bool invert = (env[0] == '^');
    // 第一个字符是'^', 使用取反模式，用户配置的项关闭，未配置的项打开
    u64 result = invert ? HCOMM_MASK : 0ULL;

    char* configDup = strdup(invert ? env + 1 : env); // 去掉'^'符号
    if (configDup == nullptr) {
        HCCL_ERROR("[%s] strdup failed, env[%s]", __func__, env);
        return result;
    }
    char* left = nullptr;
    char* subConfig = strtok_r(configDup, ",", &left); // 按逗号分割
    while (subConfig != nullptr) {
        u64 mask = 0;
        if (strcasecmp(subConfig, "TASK") == 0) {
            mask = PLF_TASK;
        } else if (strcasecmp(subConfig, "DATA_OP") == 0) {
            mask = PLF_DATA_OP;
        } else {
            HCCL_WARNING("HCOMM_DEBUG_CONFIG:%s subConfig:%s is ignored", env, subConfig);
        }
        if (invert) {
            result &= ~mask;
        } else {
            result |= mask;
        }
        subConfig = strtok_r(nullptr, ",", &left);
    }
    free(configDup);
    HCCL_RUN_INFO("[HCCL_ENV] HCOMM_DEBUG_CONFIG[%s], set config[0x%llx]", env, result);
    return result;
}

void EnvPlfDebugConfig::Parse()
{
    g_plfDebugConfig_ = ParseHcclDebugConfig() | ParseHcommDebugConfig();
    HCCL_RUN_INFO("[HCCL_ENV] plfDebugConfig[0x%llx]", g_plfDebugConfig_);
}

u64 EnvPlfDebugConfig::GetConfigValue() const
{
    return g_plfDebugConfig_;
}

u64 GetPlfDebugConfigValue()
{
    return EnvConfig::GetInstance().GetPlfDebugConfig().GetConfigValue();
}

}  // namespace Hccl
