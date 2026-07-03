/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef BASE_THREAD_CQE_MONITOR_H
#define BASE_THREAD_CQE_MONITOR_H

#include "daemon_func.h"
#include "hccl_common.h"
#include "aicpu_hccl_sqcq.h"
#include "hcomm/hcomm_exception_notify.h"
#include "channel.h"

struct DevCqEntry;

namespace hcomm {

class BaseThreadCqeMonitor : public Hccl::DaemonFunc {
public:
    static BaseThreadCqeMonitor &GetInstance();
    void Init(u32 devId, unsigned int hostPid, unsigned int vfId);
    void Stop();
    void Resume();
    void Call() override;

private:
    BaseThreadCqeMonitor() = default;
    ~BaseThreadCqeMonitor() override = default;

    void HandleExceptionCqe();
    void HandleChannelCqe();
    void ReportChannelException(const DevCqEntry &entry, const uint8_t *cqeData, uint32_t cqeSize,
        uint32_t status);
    HcclResult MapKindToExpandType(hcomm::HcommChannelKind kind, HcommExceptionExpandType &type) const;
    void ProcessCqe(const rtLogicCqReport_t &exceptionInfo, const dfx::CqeStatus &cqeStatus,
        uint64_t threadHandle);
    void FillExceptionInfo(HcommExceptionInfo &exInfo, const rtLogicCqReport_t &cqeReport,
        uint64_t threadHandle);

    bool stopCall_{false};
    bool externalStop_{false};
    u32 devId_{INVALID_UINT};
    unsigned int hostPid_{0};
    unsigned int vfId_{0};
};

}

#endif
