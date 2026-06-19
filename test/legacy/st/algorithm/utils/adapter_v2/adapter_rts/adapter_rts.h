/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2024-2024. All rights reserved.
 * Description: adaper rts v2 header file
 * Author:
 * Create: 2025-05-29
 */

#ifndef HCCLV2_ORION_ADAPTER_RTS_H
#define HCCLV2_ORION_ADAPTER_RTS_H

#include <string>
#include <unordered_map>
#include "types.h"
#include "dev_type.h"
#include "rt_external.h"
#include "orion_adapter_rts.h"

namespace Hccl {

// 以下接口签名以 orion_adapter_rts.h 中的声明为准（HcclResult 返回 + out 参数），
// 此处不再重复声明，避免与源码头文件冲突。桩实现见 adapter_rts_stub.cc。

class HcclMainboardId;
HcclResult HrtGetMainboardId(uint32_t deviceLogicId, HcclMainboardId &hcclMainboardId);

} // namespace Hccl

#endif // HCCLV2_ORION_ADAPTER_RTS_H