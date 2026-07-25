/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "new_profiling_command_handle_lite.h"
#include "log.h"
#include "prof_common.h"
#include "new_profiling_handler_lite.h"
#include "dl_new_prof_function_lite.h"

 
namespace Hccl {
#ifdef CCL_KERNEL_AICPU

HcclResult NewRegisterProfCallBack()
{
    auto &dlProfFunc = DlNewProfFunctionLite::GetInstance();
    if (dlProfFunc.dlRegisterCallback) {
        HCCL_INFO("RegisterProfCallBack not null");
        int32_t ret = dlProfFunc.dlRegisterCallback(AICPU, &NewDeviceCommandHandle);
        if (ret != 0) {
            HCCL_ERROR("CommunicatorImplLite::dlRegisterCallback failed, ret = %d", ret);
            return HCCL_E_PARA;
        }
    } else {
        HCCL_INFO("RegisterProfCallBack is null");
    }
    return HCCL_SUCCESS;
}

int32_t NewDeviceCommandHandle(uint32_t profType, void *data, uint32_t len) {
    HCCL_INFO("[%s] start", __func__);
    (void)len;
    if (data == nullptr) {
        HCCL_ERROR("[%s] CommandHandle's data is NULL.", __func__);
        return PROF_FAILED;
    }
    MsprofCommandHandle *command = reinterpret_cast<MsprofCommandHandle *>(data);
    auto type = command->type;
    HCCL_INFO("[%s] type = [%u]. CommandHandle_switch = [%llu]", __func__, type, command->profSwitch);
    // 目前只会有两种状态 开启或者关闭
    if (type == PROF_COMMANDHANDLE_TYPE_START) {
        if ((ADPROF_TASK_TIME_L0 & command->profSwitch) != 0) {
            NewProfilingHandlerLite::GetInstance().SetProL0On(true);
        }
        if ((ADPROF_TASK_TIME_L1 & command->profSwitch) != 0) {
            NewProfilingHandlerLite::GetInstance().SetProL1On(true);
        }
    } else if (type == PROF_COMMANDHANDLE_TYPE_STOP) {
        NewProfilingHandlerLite::GetInstance().SetProL0On(false);
        NewProfilingHandlerLite::GetInstance().SetProL1On(false);
    }
    return PROF_SUCCESS;
}
#endif
 
}