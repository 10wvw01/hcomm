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
#include <sched.h>
#include <time.h>
#include <unistd.h>
#include "adapter_hal_pub.h"
#include "adapter_hal.h"
#include "adapter_rts_common.h"
#include "sal_pub.h"
#include "executor_tracer.h"
#include "aicpu_daemon_service.h"
//#include "exception_callback_daemon.h"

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
    s32 deviceLogicId = 0;
    (void)hrtGetDevice(&deviceLogicId);
    u32 phyDevId = 0;
    int ret = hrtGetDevicePhyIdByIndex(static_cast<u32>(deviceLogicId), phyDevId);
    if (ret != 0) {
        HCCL_WARNING("[BackgroundThread][BindCpuAffinity] hrtGetDevicePhyIdByIndex failed, ret[0x%016llx]",
            HCCL_ERROR_CODE(ret));
        phyDevId = static_cast<u32>(deviceLogicId);
    }

    int64_t ccpuNum = 0;
    int64_t dcpuNum = 0;
    int64_t acpuNum = 0;
    ret = hrtHalGetDeviceInfo(phyDevId, MODULE_TYPE_CCPU, INFO_TYPE_CORE_NUM, &ccpuNum);
    if (ret != HCCL_SUCCESS || ccpuNum <= 0) {
        HCCL_WARNING("[BackgroundThread][BindCpuAffinity] get ccpuNum failed, ret[0x%016llx], ccpuNum[%lld]",
            HCCL_ERROR_CODE(ret), ccpuNum);
        return;
    }
    (void)hrtHalGetDeviceInfo(phyDevId, MODULE_TYPE_DCPU, INFO_TYPE_CORE_NUM, &dcpuNum);
    (void)hrtHalGetDeviceInfo(phyDevId, MODULE_TYPE_AICPU, INFO_TYPE_CORE_NUM, &acpuNum);
    int64_t cpuCoreNum = ccpuNum + dcpuNum + acpuNum;

    HCCL_INFO("[BackgroundThread][BindCpuAffinity]ccpuNum[%lld] dcpuNum[%lld], acpuNum[%lld], cpuCoreNum[%lld]",ccpuNum, dcpuNum, acpuNum, cpuCoreNum);

    unsigned int cpuId = 0;

    cpu_set_t mask;
    cpu_set_t get;

    CPU_ZERO(&mask);

    // 设置线程CPU亲和力
    CPU_SET(cpuId, &mask);
    ret = pthread_setaffinity_np(pthread_self(), sizeof(mask), &mask);
    if (ret < 0) {
        HCCL_WARNING("[BackgroundThread][BindCpuAffinity] could not set CPU affinity");
    }

    // 获取线程cpu亲和力
    CPU_ZERO(&get);
    ret = pthread_getaffinity_np(pthread_self(), sizeof(get), &get);
    if (ret < 0) {
        HCCL_WARNING("[BackgroundThread][BindCpuAffinity] could not get CPU affinity");
    }

    if (CPU_ISSET(cpuId, &get)) { // 检查cpuid是否在这个集合中
        HCCL_INFO("[BackgroundThread][BindCpuAffinity]dev is %d thread %llu is running in processor %d.", phyDevId, pthread_self(), cpuId);
    } else {
        HCCL_INFO("[BackgroundThread][BindCpuAffinity]dev is %d thread %llu is not running in processor %d.", phyDevId, pthread_self(), cpuId);
    }

    // int sret = pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
    // if (sret != 0) {
    //     HCCL_WARNING("[BackgroundThread][BindCpuAffinity] pthread_setaffinity_np failed, ret[%d], errno[%d]",
    //         sret, errno);
    // } else {
    //     HCCL_INFO("[BackgroundThread][BindCpuAffinity] bind CCPU success, phyDevId[%u], ccpuNum[%lld], cpuCoreNum[%lld]",
    //         phyDevId, ccpuNum, cpuCoreNum);
    // }
}

void BackgroundThread::ServiceRun()
{
    HCCL_RUN_INFO("Start background thread");
    while (true) {
        HCCL_RUN_INFO("ServiceRun111111111111111");
        std::unique_lock<std::mutex> lock(mutexForFuncs_);
        for (auto &func : daemonFuncs_) {
            func->Call();
            if (needBreak_.load()) {
                break;
            }
        }
        lock.unlock();
        SaluSleep(TEN_MILLISECOND_OF_USLEEP * 100);
    }
    HCCL_RUN_INFO("Exit background thread");
}

void BackgroundThread::ThreadEntry()
{
    HCCL_INFO("[BackgroundThread][ThreadEntry] begin");
    BindCpuAffinity();
    ready_.store(true);

    try {
        ServiceRun();
    } catch (const std::exception &e) {
        HCCL_ERROR("[BackgroundThread][ThreadEntry] exception: %s", e.what());
    } catch (...) {
        HCCL_ERROR("[BackgroundThread][ThreadEntry] unknown exception");
    }

    exited_.store(true);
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

    // AicpuComContext *ctx = AicpuGetComContext();

    // hrtHalStartMC2MaintenanceThread(
    //     dfx_tracer::ExecutorTracer::BackGroundDfx, ctx, dfx_tracer::ExecutorTracer::StopBackGroundDfx, ctx);
    static auto commandToBackGroud = Hccl::CommandToBackGroud::Default;
    static auto daemonServiceRun = [](void *info) {
        Hccl::AicpuDaemonService::GetInstance().ServiceRun(info);
    };
    static auto daemonServiceStop = [](void *info) {
        Hccl::AicpuDaemonService::GetInstance().ServiceStop(info);
    };

    // 注册守护进程函数
    //Hccl::AicpuDaemonService::GetInstance().Register(&Hcomm::ExceptionCallBackDeamon::GetInstance());


    // 启动背景线程
    if (Hccl::StartMC2MaintenanceThread != nullptr) {
        Hccl::StartMC2MaintenanceThread(daemonServiceRun, &commandToBackGroud, daemonServiceStop, &commandToBackGroud);
        HCCL_RUN_INFO("[%s]start BackGround thread success.", __func__);
    } else {
        HCCL_WARNING("[%s]StartMC2MaintenanceThread func is nullptr", __func__);
    }


    HCCL_INFO("[BackgroundThread][Start] success");
    return HCCL_SUCCESS;
}

void BackgroundThread::MonitorThread()
{
    HCCL_INFO("[BackgroundThread][MonitorThread] start");
    int ret = hrtHalBindCgroup(BIND_COMCPU_CGROUP);
    if (ret !=0) {
       HCCL_ERROR("[BackgroundThread][MonitorThread] hrtHalBindCgroup failed ret = %d", ret); 
    }

    HCCL_INFO("[BackgroundThread][MonitorThread] MonitorThread pid=%d", getpid());

    cpu_set_t cpu_set;
    CPU_ZERO(&cpu_set);
    CPU_SET(0, &cpu_set);
    ret = sched_setaffinity(gettid(), sizeof(cpu_set), &cpu_set);
    if (ret !=0) {
       HCCL_ERROR("[BackgroundThread][MonitorThread] sched_setaffinity 0 failed ret = %d", ret); 
    }


    CPU_ZERO(&cpu_set);
    CPU_SET(1, &cpu_set);
    ret = sched_setaffinity(gettid(), sizeof(cpu_set), &cpu_set);
    if (ret !=0) {
       HCCL_ERROR("[BackgroundThread][MonitorThread] sched_setaffinity 1 failed ret = %d", ret); 
    }

    CPU_ZERO(&cpu_set);
    CPU_SET(3, &cpu_set);
    ret = sched_setaffinity(gettid(), sizeof(cpu_set), &cpu_set);
    if (ret !=0) {
       HCCL_ERROR("[BackgroundThread][MonitorThread] sched_setaffinity 3 failed ret = %d", ret); 
    }

    while (true) {
        HCCL_INFO("[BackgroundThread][MonitorThread] MonitorThread runing");
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }
}

HcclResult BackgroundThread::Stop()
{
    std::lock_guard<std::mutex> lock(mutex_);
    HCCL_INFO("[BackgroundThread][Stop] begin");

    Break();
    stopFlag_.store(true);

    // if (thread_.joinable()) {
    //     pthread_t tid = thread_.native_handle();
    //     struct timespec ts;
    //     clock_gettime(CLOCK_REALTIME, &ts);
    //     ts.tv_sec += JOIN_TIMEOUT_SEC;
    //     int ret = pthread_timedjoin_np(tid, nullptr, &ts);
    //     if (ret == ETIMEDOUT) {
    //         HCCL_ERROR("[BackgroundThread][Stop] join timeout after %u s, canceling thread", JOIN_TIMEOUT_SEC);
    //         pthread_cancel(tid);
    //     }
    //     thread_.detach();
    // }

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
