/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "op_retry_lite.h"

namespace hccl
{

OpRetryLite::OpRetryLite()
{}

void OpRetryLite::Init(const std::shared_ptr<HDCommunicate>& opRetryControlTransferH2D,
    const std::shared_ptr<HDCommunicate>& opRetryStatusTransferD2H)
{
    hdcHandler_ = std::make_unique<HcclAicpuHdcHandler>(opRetryControlTransferH2D, opRetryStatusTransferD2H);
}

Hccl::KfcCommand OpRetryLite::BackGroundGetCmd()
{
    std::unique_lock<std::mutex> lock(hdcShmLock_);
    Hccl::KfcCommand cmd{Hccl::KfcCommand::NONE};
    auto ret = hdcHandler_->GetKfcCommand(cmd);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("BackGroundGetCmd failed, ret = 0x%016llx, cmd = %s", HCCL_ERROR_CODE(ret), cmd.Describe().c_str());
    }
    return cmd;
}

void OpRetryLite::BackGroundSetStatus(Hccl::KfcStatus status, Hccl::KfcErrType errorCode)
{
    std::unique_lock<std::mutex> lock(hdcShmLock_);
    hdcHandler_->SetKfcExecStatus(status, errorCode);
}

}