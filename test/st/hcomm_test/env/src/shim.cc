/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
// memset_s shim：真实 HcclChannelDescInit(hccl_res.h) 调 memset_s，独立构建无 libsecurec 时提供弱实现。
// 仅非 MOCK 模式编译（MOCK 用 std::memset）。
// -----------------------------------------------------------------------------------------------------------
#include <cstddef>
#include <cstring>

extern "C" int memset_s(void *dest, std::size_t destMax, int c, std::size_t count)
{
    if (dest == nullptr) {
        return 22;  // EINVAL
    }
    if (count > destMax) {
        std::memset(dest, c, destMax);  // 约束违反：仍填充 destMax 避免敏感数据残留
        return 22;                       // EINVAL
    }
    std::memset(dest, c, count);
    return 0;
}

