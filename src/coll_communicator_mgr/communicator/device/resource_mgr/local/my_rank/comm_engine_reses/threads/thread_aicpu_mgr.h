/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef __THREAD_AICPU_MGR_H__
#define __THREAD_AICPU_MGR_H__

#include "common.h"
#include "aicpu_launch_manager.h"
#include "thread.h"
#include <vector>
#include <memory>
#include <functional>

using namespace hccl;

class ThreadAicpuMgr {
public:
    using DfxCallback = std::function<HcclResult(u32, u32, const Hccl::TaskParam&, u64)>;
    using CheckExecStatusCallback = std::function<HcclResult(bool)>;

    ThreadAicpuMgr() = default;
    ~ThreadAicpuMgr();

    void SetDfxCallback(DfxCallback callback) { dfxCallback_ = callback; }
    void SetCheckExecStatusCallback(CheckExecStatusCallback callback) { checkExecStatusCallback_ = callback; }

    HcclResult InitThreads(ThreadMgrAicpuParam *param);
    const std::vector<std::shared_ptr<Thread>>& GetAllThread() { return threads_; }
    std::shared_mutex& GetThreadMutex() { return threadMutex_; }

private:
    HcclResult RegisterThreadAddDfxTaskInfo(ThreadHandle thread);

    std::shared_mutex threadMutex_;
    std::vector<std::shared_ptr<Thread>> threads_;
    DfxCallback dfxCallback_;
    CheckExecStatusCallback checkExecStatusCallback_;
};

#endif // __THREAD_AICPU_MGR_H__
