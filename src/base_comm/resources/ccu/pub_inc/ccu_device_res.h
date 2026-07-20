/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef CCU_PRIMITIVES_H
#define CCU_PRIMITIVES_H

#ifdef __cplusplus
#include <cstddef>
#else
#include <stddef.h>
#endif

#include "ccu_types.h"

#ifdef __cplusplus
extern "C" {
#endif // __cplusplus

//todo: 注释待修改
/**
 * @brief 启用CCU特性，初始化CCU平台层
 *
 * @param resDesc CCU资源描述
 * @param descNum CCU资源描述数量
 * @param insHandle CCU实例句柄
 * @return CcuResult 执行结果状态码，CCU_SUCCESS表示成功，其他值表示失败
 */
extern CcuResult HcommCcuInsCreateLegacy(const void *resDesc, uint32_t descNum, CcuInsHandle *insHandle);

/**
 * @brief 关闭CCU特性，解初始化CCU平台层
 *
 * @param insHandle CCU实例句柄
 * @param curDeviceLogicId 当前设备逻辑ID
 * @return CcuResult 执行结果状态码，CCU_SUCCESS表示成功，其他值表示失败
 */
extern CcuResult HcommCcuInsDestroyLegacy(CcuInsHandle insHandle, int32_t curDeviceLogicId);

#ifdef __cplusplus
}

static_assert(sizeof(CcuResult) == sizeof(uint32_t), "CcuResult ABI changed");
static_assert(sizeof(CcuInsHandle) == sizeof(uint64_t), "CcuInsHandle ABI changed");
static_assert(sizeof(CcuKernelHandle) == sizeof(uint64_t), "CcuKernelHandle ABI changed");
static_assert(sizeof(CcuInstanceType) == sizeof(uint32_t), "CcuInstanceType ABI changed");
static_assert(sizeof(CcuResDesc) == 8, "CcuResDesc ABI changed");
static_assert(offsetof(CcuResDesc, dieId) == 0, "CcuResDesc ABI changed");
static_assert(offsetof(CcuResDesc, insType) == 4, "CcuResDesc ABI changed");
static_assert(CCU_SUCCESS == 0 && CCU_E_NOT_INITIALIZED == 3 && CCU_E_NOT_SUPPORT == 5,
    "CcuResult values changed");
static_assert(CCU_DEFAULT == 0 && CCU_SCHED == 1 && CCU_MS == 2 && CCU_UNUSED == 254 && CCU_RESERVED == 255,
    "CcuInstanceType values changed");
#endif // __cplusplus

#endif // CCU_PRIMITIVES_H
