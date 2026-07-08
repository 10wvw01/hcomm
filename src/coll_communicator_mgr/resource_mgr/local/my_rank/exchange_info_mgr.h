/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef EXCHANGE_INFO_MGR_H
#define EXCHANGE_INFO_MGR_H

#include "hcomm_res_defs.h"
#include "common.h"
#include "coll_comm_config_consistency.h"
#include "socket/socket.h"
#include "binary_stream.h"
#include "rank_consistency_checker_v2.h"

namespace hccl {
constexpr u64 MAX_EXCHANGE_DATA_LEN_HDC = 2ULL * 1024;
class ExchangeInfoMgr {
public:
    ExchangeInfoMgr();
    ~ExchangeInfoMgr();

    HcclResult BatchExchangeAndCheckConsistency(
        const HcclChannelDesc* channelDescs,
        const std::vector<HcommChannelDesc> &hcommDescs,
        uint32_t channelNum,
        CollCommConfigConsistency &collCommConfigConsistency,
        CommEngine engine);
    HcclResult BatchExchangeUserInfos(
        const std::vector<Hccl::Socket*> &sockets,
        const std::vector<u32> &remoteRanks,
        CollCommConfigConsistency &collCommConfigConsistency,
        bool isAsync,
        std::vector<CheckFrameV2> &remoteFrames);
    HcclResult WaitAllAsyncComplete(const std::vector<Hccl::Socket*> &sockets,
        const std::vector<u32> &remoteRanks);
private:
    HcclResult PrepareExchangeData(CollCommConfigConsistency &collCommConfigConsistency);
    uint8_t exchangeData_[MAX_EXCHANGE_DATA_LEN_HDC];
};
} // namespace hccl

#endif // EXCHANGE_INFO_MGR_H
