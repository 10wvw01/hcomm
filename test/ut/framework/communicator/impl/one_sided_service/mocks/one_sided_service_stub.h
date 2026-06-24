/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef ONE_SIDED_SERVICE_STUB_H
#define ONE_SIDED_SERVICE_STUB_H

#include "i_hccl_one_sided_service.h"

// hccl_llt 是 SHARED 库，MOCKER/MOCKER_CPP 对其中的函数 hook 不可靠。
// 在测试可执行文件中提供 strong 定义覆盖库中的实现，通过全局变量控制返回值。
extern hccl::IHcclOneSidedService* g_testService;
extern void* g_testCommV2;
extern bool g_testV2Support;
extern bool g_testV2SupportSet;

#endif // ONE_SIDED_SERVICE_STUB_H
