/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
// MOCK 桩批量生成宏：避免手写每个函数（C4 衍生诉求）。仅 MOCK_HCOMM=1 时使用。
// -----------------------------------------------------------------------------------------------------------
#pragma once

#include <cstring>
#include <cstdlib>

// 一行生成"返回成功"的 mock 桩
#define MOCK_RET_SUCCESS(ret, name, sig) \
    extern "C" ret name sig { return (ret)HCCL_SUCCESS; }
