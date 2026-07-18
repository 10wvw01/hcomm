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

/* ============================ HCCL 层：HcclDedicatedThreadAcquire ============================ */

HcclResult HcclDedicatedThreadAcquire(HcclComm comm, HcclDedicatedThreadType useType,
    uint32_t notifyNumPerThread, ThreadHandle *thread)
{
    CHK_PTR_NULL(comm);
    CHK_PTR_NULL(thread);
    *thread = 0;

    HCCL_INFO("[%s] begin, useType[%d], notifyNumPerThread[%u]", __func__, static_cast<s32>(useType),
        notifyNumPerThread);

    /* 从 comm 句柄提取 group 名称，GE 场景下用于索引 graphId */
    auto *commObj = static_cast<hccl::hcclComm *>(comm);
    std::string group = commObj->GetIdentifier();

    /* 保序场景（2/3/4/5）：委托给 HcommDedicatedThreadAcquire（进程粒度） */
    if (useType == THREAD_TYPE_AICPU_ORDER_LAUNCH_OPBASE ||
        useType == THREAD_TYPE_AICPU_ORDER_LAUNCH_ACLGRAPH ||
        useType == THREAD_TYPE_AICPU_ORDER_LAUNCH_GE ||
        useType == THREAD_TYPE_AICPU_ORDER_LAUNCH_DEVICE) {
        int32_t ret = HcommDedicatedThreadAcquire(useType,
            group.c_str(), static_cast<uint8_t>(notifyNumPerThread), thread);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s] HcommDedicatedThreadAcquire failed, ret[%d], useType[%d]",
                __func__, ret, static_cast<s32>(useType)),
            ret);

        /* 将保序流注册到通信域的 ThreadMgr（仅持有引用，资源管理仍由 OrderLaunchThreadMgr 负责），
           使其可被 HcclThreadExportToCommEngine 的 GetExportedThread 查到 */
        hccl::CommEngineResMgr *engineResMgr = nullptr;
        if (commObj->IsCommunicatorV2()) {
            hccl::CollComm *collComm = commObj->GetCollComm();
            if (collComm != nullptr) {
                engineResMgr = collComm->GetCommEngineResMgr();
            }
        } else {
            engineResMgr = &commObj->GetIndependentOp().GetCommEngineResMgr();
        }
        if (engineResMgr != nullptr) {
            CHK_RET(engineResMgr->RegisterOrderLaunchThread(*thread));
        }
        return HCCL_SUCCESS;
    }

    /* 非保序场景（0/1）：由 HCCL 层自行处理，本仓暂不实现 */
    HCCL_ERROR("[%s] useType[%d] is not order launch type, not supported in HCOMM",
        __func__, static_cast<s32>(useType));
    return HCCL_E_NOT_SUPPORT;
}

#ifdef __cplusplus
}
#endif
