/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "comm_engine_res_aicpu_mgr.h"
#include "log.h"

HcclResult CommEngineResAicpuMgr::Init(ThreadAicpuMgr::DfxCallback dfxCallback,
    ThreadAicpuMgr::CheckExecStatusCallback checkExecStatusCallback)
{
    EXCEPTION_CATCH(threadAicpuMgr_ = std::make_unique<ThreadAicpuMgr>(), return HCCL_E_PTR);
    threadAicpuMgr_->SetDfxCallback(dfxCallback);
    threadAicpuMgr_->SetCheckExecStatusCallback(checkExecStatusCallback);

    EXCEPTION_CATCH(notifyAicpuMgr_ = std::make_unique<NotifyAicpuMgr>(), return HCCL_E_PTR);
    HCCL_INFO("[CommEngineResAicpuMgr][%s] init success", __func__);
    return HCCL_SUCCESS;
}

HcclResult CommEngineResAicpuMgr::InitThreads(ThreadMgrAicpuParam *param)
{
    CHK_PTR_NULL(threadAicpuMgr_);
    return threadAicpuMgr_->InitThreads(param);
}

HcclResult CommEngineResAicpuMgr::NotifyAlloc(NotifyMgrAicpuParam *param)
{
    CHK_PTR_NULL(notifyAicpuMgr_);
    return notifyAicpuMgr_->NotifyAlloc(param);
}

HcclResult CommEngineResAicpuMgr::NotifyFree(NotifyMgrAicpuParam *param)
{
    CHK_PTR_NULL(notifyAicpuMgr_);
    return notifyAicpuMgr_->NotifyFree(param);
}

const std::vector<std::shared_ptr<Thread>>& CommEngineResAicpuMgr::GetAllThread()
{
    return threadAicpuMgr_->GetAllThread();
}

ReadWriteLockBase& CommEngineResAicpuMgr::GetThreadMutex()
{
    return threadAicpuMgr_->GetThreadMutex();
}
