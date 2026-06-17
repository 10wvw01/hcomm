/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef AICPU_TS_UBOE_CHANNEL_H
#define AICPU_TS_UBOE_CHANNEL_H

#include "aicpu_ts_ub_channel.h"

namespace hcomm {

constexpr char_t FINISH_MSG[FINISH_MSG_SIZE] = "Uboe Comm Pipe ready!";

class AicpuTsUboeChannel : public AicpuTsUbChannel {
public:
    AicpuTsUboeChannel(EndpointHandle endpointHandle, const HcommChannelDesc &channelDesc);
    ~AicpuTsUboeChannel() = default;

    HcommChannelKind GetChannelKind() const override
    {
        return HcommChannelKind::AICPU_TS_UBOE;
    }

    ChannelStatus GetStatus() override;

protected:
    HcclResult BuildConnection() override;
    const char_t* GetFinishMsg() const override { return FINISH_MSG; }
    const char_t* GetModuleName() const override { return "AicpuTsUboeChannel"; }

    void SendEidData();
    void RecvEidData();
    void SendFinish();
    void RecvFinish();
    void EidPack();
    void RmtEidUnpackProc(Hccl::IpAddress& rmtAddr);
    void RecvEidDataProcess();
    void ProcessUboeState();

    MAKE_ENUM(UboeStatus, INIT, SEND_EID, RECV_EID, PROCESS_EID_DATA, BUILD_CONN, SEND_SIZE, RECV_SIZE, SEND_DATA,
        RECV_DATA, SEND_FIN, RECV_FIN, PROCESS_DATA, SET_READY, READY)
    UboeStatus uboeStatus{UboeStatus::INIT};
};

} // namespace hcomm

#endif // AICPU_TS_UBOE_CHANNEL_H
