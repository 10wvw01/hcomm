/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

// 公共 C 适配声明：与 primitives_c_adpt.cc 配套。
// 集中声明 cpu_primitives_c_adpt.cc 与 aicpu_ts_primitives_c_adpt.cc 共有、
// 已下沉到 primitives_c_adpt.cc 的公共函数，供调用方 #include 取代手写 extern，
// 由编译器保证声明与定义签名一致。

#ifndef PRIMITIVES_C_ADPT_H
#define PRIMITIVES_C_ADPT_H

#include "hccl_api_data.h"  // HcclResult / 基本类型（与同目录其它 .h 一致，依赖全局 include 路径）

// 注意：CommTaskPrepare / CommFence 在 hccl_api_data.h 中已以 extern "C" 声明（C 链接），
// 这里提供同源声明时必须保持一致的 C 链接，否则同一作用域内 C 与 C++ 链接并存属病态（ill-formed）。
extern "C" {
// host ffts+使用：构造 task key 并下发 HcclTaskPrepare。
HcclResult CommTaskPrepare(char *key, uint32_t keyLen);

// 控制前后的任务保序：在指定 stream/channel 上插入远端 fence。
HcclResult CommFence(ThreadHandle thread, ChannelHandle channel);
} // extern "C"

#endif // PRIMITIVES_C_ADPT_H
