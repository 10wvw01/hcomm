/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "hccl_res_expt.h"
#include "hcomm_primitives_expt.h"
#include "order_launch_thread_mgr.h"
#include "orion_adapter_rts.h"
#include "log.h"

/* hccl::hcclComm 用于从 comm 句柄提取 group 名称并注册保序流到通信域 */
#include "hccl_comm_pub.h"
#include "coll_comm.h"
#include "independent_op.h"
#include "comm_engine_res_manager.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================ HCOMM 层：HcommDedicatedThreadAcquire ============================ */

int32_t HcommDedicatedThreadAcquire(HcclDedicatedThreadType useType,
    const char *group, uint8_t notifyNumPerThread, ThreadHandle *thread)
{
    CHK_PTR_NULL(thread);
    *thread = 0;

    s32 deviceLogicId = HrtGetDevice();
    auto &resMgr = Hccl::OrderLaunchThreadMgr::GetInstance(deviceLogicId);

    HCCL_INFO("[%s] begin, useType[%d], group[%s], deviceLogicId[%d]",
        __func__, static_cast<s32>(useType), group == nullptr ? "nullptr" : group, deviceLogicId);

    switch (useType) {
        case THREAD_TYPE_AICPU_ORDER_LAUNCH_OPBASE: {
            Hccl::ThreadHandle th = 0;
            HcclResult ret = resMgr.EnsureOrderThread(Hccl::OrderThreadMode::OPBASE, th);
            CHK_PRT_RET(ret != HCCL_SUCCESS,
                HCCL_ERROR("[%s] EnsureOrderThread OPBASE failed, ret[%d]", __func__, ret), ret);
            *thread = th;
            break;
        }
        case THREAD_TYPE_AICPU_ORDER_LAUNCH_ACLGRAPH: {
            Hccl::ThreadHandle th = 0;
            HcclResult ret = resMgr.EnsureOrderThread(Hccl::OrderThreadMode::ACLGRAPH, th);
            CHK_PRT_RET(ret != HCCL_SUCCESS,
                HCCL_ERROR("[%s] EnsureOrderThread ACLGRAPH failed, ret[%d]", __func__, ret), ret);
            *thread = th;
            break;
        }
        case THREAD_TYPE_AICPU_ORDER_LAUNCH_GE: {
            CHK_PRT_RET(group == nullptr,
                HCCL_ERROR("[%s] group is nullptr for GE mode", __func__), HCCL_E_PARA);
            Hccl::ThreadHandle th = resMgr.GetHcomThreadByGroup(std::string(group));
            CHK_PRT_RET(th == 0,
                HCCL_ERROR("[%s] GetHcomThreadByGroup failed, group[%s], please call HcomSetAttachedStreamV2 first",
                    __func__, group),
                HCCL_E_NOT_FOUND);
            *thread = th;
            break;
        }
        case THREAD_TYPE_AICPU_ORDER_LAUNCH_DEVICE: {
            Hccl::ThreadHandle th = 0;
            HcclResult ret = resMgr.EnsureDeviceOrderThread(th);
            CHK_PRT_RET(ret != HCCL_SUCCESS,
                HCCL_ERROR("[%s] EnsureDeviceOrderThread failed, ret[%d]", __func__, ret), ret);
            *thread = th;
            break;
        }
        default:
            HCCL_ERROR("[%s] invalid useType[%d] for order launch", __func__, static_cast<s32>(useType));
            return HCCL_E_PARA;
    }

    HCCL_INFO("[%s] success, useType[%d], thread[0x%llx]", __func__, static_cast<s32>(useType), *thread);
    return HCCL_SUCCESS;
}


#ifdef __cplusplus
}
#endif
