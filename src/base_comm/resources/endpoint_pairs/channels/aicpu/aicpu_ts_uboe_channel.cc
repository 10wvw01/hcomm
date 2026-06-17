/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software; you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "aicpu_ts_uboe_channel.h"
#include "endpoint.h"
#include "orion_adpt_utils.h"
#include "hcomm_c_adpt.h"
#include "exception_handler.h"

// Orion
#include "adapter_rts_common.h"
#include "coll_alg_param.h"
#include "topo_common_types.h"
#include "virtual_topo.h"
#include "tp_manager.h"

namespace hcomm {

AicpuTsUboeChannel::AicpuTsUboeChannel(EndpointHandle endpointHandle, const HcommChannelDesc &channelDesc)
    : AicpuTsUbChannel(endpointHandle, channelDesc)
{
}

HcclResult AicpuTsUboeChannel::BuildConnection()
{
    Hccl::OpMode        opMode = Hccl::OpMode::OPBASE;
    bool                devUsed  = true;  // aicpu 为 true
    Hccl::LinkProtocol  protocol;
    CHK_RET(CommProtocolToLinkProtocol(localEp_.protocol, protocol));

    Hccl::IpAddress locIpv4Addr;
    Hccl::IpAddress rmtIpv4Addr;
    CHK_RET(CommAddrToIpAddress(localEp_.commAddr, locIpv4Addr));
    CHK_RET(CommAddrToIpAddress(remoteEp_.commAddr, rmtIpv4Addr));
    HCCL_INFO("[AicpuTsUboeChannel][%s] LinkProtocol[%s], locIpv4Addr[%s], rmtIpv4Addr[%s]",
        __func__, protocol.Describe().c_str(), locIpv4Addr.Describe().c_str(), rmtIpv4Addr.Describe().c_str());
    HCCL_INFO("[RmaConnManager::%s] locAddr_[%s], rmtAddr_[%s]",
        __func__, locAddr_.Describe().c_str(), rmtAddr_.Describe().c_str());

    s32 deviceLogicId;
    CHK_RET(hrtGetDevice(&deviceLogicId));
    Hccl::TpManager::GetInstance(deviceLogicId).Init();

    const u8 qosPre = static_cast<u8>(
        (channelDesc_.qos > 7U) ? Hccl::kRaUbGetTpInfoParamDefaultQos : (channelDesc_.qos & 7U));

    std::unique_ptr<Hccl::DevUbConnection> ubConn = std::make_unique<Hccl::DevUbUboeConnection>(rdmaHandle_,
        locAddr_, rmtAddr_, opMode, devUsed, Hccl::HrtUbJfcMode::STARS_POLL, locIpv4Addr, rmtIpv4Addr, qosPre);
    CHK_SMART_PTR_NULL(ubConn);

    commonRes_.connVec.clear();
    commonRes_.connVec.emplace_back(ubConn.get());
    connections_.clear();
    connections_.push_back(std::move(ubConn));

    return HCCL_SUCCESS;
}

void AicpuTsUboeChannel::EidPack()
{
    Hccl::IpAddress locIpv4Addr;
    CommAddrToIpAddress(localEp_.commAddr, locIpv4Addr);
    Hccl::RdmaHandleManager::GetInstance().GetEidByIpv4Addr(locIpv4Addr, locAddr_);
    sendEidData_ = locAddr_.GetUniqueId();
    HCCL_INFO("[AicpuTsUboeChannel::%s] locIpv4Addr[%s], locAddr_[%s], sendEidData_ size[%u]",
        __func__, locIpv4Addr.Describe().c_str(), locAddr_.Describe().c_str(), sendEidData_.size());
}

void AicpuTsUboeChannel::SendEidData()
{
    EidPack();
    socket_->SendAsync(reinterpret_cast<u8 *>(sendEidData_.data()), sendEidData_.size());
    HCCL_INFO("[AicpuTsUboeChannel::%s] send eid data, size=%llu", __func__, sendEidData_.size());
}

void AicpuTsUboeChannel::RecvEidData()
{
    recvEidData_.resize(sendEidData_.size());
    socket_->RecvAsync(reinterpret_cast<u8 *>(recvEidData_.data()), recvEidData_.size());
    HCCL_INFO("[AicpuTsUboeChannel::%s] recv eid data, size=%llu", __func__, recvEidData_.size());
}

void AicpuTsUboeChannel::RecvEidDataProcess()
{
    RmtEidUnpackProc(rmtAddr_);
}

void AicpuTsUboeChannel::RmtEidUnpackProc(Hccl::IpAddress& rmtAddr)
{
    Hccl::IpAddress rmtEidAddr(recvEidData_);
    rmtAddr = rmtEidAddr;
    HCCL_INFO("[AicpuTsUboeChannel::%s] rmtAddr[%s]", __func__, rmtAddr.Describe().c_str());
}

void AicpuTsUboeChannel::SendFinish()
{
    HCCL_INFO("start send Finish Msg [%s]", GetFinishMsg());
    sendFinishMsg_ = std::vector<char>(GetFinishMsg(), GetFinishMsg() + FINISH_MSG_SIZE);
    socket_->SendAsync(reinterpret_cast<u8 *>(sendFinishMsg_.data()), FINISH_MSG_SIZE);
    HCCL_INFO("end send Finish Msg [%s]", GetFinishMsg());
}

void AicpuTsUboeChannel::RecvFinish()
{
    recvFinishMsg_.resize(FINISH_MSG_SIZE);
    HCCL_INFO("start recv Finish Msg [%s]", GetFinishMsg());
    socket_->RecvAsync(reinterpret_cast<u8 *>(recvFinishMsg_.data()), FINISH_MSG_SIZE);
    HCCL_INFO("end recv Finish Msg [%s]", GetFinishMsg());
}

void AicpuTsUboeChannel::ProcessUboeState()
{
    auto SetState = [&](UboeStatus next, ChannelStatus ch) { uboeStatus = next; channelStatus = ch; };

    switch (uboeStatus) {
        case UboeStatus::INIT:
            SetState(UboeStatus::SEND_EID, ChannelStatus::SOCKET_OK);
            break;
        case UboeStatus::SEND_EID:
            SendEidData(); SetState(UboeStatus::RECV_EID, channelStatus);
            break;
        case UboeStatus::RECV_EID:
            RecvEidData(); SetState(UboeStatus::PROCESS_EID_DATA, channelStatus);
            break;
        case UboeStatus::PROCESS_EID_DATA:
            RecvEidDataProcess(); SetState(UboeStatus::BUILD_CONN, channelStatus);
            break;
        case UboeStatus::BUILD_CONN:
            BuildConn(); SetState(UboeStatus::SEND_SIZE, channelStatus);
            break;
        case UboeStatus::SEND_SIZE:
            if (IsResReady()) { SendDataSize(); SetState(UboeStatus::RECV_SIZE, channelStatus); }
            break;
        case UboeStatus::RECV_SIZE:
            RecvDataSize(); SetState(isRecvFirst_ ? UboeStatus::RECV_DATA : UboeStatus::SEND_DATA, channelStatus);
            break;
        case UboeStatus::SEND_DATA:
            SendExchangeData(); SetState(isRecvFirst_ ? UboeStatus::PROCESS_DATA : UboeStatus::RECV_DATA, channelStatus);
            break;
        case UboeStatus::RECV_DATA:
            RecvExchangeData(); SetState(isRecvFirst_ ? UboeStatus::SEND_DATA : UboeStatus::PROCESS_DATA, channelStatus);
            break;
        case UboeStatus::PROCESS_DATA:
            if (RecvDataProcess()) {
                uboeStatus = UboeStatus::SEND_FIN;
            } else {
                channelStatus = ChannelStatus::READY;
                uboeStatus = UboeStatus::READY;
            }
            break;
        case UboeStatus::SEND_FIN:
            if (IsConnsReady()) { SendFinish(); SetState(UboeStatus::RECV_FIN, channelStatus); }
            break;
        case UboeStatus::RECV_FIN:
            RecvFinish(); SetState(UboeStatus::SET_READY, channelStatus);
            break;
        case UboeStatus::SET_READY:
            channelStatus = ChannelStatus::READY; SetState(UboeStatus::READY, ChannelStatus::READY);
            break;
        default:
            break;
    }
}

ChannelStatus AicpuTsUboeChannel::GetStatus()
{
    if (channelStatus == ChannelStatus::READY) {
        return channelStatus;
    }
    if (channelStatus == ChannelStatus::INIT) uboeStatus = UboeStatus::INIT;

    if (!IsSocketReady()) return channelStatus;

    ProcessUboeState();
    if (channelStatus == ChannelStatus::READY && socket_ != nullptr) {
        SocketMgr::GetInstance(devicePhyId_).PutSocket(socketConfig_, socket_);
        socket_ = nullptr;
    }

    return channelStatus;
}

} // namespace hcomm
