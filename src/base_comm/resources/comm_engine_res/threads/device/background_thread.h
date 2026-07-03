/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef BACKGROUND_THREAD_H
#define BACKGROUND_THREAD_H

#include <atomic>
#include <thread>
#include <mutex>
#include "hccl_common.h"
#include "aicpu_daemon_service.h"

class BackgroundThread {
public:
    static BackgroundThread &GetInstance();
    HcclResult Start(u32 deviceLogicId);
    HcclResult Stop();
    bool IsAlive() const;

private:
    BackgroundThread() = default;
    ~BackgroundThread() = default;
    static void ThreadEntry(Hccl::CommandToBackGroud *cmd);
    void BindCpuAffinity();

    std::atomic<bool> started_{false};
    std::atomic<bool> ready_{false};
    std::atomic<bool> exited_{false};
    Hccl::CommandToBackGroud command_{Hccl::CommandToBackGroud::Default};
    std::thread thread_;
    uint64_t lastHeartbeat_{0};
    std::mutex mutex_;
};

#endif // BACKGROUND_THREAD_H
