/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "op_retry_func_lite.h"
#include "aicpu_indop_process.h"
#include "hcclCommTaskExceptionLite.h"
#include "kfc.h"
#include "aicpu_indop_env.h"

namespace hccl {

OpRetryFuncLite &OpRetryFuncLite::GetInstance()
{
    static OpRetryFuncLite func;
    return func;
}

void OpRetryFuncLite::Call()
{
    ReadWriteLockBase &commAicpuMapMutex = AicpuIndopProcess::AicpuGetCommMutex();
    ReadWriteLock rwlock(commAicpuMapMutex);
    rwlock.readLock();

    std::vector<std::pair<std::string, CollCommAicpuMgr *>> aicpuCommInfo;
    auto ret = AicpuIndopProcess::AicpuGetCommAll(aicpuCommInfo);
    if (UNLIKELY(ret != HCCL_SUCCESS)) {
        HCCL_ERROR("[OpRetryFuncLite][BackGround] AicpuGetCommAll failed, errNo[0x%016llx]", ret);
        rwlock.readUnlock();
        return;
    }
    for (auto &commInfo : aicpuCommInfo) {
        CollCommAicpu* deviceComm = commInfo.second->GetCollCommAicpu();
        if (deviceComm == nullptr || deviceComm->GetCommmStatus() == HcclCommStatus::HCCL_COMM_STATUS_INVALID) {
            continue;
        }
        CheckOpExecStatus(deviceComm);
    }
    rwlock.readUnlock();
}

void OpRetryFuncLite::CheckOpExecStatus(CollCommAicpu* deviceComm)
{
    bool retryEnable = hcomm::GetOpRetryEnable();

    // 需要device状态机配合，检测是否有停止/退出命令
    Hccl::KfcCommand cmd = Hccl::KfcCommand::NONE;
    HcclResult ret = deviceComm->BackGroundGetCmd(cmd);
    if (UNLIKELY(ret != HCCL_SUCCESS)) {
        HCCL_ERROR("[OpRetryFuncLite][CheckOpExecStatus] BackGroundGetCmd failed, identify[%s]", 
            deviceComm->GetIdentifier().c_str());
    }
    if (cmd == Hccl::KfcCommand::STOP_LAUNCH && retryEnable) {
        HCCL_RUN_INFO(
            "[OpRetryFuncLite][CheckOpExecStatus] hccl aicpu stop wait finish, for recv stop launch cmd, identify[%s]",
            deviceComm->GetIdentifier().c_str());
        deviceComm->setKfcCommand(cmd);
        deviceComm->setRetryFlag();
        deviceComm->SetCommmStatus(HCCL_COMM_STATUS_SUSPENDING);
    }
}
}