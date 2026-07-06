// -----------------------------------------------------------------------------------------------------------
// Copyright (c) 2026 Huawei Technologies Co., Ltd.
// This program is free software; you can redistribute it and/or modify it under the terms and conditions of
// CANN Open Software License Agreement Version 2.0 (the "License").
// -----------------------------------------------------------------------------------------------------------
// MOCK 桩批量生成宏：避免手写每个函数（C4 衍生诉求）。仅 MOCK_HCCL=1 时使用。
// -----------------------------------------------------------------------------------------------------------
#pragma once

#include <cstring>
#include <cstdlib>

// 一行生成"返回成功"的 mock 桩
#define MOCK_RET_SUCCESS(ret, name, sig) \
    extern "C" ret name sig { return (ret)HCCL_SUCCESS; }
