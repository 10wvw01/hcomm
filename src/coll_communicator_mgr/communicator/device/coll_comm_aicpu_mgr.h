/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */


#ifndef __COLL_COMM_AICPU_MGR_H__
#define __COLL_COMM_AICPU_MGR_H__

#include "coll_comm_aicpu.h"
#include "hccl_diag.h"
#include "daemon_func.h"

class CollCommAicpuMgr {
public:
    static CollCommAicpuMgr& GetInstance();

    HcclResult InitComm(CommAicpuParam *commAicpuParam);
    HcclResult AcquireComm(const std::string &group, CollCommAicpu **aicpuComm);
    CollCommAicpu* GetCommByGroup(const std::string &group);
    void ReleaseCommByGroup(const std::string &group);
    CollCommAicpu* GetComm(const std::string &group);
    ReadWriteLockBase& GetCommMutex();
    HcclResult GetCommAll(std::vector<std::pair<std::string, CollCommAicpu*>> &aicpuCommInfo);
    HcclResult DestroyCommByGroup(const std::string &group);

    HcclResult ChannelInit(HcclChannelUrmaRes *commParam);
    HcclResult ChannelUpdate(HcclChannelUrmaRes *commParam);
    HcclResult ThreadInit(ThreadMgrAicpuParam *param);
    HcclResult NotifyInit(NotifyMgrAicpuParam *param);

    HcclResult DfxOpInfoInit(HcclDfxOpInfo *aicpuDfxInfo, const std::string& commTag);
    HcclResult ProfilingReportDeviceOp();
    HcclResult UpdateTask(const std::string &group);

    HcclResult ProcessPendingDestroys();

    void InitBackGroundThread(u32 devId);
    void InitIndopEnv(CommAicpuParam *commAicpuParam);

    void SetOldA5Comm(const std::string &group, void *oldA5Comm);

private:
    class DestroyFunc : public Hccl::DaemonFunc {
    public:
        DestroyFunc() = default;
        DestroyFunc(const DestroyFunc&) = delete;
        DestroyFunc& operator=(const DestroyFunc&) = delete;
        void Call() override;
        bool stopCall_{false};
    };

    CollCommAicpuMgr() = default;
    CollCommAicpuMgr(const CollCommAicpuMgr&) = delete;
    CollCommAicpuMgr& operator=(const CollCommAicpuMgr&) = delete;

    ReadWriteLockBase commMapMutex_;
    std::unordered_map<std::string, std::unique_ptr<CollCommAicpu>> commMap_;
    std::unordered_map<std::string, void*> oldA5CommMap_;
    DestroyFunc destroyFunc_;
};

#endif // __COLL_COMM_AICPU_MGR_H__
