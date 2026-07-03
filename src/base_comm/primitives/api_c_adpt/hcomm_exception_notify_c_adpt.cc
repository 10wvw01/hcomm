/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hcomm/hcomm_exception_notify.h"
#include "exception_callback_mgr.h"
#include "log.h"

int32_t HcommRegisterExceptionCallback(ExceptionCallback cb, void *userData)
{
    int32_t ret = ExceptionCallbackMgr::GetInstance().Register(cb, userData);
    if (ret != 0) {
        HCCL_ERROR("[HcommRegisterExceptionCallback] register fail, ret[%d]", ret);
    }
    return ret;
}

int32_t HcommUnregisterExceptionCallback(ExceptionCallback cb)
{
    int32_t ret = ExceptionCallbackMgr::GetInstance().Unregister(cb);
    if (ret != 0) {
        HCCL_ERROR("[HcommUnregisterExceptionCallback] unregister fail, ret[%d]", ret);
    }
    return ret;
}
