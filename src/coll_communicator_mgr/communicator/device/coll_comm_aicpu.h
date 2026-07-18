/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */


#ifndef __COLL_COMM_AICPU_H__
#define __COLL_COMM_AICPU_H__

#include "common.h"
#include "aicpu_init_param.h"
#include "topo_matcher.h"
#include "hcomm_primitives.h"
#include "transport_pub.h"
#include "task_exception.h"
#include "aicpu_launch_manager.h"
#include "hdc_pub.h"
#include "ns_recovery/aicpu/ns_recovery_lite.h"
#include <atomic>
#include "hcclCommDfxLite.h"
#include "error_message_v2.h"
#include "kfc.h"
#include "aicpu_hdc.h"
#include "hccl/hccl_types.h"
#include "resource_mgr/local/my_rank/comm_engine_reses/comm_engine_res_aicpu_mgr.h"
#include "resource_mgr/remote/channel_aicpu_mgr.h"

using namespace hccl;

class CollCommAicpu {
public:
    ~CollCommAicpu();
    HcclResult InitAicpuIndOp(CommAicpuParam *commAicpuParam);
    HcclResult InitThreads(ThreadMgrAicpuParam *param);
    HcclResult AllocChannelResource(HcclChannelUrmaRes *commParam);
    HcclResult Resume(HcclChannelUrmaRes *commParam);
    HcclResult NotifyFree(NotifyMgrAicpuParam *param);
    HcclResult NotifyAlloc(NotifyMgrAicpuParam *param);
    const std::vector<std::shared_ptr<Thread>>& GetAllThread();
    const HcclTopoInfo& GetTopoInfo() { return topoInfo_; }
    const std::string& GetIdentifier() { return identifier_; }

    // taskException
    bool IsErrorReported() { return isErrorReported_; }
    void SetErrorReported(bool isErrorReported) { isErrorReported_ = isErrorReported; }
    HcclResult SendErrorMessageReportToHost(Hccl::ErrorMessageReport& errMsgInfo);
    HcclResult RegisterProfCallBack();
    HcclCommDfxLite* GetHcclCommDfxLite() { return &dfx_; };
    std::shared_mutex& GetThreadMutex();
    u32 GetDevId() { return devId_; }

    // h2d - d2h通道信息交互
    HcclResult BackGroundGetCmd(Hccl::KfcCommand &cmd);
    HcclResult BackGroundSetStatus(Hccl::KfcStatus state);
    u32 UpdateIndex();

    HcclCommStatus GetCommmStatus() { return commStatus_; }
    void SetCommmStatus(HcclCommStatus status);

    // N秒快恢
    hccl::NsRecoveryLitePtr GetNsRecoveryLitePtr();
    HcclResult Clean();

    HcclResult CheckIndOpExecStatus(bool timeout);

private:
    // 初始化
    void InitIndopEnv(CommAicpuParam *commAicpuParam);
    HcclResult InitHDCommunicate(CommAicpuParam *commAicpuParam);
    HcclResult InitManagers();

    void InitBackGroundThread();

    u32 devId_{0};
    //通用的通道
    std::shared_ptr<hccl::HDCommunicate> kfcControlTransferH2D_{nullptr};
    std::shared_ptr<hccl::HDCommunicate> kfcStatusTransferD2H_{nullptr};

    std::string identifier_;
    HcclCommStatus commStatus_{HcclCommStatus::HCCL_COMM_STATUS_INVALID};
    HcclTopoInfo topoInfo_;

    // 资源管理器
    std::unique_ptr<CommEngineResAicpuMgr> commEngineResAicpuMgr_;
    std::unique_ptr<ChannelAicpuMgr> channelAicpuMgr_;

    // N秒快恢相关
    hccl::NsRecoveryLitePtr nsRecoveryLitePtr_{nullptr};

    // dfx
    bool isErrorReported_{false}; // 是否上报了taskException信息
    HcclCommDfxLite dfx_;
    u32 index_{0};
};

#endif // __COLL_COMM_AICPU_H__
