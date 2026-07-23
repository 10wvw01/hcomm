/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCCL_COMM_OP_RETRY_BASE_H
#define HCCL_COMM_OP_RETRY_BASE_H

#include "socket.h"
#include "op_retry_param.h"

namespace hcomm {
constexpr u32 OP_RETRY_MAX_CNT = 3;
constexpr u32 OP_RETRY_WAIT_AICPU_TIMEOUT = 5; // 等待Aicpu的时长, 单位s
constexpr u32 OP_RETRY_WAIT_AGENT_AICPU_TIMEOUT = 10; // 等待Agent+Aicpu的时长, 单位s
constexpr u32 OP_RETRY_POLL_AICPU_ERROR_INTERVAL = 1; // 正常状态轮询Aicpu错误码的间隔, 单位s
constexpr u32 OP_RETRY_POLL_RDMA_ERROR_INTERVAL = 1; // 正常状态轮询RDMA错误码的间隔, 单位s
constexpr u32 OP_RETRY_POLL_AICPU_STATE_INTERVAL = 10000; // 重执行状态轮询Aicpu状态的间隔, 单位us
constexpr u32 OP_RETRY_SEND_RECV_TIMEOUT = 200; // 发送和接收的超时时间, 单位s
constexpr u32 OP_RETRY_SEND_RECV_INTERVAL = 10000; // 发送和接收的间隔时间, 单位us
constexpr u32 OP_RETRY_KEEP_INTERVAL = 1; // 保活时间间隔, 单位s
constexpr u32 OP_RETRY_RUNNING_POLL_INTERVAL = 100000; // 重执行状态轮询状态的间隔, 单位us
constexpr u32 TIME_MS_TO_US = 1000;

// 重执行初始化需要用到的参数
struct OpRetryAgentParam {
    std::string group = ""; // 通信域ID (默认为rootHandle.identifier, 或者使用commConfig中指定的commName if any)
    std::shared_ptr<Socket> agentConnection = nullptr;
    std::shared_ptr<HDCommunicate> h2dPtr = nullptr;
    std::shared_ptr<HDCommunicate> d2hPtr = nullptr;
    std::shared_ptr<OpRetryThreadRes> opRetryThreadResPtr = nullptr;
    // OpRetryResetNotifyCallback notifyResetCallback;
    // OpRetrySetTransportStatusCallback setTransportStatusCallback;
    // OpRetryGetSwitchRanksCallback getSwitchRanksCallback;
    // OpRetrySetTransportResumeStatusCallBack setTransportResumeStatusCallback;
    // bool isEnableBackupLink;
    // bool isEnableSdmaRetry;
    // OpRetryAgentInfo agentInfo;
};
} // namespace hcomm

#endif
