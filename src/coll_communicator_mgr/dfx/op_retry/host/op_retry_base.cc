/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "op_retry_base.h"

#ifdef __cplusplus
extern "C" {
#endif // __cplusplus

typedef enum tagRtClearStep {
    RT_STREAM_STOP = 0,
    RT_STREAM_CLEAR,
} rtClearStep_t;

extern rtError_t rtStreamClear(rtStream_t stm, rtClearStep_t step);
#ifdef __cplusplus
}
#endif // __cplusplus

namespace hcomm {
HcclResult StreamClear(HcclRtStream stream, HcclRtStreamClearStep step)
{
    CHK_PTR_NULL(stream);

    aclError  ret;
    if (step == HcclRtStreamClearStep::HCCL_STREAM_STOP) {
        ret = rtStreamClear(stream, rtClearStep_t::RT_STREAM_STOP);
        HCCL_INFO("[StreamClear]Call rtStreamClear, ret[%d], param: stream[%p], step[%d]", ret, stream, step);
    } else {
        ret = rtStreamClear(stream, rtClearStep_t::RT_STREAM_CLEAR);
        HCCL_INFO("[StreamClear]Call rtStreamClear, ret[%d], param: stream[%p], step[%d]", ret, stream, step);
    }
    CHK_PRT_RET(ret != ACL_SUCCESS, HCCL_ERROR("[StreamClear]errNo[0x%016llx]Failed to clear stream. "
        "ret[%d], param: stream[%p], step[%d]", HCCL_ERROR_CODE(HCCL_E_RUNTIME), ret, stream, step), HCCL_E_RUNTIME);
    return HCCL_SUCCESS;
}
} // namespace hcomm