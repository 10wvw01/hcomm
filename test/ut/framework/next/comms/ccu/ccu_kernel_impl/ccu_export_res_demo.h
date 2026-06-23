/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "ccu_primitives.hpp"
#include "ccu_types.h"

namespace ccu = ::AscendC::ccu;

// ======================== CCU ExportRes Demo ========================

constexpr char EXPORT_RES_VAR_NAME[] = "demo_shared_var";
constexpr char EXPORT_RES_EVENT_NAME[] = "demo_shared_event";

struct CcuExportResDemoKernelArg {
    uint32_t varValue;
};

CcuResult CcuExportResDemoKernel(CcuKernelArg arg)
{
    auto *args = static_cast<CcuExportResDemoKernelArg *>(arg);

    ccu::Variable sharedVar;
    sharedVar = args->varValue;
    ccu::ExportRes(sharedVar, EXPORT_RES_VAR_NAME);

    ccu::Event sharedEvent;
    ccu::ExportRes(sharedEvent, EXPORT_RES_EVENT_NAME);

    return CcuResult::CCU_SUCCESS;
}
