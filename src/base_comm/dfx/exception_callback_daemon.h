/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_EXCEPTION_CALLBACK_DAEMON_H
#define HCOMM_EXCEPTION_CALLBACK_DAEMON_H

#include "daemon_func.h"
#include "hcomm/hcomm_exception_notify.h"
#include "aicpu_hccl_sqcq.h"
#include <unordered_map>
#include <unordered_set>

namespace hccl {
class Thread;
}

namespace Hccl {
class StreamLite;
}

namespace Hcomm {

class ExceptionCallBackDeamon : public Hccl::DaemonFunc {
public:
    static ExceptionCallBackDeamon& GetInstance();
    int32_t HandleExceptionCqe();
    void Call() override;
    void ClearStreamState(uint32_t sqId);

private:
    int32_t CheckExceptionCqe(hccl::Thread *thread, uint32_t devId, HcommExceptionInfo &exceptionInfo);
    bool IsStreamActive(Hccl::StreamLite *streamLite);
    void FillExceptionInfo(HcommExceptionInfo &exceptionInfo, hccl::Thread *thread,
        uint64_t channel, uint32_t taskId, const rtLogicCqReport_t &cqeException);
    uint32_t SwitchCqeErrCodeToHcclErrCode(uint32_t cqeErrCode);
    int32_t CheckRepeatBySqeId(Hccl::StreamLite *streamLite, uint32_t devId,
        uint16_t taskId, uint16_t streamId);
    static uint32_t GetSqeId(uint16_t taskId, uint16_t streamId);
    static bool IsSqValid(uint32_t devId, uint32_t sqId);

    std::unordered_map<uint32_t, uint32_t> threadsPrinted_; // sqId -> sqeId
    std::unordered_set<uint32_t> sqCqeErrorSet_; // 记录CqReportRecv返回kCqeInnerError的sqId
    // bool stopCall_{false};
};

}  // namespace Hcomm

#endif  // HCOMM_EXCEPTION_CALLBACK_DAEMON_H
