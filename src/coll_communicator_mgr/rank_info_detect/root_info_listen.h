/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCCLV2_ROOT_INFO_LISTEN_H
#define HCCLV2_ROOT_INFO_LISTEN_H

#include "hccl/base.h"
#include "ip_address.h"

namespace Hccl {

HcclResult StartRootInfoListen(u32 devPhyId, const IpAddress &hostIp, u32 requestedPort, u32 &actualPort);
HcclResult StopRootInfoListen(u32 devPhyId, const IpAddress &hostIp, u32 listenPort);

} // namespace Hccl

#endif // HCCLV2_ROOT_INFO_LISTEN_H
