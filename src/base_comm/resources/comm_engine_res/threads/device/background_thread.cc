/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "background_thread.h"
#include <unistd.h>
#include <pthread.h>
#include <time.h>
#include "adapter_hal_pub.h"
#include "adapter_hal.h"
#include "sal_pub.h"

using namespace hccl;

constexpr uint32_t READY_TIMEOUT_US = 1000000;
constexpr uint32_t READY_POLL_INTERVAL_US = 10000;
constexpr uint32_t JOIN_TIMEOUT_SEC = 5;

BackgroundThread &BackgroundThread::GetInstance()
{
    static BackgroundThread instance;
    return instance;
}

void BackgroundThread::BindCpuAffinity()
{
    HcclResult ret = hrtHalBindCgroup(BIND_COMCPU_CGROUP);
    if (ret != HCCL_SUCCESS) {
        HCCL_WARNING("[BackgroundThread][BindCpuAffinity] hrtHalBindCgroup(BIND_COMCPU_CGROUP) failed, ret[0x%016llx]",
            HCCL_ERROR_CODE(ret));
    } else {
        HCCL_INFO("[BackgroundThread][BindCpuAffinity] bind COMCPU cgroup success");
    }
}

void BackgroundThread::ServiceRun()
{
    HCCL_RUN_INFO("Start background thread");
    while (true) {
        if (stopFlag_.load()) {
            HCCL_RUN_INFO("Background thread returned");
            break;
        }

        std::unique_lock<std::mutex> lock(mutexForFuncs_);
        for (auto &func : daemonFuncs_) {
            func->Call();
            if (needBreak_.load()) {
                break;
            }
        }
        lock.unlock();

        if (needBreak_.load()) {
            HCCL_RUN_INFO("Background thread needBreak");
            break;
        }
        SaluSleep(TEN_MILLISECOND_OF_USLEEP);
    }
    HCCL_RUN_INFO("Exit background thread");
}

void BackgroundThread::ThreadEntry()
{
    HCCL_INFO("[BackgroundThread][ThreadEntry] begin");

    GetInstance().BindCpuAffinity();
    GetInstance().ready_.store(true);

    try {
        GetInstance().ServiceRun();
    } catch (const std::exception &e) {
        HCCL_ERROR("[BackgroundThread][ThreadEntry] exception: %s", e.what());
    } catch (...) {
        HCCL_ERROR("[BackgroundThread][ThreadEntry] unknown exception");
    }

    GetInstance().exited_.store(true);
    HCCL_WARNING("[BackgroundThread][ThreadEntry] thread exited");
}

void BackgroundThread::Register(Hccl::DaemonFunc *daemonFunc)
{
    std::unique_lock<std::mutex> lock(mutexForFuncs_);
    daemonFuncs_.push_back(daemonFunc);
    HCCL_INFO("[BackgroundThread] register daemonFunc");
}

void BackgroundThread::Break()
{
    needBreak_.store(true);
    HCCL_INFO("[BackgroundThread] received break");
}

void BackgroundThread::Reset()
{
    needBreak_.store(false);
    stopFlag_.store(false);
    HCCL_INFO("[BackgroundThread] state reset");
}

HcclResult BackgroundThread::Start()
{
    std::lock_guard<std::mutex> lock(mutex_);
    HCCL_INFO("[BackgroundThread][Start] begin");
    Reset();
    ready_.store(false);
    exited_.store(false);

    try {
        thread_ = std::thread(ThreadEntry);
    } catch (const std::exception &e) {
        HCCL_ERROR("[BackgroundThread][Start] std::thread create failed: %s", e.what());
        return HCCL_E_INTERNAL;
    }

    for (uint32_t i = 0; i < READY_TIMEOUT_US / READY_POLL_INTERVAL_US; ++i) {
        if (ready_.load()) { break; }
        usleep(READY_POLL_INTERVAL_US);
    }
    if (!ready_.load()) {
        HCCL_WARNING("[BackgroundThread][Start] thread not ready after %u us, continue anyway", READY_TIMEOUT_US);
    }

    started_.store(true);
    HCCL_RUN_INFO("[BackgroundThread][Start] success");
    return HCCL_SUCCESS;
}

HcclResult BackgroundThread::Stop()
{
    std::lock_guard<std::mutex> lock(mutex_);
    HCCL_INFO("[BackgroundThread][Stop] begin");

    Break();
    stopFlag_.store(true);

    if (thread_.joinable()) {
        pthread_t tid = thread_.native_handle();
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += JOIN_TIMEOUT_SEC;
        int ret = pthread_timedjoin_np(tid, nullptr, &ts);
        if (ret == ETIMEDOUT) {
            HCCL_ERROR("[BackgroundThread][Stop] join timeout after %u s, canceling thread", JOIN_TIMEOUT_SEC);
            pthread_cancel(tid);
        }
        thread_.detach();
    }

    started_.store(false);
    HCCL_RUN_INFO("[BackgroundThread][Stop] success");
    return HCCL_SUCCESS;
}

bool BackgroundThread::IsAlive() const
{
    if (!started_.load()) {
        return false;
    }
    if (exited_.load()) {
        return false;
    }
    return true;
}
