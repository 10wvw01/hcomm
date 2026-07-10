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

#include "ccu_types.h"

#ifdef __cplusplus
extern "C" {
#endif // __cplusplus

typedef enum {
    CCU_DEFAULT = 0,   /**< default, now is scheduler mode */
    CCU_SCHED   = 1,   /**< scheduler mode, with less loop resource */
    CCU_MS      = 2,   /**< memory slices mode, with more loop resouce */
    CCU_UNUSED  = 254,
    CCU_RESERVED = 255 /**< reserved */
} CcuInstanceType;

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

/**
 * @brief 解绑通信域对 CCU 实例的引用（内部接口，供 myRank 析构调用）。
 * @param[in] insHandle CCU 实例句柄。
 * @return CcuResult。
 * @note 将绑定计数 -1，归 0 时销毁实例；与 HcommCcuInsDestroy 的区别在于本接口
 *       不校验绑定计数，总是执行解绑（由通信域管理生命周期）。
 */
extern CcuResult HcommCcuInsReleaseBinding(CcuInsHandle insHandle);

#ifdef __cplusplus
}
#endif // __cplusplus

#endif // CCU_PRIMITIVES_H
