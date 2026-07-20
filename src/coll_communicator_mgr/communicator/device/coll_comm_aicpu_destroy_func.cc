/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "coll_comm_aicpu_destroy_func.h"
#include "coll_comm_aicpu_mgr.h"

namespace hccl {
CollCommAicpuDestroyFunc &CollCommAicpuDestroyFunc::GetInstance()
{
    static CollCommAicpuDestroyFunc func;
    return func;
}

void CollCommAicpuDestroyFunc::Call()
{
    if (stopCall_ == true) {
        return;
    }

    HcclResult ret = CollCommAicpuMgr::GetInstance().ProcessPendingDestroys();
    if (ret != HCCL_SUCCESS) {
        stopCall_ = true;
        HCCL_ERROR("[%s]ProcessPendingDestroys fail, set stopCall_[%d] ret[%d]", __func__, stopCall_, ret);
    }
}
}  // namespace hccl
