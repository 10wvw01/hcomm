/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef RA_RS_OPCODE_H
#define RA_RS_OPCODE_H

#include "hccp_opcode.h"

static inline bool RaRsHasCapability(unsigned int capability, unsigned int roceVersion, unsigned int netVersion)
{
    static struct {
        unsigned int capability;
        unsigned int roceVersion;
        unsigned int netVersion;
    } capInfoList[] = {
        {RA_CAP_DRV_SHAREPOOL_NON_PIN, 0, 1},
    };

    if (capability >= RA_CAP_INVALID) {
        return false;
    }
    return ((roceVersion >= capInfoList[capability].roceVersion) && (netVersion >= capInfoList[capability].netVersion));
}
#endif // RA_RS_OPCODE_H
