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
#include <vector>
#include "hccl_common.h"
#include "daemon_func.h"

class BackgroundThread {
public:
    static BackgroundThread &GetInstance();
    HcclResult Start();
    HcclResult Stop();
    bool IsAlive() const;
    void Register(Hccl::DaemonFunc *daemonFunc);
    void ServiceRun();

private:
    BackgroundThread() = default;
    ~BackgroundThread() = default;
    BackgroundThread(const BackgroundThread &) = delete;
    BackgroundThread &operator=(const BackgroundThread &) = delete;
    void ThreadEntry();
    void BindCpuAffinity();
    void Break();
    void Reset();
    void MonitorThread();

    std::atomic<bool> started_{false};
    std::atomic<bool> ready_{false};
    std::atomic<bool> exited_{false};
    std::atomic<bool> needBreak_{false};
    std::atomic<bool> stopFlag_{false};
    std::unique_ptr<std::thread> thread_;
    std::mutex mutex_;
    std::mutex mutexForFuncs_;
    std::vector<Hccl::DaemonFunc *> daemonFuncs_;
};

#endif // BACKGROUND_THREAD_H
