/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef AICPU_TS_URMA_CHANNEL_H
#define AICPU_TS_URMA_CHANNEL_H

#include "aicpu_ts_ub_channel_base.h"

namespace hcomm {

class AicpuTsUrmaChannel : public AicpuTsUbChannelBase {
public:
    AicpuTsUrmaChannel(EndpointHandle endpointHandle, const HcommChannelDesc &channelDesc)
        : AicpuTsUbChannelBase(endpointHandle, channelDesc) {}

    ~AicpuTsUrmaChannel() = default;

    HcommChannelKind GetChannelKind() const override
    {
        return HcommChannelKind::AICPU_TS_URMA;
    }

protected:
    HcclResult BuildConnection() override;
};

} // namespace hcomm

#endif // AICPU_TS_URMA_CHANNEL_H
