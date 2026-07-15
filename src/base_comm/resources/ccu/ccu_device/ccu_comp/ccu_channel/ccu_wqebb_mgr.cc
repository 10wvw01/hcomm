/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "ccu_wqebb_mgr.h"

#include "ccu_res_specs.h"

namespace hcomm {

// 计算 num 的以 2 为底的对数后移位，相当于向上最接近的 2 的整数次幂
uint32_t CcuWqeBBMgr::RoundUpToNextPowerOfTwo(uint32_t num)
{
    if (num == 0) {
        return 1;
    }

    num--;
    num |= num >> 1;
    num |= num >> Hccl::SHIFT_2BITS;
    num |= num >> Hccl::SHIFT_4BITS;
    num |= num >> Hccl::SHIFT_8BITS;
    num |= num >> Hccl::SHIFT_16BITS;
    return num + 1;
}

uint32_t CcuWqeBBMgr::GetWqeBBReqSizeBySqSize(uint32_t sqSize)
{
    if (sqSize < CCU_MIN_SQ_DEPTH) {
        HCCL_WARNING("[CcuJettyCtxMgr][%s] sqSize[%u] is too small, reset to [%u].",
            __func__, sqSize, CCU_MIN_SQ_DEPTH);
        return CCU_MIN_SQ_DEPTH;
    }

    // WQE basic block 的 size 必须是 2 的整数次幂，向上取整
    uint32_t wqeBBReqNum = RoundUpToNextPowerOfTwo(sqSize);
    if (wqeBBReqNum != sqSize) {
        HCCL_WARNING("[CcuJettyCtxMgr][%s] sqSize[%u] is not power of 2, reset to [%u].",
            __func__, sqSize, wqeBBReqNum);
    }

    if (sqSize > CCU_MAX_SQ_DEPTH) {
        HCCL_WARNING("[CcuJettyCtxMgr][%s] sqSize[%u] is too large, reset to [%u].",
            __func__, sqSize, CCU_MAX_SQ_DEPTH);
        return CCU_MAX_SQ_DEPTH;
    }

    return wqeBBReqNum;
}


}; // namespace hcomm