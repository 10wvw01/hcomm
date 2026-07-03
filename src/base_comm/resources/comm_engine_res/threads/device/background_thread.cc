/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#define _GNU_SOURCE
#include "background_thread.h"
#include <unistd.h>
#include <pthread.h>
#include <time.h>
#include "base_thread_cqe_monitor.h"
#include "adapter_hal_pub.h"

using namespace hccl;

constexpr int32_t MODULE_TYPE_AICPU_VAL = 1;
constexpr int32_t MODULE_TYPE_CCPU_VAL = 2;
constexpr int32_t MODULE_TYPE_DCPU_VAL = 3;
constexpr int32_t INFO_TYPE_CORE_NUM_VAL = 3;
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
    s32 deviceLogicId = 0;
    (void)hrtGetDevice(&deviceLogicId);
    u32 phyDevId = 0;
    HcclResult ret = hrtGetDevicePhyIdByIndex(static_cast<u32>(deviceLogicId), phyDevId);
    if (ret != HCCL_SUCCESS) {
        HCCL_WARNING("[BackgroundThread][BindCpuAffinity] hrtGetDevicePhyIdByIndex failed, ret[0x%016llx]",
            HCCL_ERROR_CODE(ret));
        return;
    }

    int64_t ccpuNum = 0;
    int64_t dcpuNum = 0;
    int64_t acpuNum = 0;
    (void)hrtHalGetDeviceInfo(phyDevId, MODULE_TYPE_CCPU_VAL, INFO_TYPE_CORE_NUM_VAL, &ccpuNum);
    (void)hrtHalGetDeviceInfo(phyDevId, MODULE_TYPE_DCPU_VAL, INFO_TYPE_CORE_NUM_VAL, &dcpuNum);
    (void)hrtHalGetDeviceInfo(phyDevId, MODULE_TYPE_AICPU_VAL, INFO_TYPE_CORE_NUM_VAL, &acpuNum);
    int64_t cpuCoreNum = ccpuNum + dcpuNum + acpuNum;

    if (ccpuNum <= 0 || cpuCoreNum <= 0) {
        HCCL_WARNING("[BackgroundThread][BindCpuAffinity] invalid ccpuNum[%lld] or cpuCoreNum[%lld]", ccpuNum,
            cpuCoreNum);
        return;
    }

    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    for (int64_t i = 0; i < ccpuNum; i++) {
        CPU_SET(static_cast<size_t>(phyDevId * cpuCoreNum + i), &cpuset);
    }
    int sret = pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
    if (sret != 0) {
        HCCL_WARNING("[BackgroundThread][BindCpuAffinity] pthread_setaffinity_np failed, ret[%d], phyDevId[%u], "
            "ccpuNum[%lld], cpuCoreNum[%lld]", sret, phyDevId, ccpuNum, cpuCoreNum);
    } else {
        HCCL_INFO("[BackgroundThread][BindCpuAffinity] bind CCPU success, phyDevId[%u], ccpuNum[%lld]", phyDevId,
            ccpuNum);
    }
}

void BackgroundThread::ThreadEntry(Hccl::CommandToBackGroud *cmd)
{
    HCCL_INFO("[BackgroundThread][ThreadEntry] begin");

    GetInstance().BindCpuAffinity();
    GetInstance().ready_.store(true);

    try {
        Hccl::AicpuDaemonService::GetInstance().ServiceRun(cmd);
    } catch (const std::exception &e) {
        HCCL_ERROR("[BackgroundThread][ThreadEntry] exception: %s", e.what());
    } catch (...) {
        HCCL_ERROR("[BackgroundThread][ThreadEntry] unknown exception");
    }

    GetInstance().exited_.store(true);
    HCCL_WARNING("[BackgroundThread][ThreadEntry] thread exited");
}

HcclResult BackgroundThread::Start(u32 deviceLogicId)
{
    std::lock_guard<std::mutex> lock(mutex_);
    HCCL_INFO("[BackgroundThread][Start] begin, deviceLogicId[%u]", deviceLogicId);

    Hccl::AicpuDaemonService::GetInstance().Reset();

    unsigned int hostPid = 0;
    unsigned int vfId = 0;
    HcclResult ret = HrtHalDrvQueryProcessHostPid(getpid(), nullptr, &vfId, &hostPid, nullptr);
    if (ret != HCCL_SUCCESS) {
        HCCL_WARNING("[BackgroundThread][Start] HrtHalDrvQueryProcessHostPid fail, ret[0x%016llx]",
            HCCL_ERROR_CODE(ret));
    }

    hcomm::BaseThreadCqeMonitor::GetInstance().Init(deviceLogicId, hostPid, vfId);
    Hccl::AicpuDaemonService::GetInstance().Register(&hcomm::BaseThreadCqeMonitor::GetInstance());

    command_ = Hccl::CommandToBackGroud::Default;
    ready_.store(false);
    exited_.store(false);
    lastHeartbeat_ = 0;

    try {
        thread_ = std::thread(ThreadEntry, &command_);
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
    HCCL_RUN_INFO("[BackgroundThread][Start] success, deviceLogicId[%u], hostPid[%u], vfId[%u]",
        deviceLogicId, hostPid, vfId);
    return HCCL_SUCCESS;
}

HcclResult BackgroundThread::Stop()
{
    std::lock_guard<std::mutex> lock(mutex_);
    HCCL_INFO("[BackgroundThread][Stop] begin");

    Hccl::AicpuDaemonService::GetInstance().Break();
    command_ = Hccl::CommandToBackGroud::Stop;
    hcomm::BaseThreadCqeMonitor::GetInstance().Stop();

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
    uint64_t current = Hccl::AicpuDaemonService::GetInstance().GetHeartbeat();
    if (current == lastHeartbeat_ && current > 0) {
        return false;
    }
    lastHeartbeat_ = current;
    return true;
}
