/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef HCCLV2_KFC_H
#define HCCLV2_KFC_H

#include "enum_factory.h"
#include "error_message_v2.h"

namespace Hccl {
MAKE_ENUM(KfcCommand, NONE, NS_STOP_LAUNCH, NS_CLEAN, DESTROY_AICPU_COMM, STOP_LAUNCH)
MAKE_ENUM(KfcStatus, NONE, STOP_LAUNCH_DONE, CLEAN_DONE, DESTROY_AICPU_COMM_DONE, ERROR)
MAKE_ENUM(KfcErrType,
          NONE,
          TIMEOUT,
          EXEC)

enum class HcclOpExecFSM {
    HCCL_OP_EXEC_FSM_INIT = 0,
    HCCL_OP_EXEC_FSM_LAUNCH,
    HCCL_OP_EXEC_FSM_WAIT_END,
    HCCL_OP_EXEC_FSM_STOPPING,
    HCCL_OP_EXEC_FSM_STOPPED,
    HCCL_OP_EXEC_FSM_CHANGE_LINK,
    HCCL_OP_EXEC_FSM_WAIT_RETRY,
    HCCL_OP_EXEC_FSM_RETRY,
    HCCL_OP_EXEC_FSM_END,
    HCCL_OP_EXEC_FSM_ERROR,
    HCCL_OP_EXEC_STOP_LAUNCH,
};

#pragma pack(push)
#pragma pack(1)
// aicpu向host提供的状态查询
struct KfcExecStatus {
    KfcStatus  kfcStatus;       // KFC状态
    KfcErrType kfcError;        // KFC错误码
    ErrorMessageReport errorMessageReport;
};
#pragma pack(pop)
}
#endif