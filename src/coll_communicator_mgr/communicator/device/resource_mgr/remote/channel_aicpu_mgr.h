/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef __CHANNEL_AICPU_MGR_H__
#define __CHANNEL_AICPU_MGR_H__

#include "common.h"
#include "channel_param.h"
#include "ub_transport_lite_impl.h"
#include "p2p_transport_lite_impl.h"
#include "roce_transport_lite_impl.h"
#include <unordered_map>
#include <memory>
#include <functional>
#include <vector>

class ChannelAicpuMgr {
public:
    using DfxCallback = std::function<HcclResult(u32, u32, const Hccl::TaskParam&, u64)>;
    using AddChannelRemoteRankIdCallback = std::function<void(u64, u32)>;

    ChannelAicpuMgr() = default;
    ~ChannelAicpuMgr() = default;

    void SetDfxCallback(DfxCallback callback) { dfxCallback_ = callback; }
    void SetAddChannelRemoteRankIdCallback(AddChannelRemoteRankIdCallback callback) { addChannelRemoteRankIdCallback_ = callback; }

    HcclResult AllocChannelResource(HcclChannelUrmaRes *commParam);
    HcclResult Resume(HcclChannelUrmaRes *commParam);
    HcclResult Clean();

private:
    HcclResult InitUrmaChannel(HcclChannelUrmaRes *commParam);
    HcclResult ProcessUrmaRes(HcclChannelUrmaRes *commParam, bool isInit);
    HcclResult ParsePackData(std::vector<char> &data, ChannelHandle &handle);
    HcclResult ResumePackData(std::vector<char> &data, ChannelHandle &handle);
    HcclResult RegisterChannelAddDfxTaskInfo(ChannelHandle channel);

    std::unordered_map<ChannelHandle, std::unique_ptr<Hccl::UbTransportLiteImpl>> ubTransportMap_;
    std::unordered_map<ChannelHandle, std::unique_ptr<Hccl::P2PTransportLiteImpl>> p2pTransportMap_;
    std::unordered_map<ChannelHandle, std::unique_ptr<Hccl::RoceTransportLiteImpl>> roceTransportMap_;
    DfxCallback dfxCallback_;
    AddChannelRemoteRankIdCallback addChannelRemoteRankIdCallback_;
};

#endif // __CHANNEL_AICPU_MGR_H__
