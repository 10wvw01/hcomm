<<<<<<<< HEAD:test/hccl_vm/src/plugin/checker/src/framework/semantics_check/batchsendrecv_semantics_checker.h
/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCCLV1_BATCH_SEND_RECV_SEMANTICS_CHECKER_H
#define HCCLV1_BATCH_SEND_RECV_SEMANTICS_CHECKER_H

#include "check_utils.h"
#include "hccl_types.h"

namespace HcclSim {
HcclResult TaskCheckBatchSendRecvSemantics(std::map<RankId, RankMemorySemantics> &allRankMemSemantics, u64 dataSize);
}

#endif
========
/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCCL_INC_ADAPTER_ERROR_MANAGER_H
#define HCCL_INC_ADAPTER_ERROR_MANAGER_H

#include <string>
#include "log.h"
#include "adapter_error_manager_pub.h"

using ErrContext =  struct Context {
        uint64_t work_stream_id;
        uint64_t reserved[7] = {0};
    };

ErrContext __attribute__((weak)) hrtErrMGetErrorContext(void);
void __attribute__((weak)) hrtErrMSetErrorContext(ErrContext error_context);

#endif  // HCCL_INC_ADAPTER_ERROR_MANAGER_H
>>>>>>>> origin/9.1.0:src/legacy/ascend910/common/error_manager/adapter_error_manager.h
