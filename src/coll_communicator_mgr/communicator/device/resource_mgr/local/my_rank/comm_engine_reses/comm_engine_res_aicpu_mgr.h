/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef __COMM_ENGINE_RES_AICPU_MGR_H__
#define __COMM_ENGINE_RES_AICPU_MGR_H__

#include "resource_mgr/local/my_rank/comm_engine_reses/threads/thread_aicpu_mgr.h"
#include "resource_mgr/local/my_rank/comm_engine_reses/notify/notify_aicpu_mgr.h"
#include <memory>

class CommEngineResAicpuMgr {
public:
    CommEngineResAicpuMgr() = default;
    ~CommEngineResAicpuMgr() = default;

    HcclResult Init(ThreadAicpuMgr::DfxCallback dfxCallback,
        ThreadAicpuMgr::CheckExecStatusCallback checkExecStatusCallback);

    HcclResult InitThreads(ThreadMgrAicpuParam *param);
    HcclResult NotifyAlloc(NotifyMgrAicpuParam *param);
    HcclResult NotifyFree(NotifyMgrAicpuParam *param);
    const std::vector<std::shared_ptr<Thread>>& GetAllThread();
    ReadWriteLockBase& GetThreadMutex();

private:
    std::unique_ptr<ThreadAicpuMgr> threadAicpuMgr_;
    std::unique_ptr<NotifyAicpuMgr> notifyAicpuMgr_;
};

#endif // __COMM_ENGINE_RES_AICPU_MGR_H__
