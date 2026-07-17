/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

// Compatibility header forced-included via -include to provide missing type
// declarations that comm_engine_res.h expects. This avoids modifying src/.

#ifndef COMM_ENGINE_RES_COMPAT_H
#define COMM_ENGINE_RES_COMPAT_H

#include <cstdint>
#include "hcomm_res_defs.h"

// Forward-declare hccl::Thread so std::shared_ptr<Thread> compiles inside namespace hcomm
namespace hccl { class Thread; }
using hccl::Thread;

// Forward-declare types used by comm_engine_res.h / engine_ctx_mgr.h
// These are resolved at global scope; unqualified lookup inside namespace hcomm
// will find them via enclosing-namespace search.
namespace hcomm {
using CommEngineType = CommEngine;
using OpTag = uint32_t;
class EngineCtx;
}

#endif // COMM_ENGINE_RES_COMPAT_H
