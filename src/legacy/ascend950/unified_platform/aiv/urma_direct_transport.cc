/**
* Copyright (c) 2025 Huawei Technologies Co., Ltd.
* This program is free software, you can redistribute it and/or modify it under the terms and conditions of
* CANN Open Software License Agreement Version 2.0 (the "License").
* Please refer to the License for details. You may not use this file except in compliance with the License.
* THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
* INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
* See LICENSE in the root of the software repository for the full text of the License.
*/
#include "urma_direct_transport.h"
#include "serializable.h"
#include "exchange_ub_buffer_dto.h"
#include "exchange_ub_conn_dto.h"
#include "local_ub_rma_buffer.h"
#include "sal.h"
#include "dlprof_func.h"
#include "orion_adapter_hccp.h"
#include "exception_util.h"

namespace Hccl {
constexpr u32    FINISH_MSG_SIZE             = 128;
constexpr char_t FINISH_MSG[FINISH_MSG_SIZE] = "Ub Comm Pipe ready!";

constexpr size_t RMT_BUFFER_VEC_SIZE = 3;
constexpr size_t RMT_BUFFER_INDEX = 2;
constexpr size_t CONN_NUM= 1;
constexpr u32    WQE_SIZE = 64;

UrmaDirectTransport::UrmaDirectTransport(CommonLocRes &commonLocRes, Attribution &attr, const LinkData &linkData,
                                        const Socket &socket, RdmaHandle rdmaHandle1)
    : BaseMemTransport(commonLocRes, attr, linkData, socket, TransportType::UB), rdmaHandle(rdmaHandle1)
{}

UrmaDirectTransport::UrmaDirectTransport(CommonLocRes &commonLocRes, Attribution &attr, const LinkData &linkData, 
                                        const Socket &socket, RdmaHandle rdmaHandle1,
                                        std::function<void(u32 streamId, u32 taskId, const TaskParam &taskParam)> callback)
    : BaseMemTransport(commonLocRes, attr, linkData, socket, TransportType::UB, callback), rdmaHandle(rdmaHandle1)
{}

RemoteUbRmaBuffer* UrmaDirectTransport::GetRmtBuffer() const
{
    HCCL_INFO("[%s] start", __func__);
    if (rmtBufferVec.size() != RMT_BUFFER_VEC_SIZE) {
        THROW<InternalException>(
            StringFormat("[%s] rmtBufferVec is not [%u], size[%u]", __func__,  rmtBufferVec.size(), RMT_BUFFER_VEC_SIZE));
    }
    auto rmtBuf = rmtBufferVec[RMT_BUFFER_INDEX].get();
    CHECK_NULLPTR(rmtBuf, "[UrmaDirectTransport::GetRmtBuffer] rmtBuf is nullptr!");
    return rmtBuf;
}

std::string UrmaDirectTransport::Describe() const
{
    string msg = StringFormat("UbMemTransport=[commonLocRes=%s, urmaStatus=%s, ",
                            commonLocRes.Describe().c_str(), urmaStatus.Describe().c_str());
    msg += StringFormat("exchangeDataSize=%u, ", exchangeDataSize);
    return msg;
}

HcclAiRMAWQ UrmaDirectTransport::GetAiRMAWQ()
{
    if (baseStatus != TransportStatus::READY) {
        MACRO_THROW(InternalException, StringFormat(
            "[UrmaDirectTransport::%s]transport status is not ready, please check", __func__));
    }

    HcclAiRMAWQ wq = {0};
    wq.wqeSize = WQE_SIZE;

    size_t connNum = commonLocRes.connVec.size();
    if (connNum != CONN_NUM) {
        THROW<InternalException>("[UrmaDirectTransport::%s] connNum[%llu] is not [%llu]",
            __func__, connNum, CONN_NUM);
    }
    auto conn = reinterpret_cast<DevUbCtpConnection *>(commonLocRes.connVec[0]);
    CHECK_NULLPTR(conn, StringFormat("[UrmaDirectTransport::%s] failed, connection pointer is nullptr", __func__));
    conn->SetWqInfo(wq);

    for (auto &it : commonLocRes.bufferVec) {
        if (it != nullptr) {
            LocalUbRmaBuffer* localBuffer = dynamic_cast<LocalUbRmaBuffer*>(it);
            CHECK_NULLPTR(localBuffer,
                StringFormat("[UrmaDirectTransport::%s] failed, localBuffer pointer is nullptr", __func__));
            HCCL_INFO("get local buffer, %s", localBuffer->Describe().c_str());
            wq.localTokenId = localBuffer->GetTokenId();
        }
    }

    for (auto &it : rmtBufferVec) {
        if (it != nullptr) {
            HCCL_INFO("get remote buffer, %s", it->Describe().c_str());
            wq.rmtObjId = it->GetTokenId();
            wq.rmtTokenValue = it->GetTokenValue();
        }
    }
    
    return wq;
}

HcclAiRMACQ UrmaDirectTransport::GetAiRMACQ()
{
    if (baseStatus != TransportStatus::READY) {
        MACRO_THROW(InternalException, StringFormat(
            "[UrmaDirectTransport::%s]transport status is not ready, please check", __func__));
    }
    size_t connNum = commonLocRes.connVec.size();
    if (connNum != CONN_NUM) {
        THROW<InternalException>("[UrmaDirectTransport::%s] connNum[%llu] is not [%llu]",
            __func__, connNum, CONN_NUM);
    }
    auto conn = reinterpret_cast<DevUbCtpConnection *>(commonLocRes.connVec[0]);
    CHECK_NULLPTR(conn, StringFormat("[UrmaDirectTransport::%s] failed, connection pointer is nullptr", __func__));

    HcclAiRMACQ cq = {0};
    conn->SetCqInfo(cq);
    return cq;
}

HcclResult UrmaDirectTransport::SendExchangeData()
{
    bufferNum = commonLocRes.bufferVec.size(); // 需要交换的buffer数量
    connNum = commonLocRes.connVec.size();

    HCCL_INFO("bufferNum=%u, connNum=%u", bufferNum, connNum);

    BinaryStream binaryStream;
    HandshakeMsgPack(binaryStream);
    BufferVecPack(binaryStream);
    ConnVecPack(binaryStream);

    binaryStream.Dump(sendData);
    socket->SendAsync(reinterpret_cast<u8 *>(sendData.data()), sendData.size());
    exchangeDataSize = sendData.size();

    HCCL_INFO("send data %s, size=%llu", GetLinkDescInfo().c_str(), exchangeDataSize);
    return HCCL_SUCCESS;
}

void UrmaDirectTransport::BufferVecPack(BinaryStream &binaryStream)
{
    binaryStream << bufferNum;
    HCCL_INFO("start pack %s bufferVec", transportType.Describe().c_str());
    u32 pos = 0;
    for (auto &it : commonLocRes.bufferVec) {
        binaryStream << pos;
        if (it != nullptr) { // 非空的buffer，从buffer中获取 dto
            std::unique_ptr<Serializable> dto = it->GetExchangeDto();
            dto->Serialize(binaryStream);
            HCCL_INFO("pack buffer pos=%u dto %s", pos, dto->Describe().c_str());
        } else { // 空的buffer，dto所有字段为0(size=0)
            ExchangeUbBufferDto exchangeDto;
            exchangeDto.Serialize(binaryStream);
            HCCL_INFO("pack buffer pos=%u, dto is null %s", pos, exchangeDto.Describe().c_str());
        }
        pos++;
    }
}

bool UrmaDirectTransport::IsResReady()
{
    for (auto &it : commonLocRes.connVec) {
        CHECK_NULLPTR(it,
            StringFormat("[UrmaDirectTransport::%s] failed, connection pointer is nullptr", __func__));

        RmaConnType connType = it->GetRmaConnType();
        if (connType != RmaConnType::UB) {
            THROW<InternalException>("[UrmaDirectTransport::%s] connection type[%s] is not ub",
                __func__, connType.Describe().c_str());
        }

        auto status = it->GetStatus();
        if (status != RmaConnStatus::EXCHANGEABLE &&
            status != RmaConnStatus::READY) {
            return false;
        }
    }

    HCCL_INFO("[UrmaDirectTransport::IsResReady] all resources ready.");
    return true;
}

HcclResult UrmaDirectTransport::RecvExchangeData()
{
    recvData.resize(exchangeDataSize);
    socket->RecvAsync(reinterpret_cast<u8 *>(recvData.data()), recvData.size());

    HCCL_INFO("recv data %s, size=%llu", GetLinkDescInfo().c_str(), recvData.size());
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::ConnVecUnpackProc(BinaryStream &binaryStream, bool &needSendFinish)
{
    u32 rmtConnNum;
    binaryStream >> rmtConnNum;
    HCCL_INFO("start unpack conn %s connNum=%u, rmtConnNum=%u", GetLinkDescInfo().c_str(), connNum, rmtConnNum);
    if (connNum != rmtConnNum) {
        HCCL_ERROR("[UrmaDirectTransport::ConnVecUnpackProc] connNum=%u is not equal to rmtConnNum=%u",
                   connNum, rmtConnNum);
        return HCCL_E_PARA;
    }

    needSendFinish = false; // 不需要发送 finish
    for (u32 i = 0; i < rmtConnNum; i++) {
        u32 pos;
        binaryStream >> pos;
        ExchangeUbConnDto rmtDto;
        rmtDto.Deserialize(binaryStream);
        HCCL_INFO("unpack connection pos=%u dto %s", pos, rmtDto.Describe().c_str());
        if (commonLocRes.connVec[i]->GetStatus() != RmaConnStatus::READY) {
            HCCL_INFO("parse and import pos=%u, rmt dto to connection[%s]", pos,
                    commonLocRes.connVec[i]->Describe().c_str());
            commonLocRes.connVec[i]->ParseRmtExchangeDto(rmtDto);
            commonLocRes.connVec[i]->ImportRmtDto();
            needSendFinish = true; // connection 建链，需要发送finish
        }
    }
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::RmtBufferVecUnpackProc(u32 locNum, BinaryStream &binaryStream, RemoteBufferVec &bufferVec)
{
    u32 rmtNum;
    binaryStream >> rmtNum;

    HCCL_INFO("unpack BUFFER %s, locNum=%u, rmtNum=%u", GetLinkDescInfo().c_str(), locNum, rmtNum);
    if (rmtNum != locNum) {
        HCCL_ERROR("[UrmaDirectTransport::RmtBufferVecUnpackProc] BUFFER, locNum=%u is not equal to rmtNum=%u",
                   locNum, rmtNum);
        return HCCL_E_PARA;
    }

    for (u32 i = 0; i < rmtNum; i++) {
        u32 pos;
        binaryStream >> pos;
        ExchangeUbBufferDto dto;
        dto.Deserialize(binaryStream);
        if (bufferVec.size() > pos) {
            // 对于之前已经加过的资源，无需追加
            continue;
        }

        HCCL_INFO("unpack BUFFER pos=%u, dto %s", pos, dto.Describe().c_str());
        if (dto.size == 0) { // size为0，则为 remote 空buffer
            HCCL_INFO("unpack nullptr, pos=%u", pos);
            bufferVec.push_back(nullptr);
            rmtRmaBufferVec.push_back(nullptr);
        } else { // size非0，则构造一个remote buffer
            bufferVec.push_back(make_unique<RemoteUbRmaBuffer>(rdmaHandle, dto));
            rmtRmaBufferVec.push_back(bufferVec.back().get());
            HCCL_INFO("unpack buffer pos=%u, rmtRmaBuffer=%s", pos, bufferVec.back()->Describe().c_str());
        }
    }
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::RecvDataProcess(bool &needSendFinish)
{
    HCCL_INFO("RecvDataProcess: link=%s, size=%llu, exchangeDataSize=%u", GetLinkDescInfo().c_str(), recvData.size(),
            exchangeDataSize);
    BinaryStream binaryStream(recvData);
    HcclResult ret = HandshakeMsgUnpack(binaryStream);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[UrmaDirectTransport::RecvDataProcess] HandshakeMsgUnpack failed, ret=%d", ret);
        return ret;
    }
    ret = RmtBufferVecUnpackProc(bufferNum, binaryStream, rmtBufferVec);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[UrmaDirectTransport::RecvDataProcess] RmtBufferVecUnpackProc failed, ret=%d", ret);
        return ret;
    }
    ret = ConnVecUnpackProc(binaryStream, needSendFinish);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[UrmaDirectTransport::RecvDataProcess] ConnVecUnpackProc failed, ret=%d", ret);
        return ret;
    }
    return HCCL_SUCCESS;
}

bool UrmaDirectTransport::IsConnsReady()
{
    for (u32 i = 0; i < connNum; i++) {
        if (commonLocRes.connVec[i]->GetStatus() != RmaConnStatus::READY) {
            return false;
        }
    }
    HCCL_INFO("conns are ready.");
    return true;
}

HcclResult UrmaDirectTransport::SendFinish()
{
    HCCL_INFO("start send Finish Msg %s [%s]", GetLinkDescInfo().c_str(), FINISH_MSG);
    sendFinishMsg = std::vector<char>(FINISH_MSG, FINISH_MSG + FINISH_MSG_SIZE);
    socket->SendAsync(reinterpret_cast<u8 *>(sendFinishMsg.data()), FINISH_MSG_SIZE);
    HCCL_INFO("end send Finish Msg %s [%s]", GetLinkDescInfo().c_str(), FINISH_MSG);
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::RecvFinish()
{
    recvFinishMsg.resize(FINISH_MSG_SIZE);
    HCCL_INFO("start recv Finish Msg %s [%s]", GetLinkDescInfo().c_str(), FINISH_MSG);
    socket->RecvAsync(reinterpret_cast<u8 *>(recvFinishMsg.data()), FINISH_MSG_SIZE);
    HCCL_INFO("end recv Finish Msg %s [%s]", GetLinkDescInfo().c_str(), FINISH_MSG);
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::StatusMachine()
{
    TRY_CATCH_RETURN(
        if (socket == nullptr) {
            HCCL_ERROR("[UrmaDirectTransport][StatusMachine]socket is nullptr, please check");
            return HcclResult::HCCL_E_INTERNAL;
        }
        SocketStatus socketStatus = isHost_ ? socket->GetStatus() : socket->GetAsyncStatus();
        if (socketStatus == Hccl::SocketStatus::INIT || socketStatus == Hccl::SocketStatus::TIMEOUT) {
            HCCL_ERROR("[UrmaDirectTransport][StatusMachine]socket timeout or no link, please check");
            return HcclResult::HCCL_E_INTERNAL;
        }

        if (socketStatus != Hccl::SocketStatus::OK) {
            return HcclResult::HCCL_SUCCESS; // 操作成功，保持当前状态
        }
        switch (urmaStatus) {
            case UrmaStatus::INIT:
                CHK_RET(HandleInitStatus());
                break;
            case UrmaStatus::SOCKET_OK:
                CHK_RET(HandleSocketOkStatus());
                break;
            case UrmaStatus::SEND_DATA:
                CHK_RET(HandleSendDataStatus());
                break;
            case UrmaStatus::RECV_DATA:
                CHK_RET(HandleRecvDataStatus());
                break;
            case UrmaStatus::PROCESS_DATA:
                CHK_RET(HandleProcessDataStatus());
                break;
            case UrmaStatus::CONN_OK:
                CHK_RET(HandleConnOkStatus());
                break;
            case UrmaStatus::SEND_FIN:
                CHK_RET(HandleSendFinStatus());
                break;
            default:
                break;
        }
    );
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::HandleInitStatus()
{
    urmaStatus = UrmaStatus::SOCKET_OK;
    baseStatus = TransportStatus::SOCKET_OK;
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::HandleSocketOkStatus()
{
    if (IsResReady()) {
        urmaStatus = UrmaStatus::SEND_DATA;
        CHK_RET(SendExchangeData());
    }
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::HandleSendDataStatus()
{
    CHK_RET(RecvExchangeData());
    urmaStatus = UrmaStatus::RECV_DATA;
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::HandleRecvDataStatus()
{
    bool needSendFinish = false;
    CHK_RET(RecvDataProcess(needSendFinish));
    if (needSendFinish) { // 收消息中，如果设置到connection的建链，则需要发送 finish
        urmaStatus = UrmaStatus::PROCESS_DATA;
    } else { // 不需要发送finish，则将transport状态调整为 ready
        urmaStatus = UrmaStatus::RECV_FIN;
        SetBaseStatusReady();
    }
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::HandleProcessDataStatus()
{
    if (IsConnsReady()) {
        urmaStatus = UrmaStatus::CONN_OK;
        CHK_RET(SendFinish());
    }
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::HandleConnOkStatus()
{
    CHK_RET(RecvFinish());
    urmaStatus = UrmaStatus::SEND_FIN;
    return HCCL_SUCCESS;
}

HcclResult UrmaDirectTransport::HandleSendFinStatus()
{
    urmaStatus = UrmaStatus::RECV_FIN;
    SetBaseStatusReady();
    return HCCL_SUCCESS;
}

TransportStatus UrmaDirectTransport::GetStatus()
{
    if (baseStatus == TransportStatus::READY
        || baseStatus == TransportStatus::CONNECT_FAILED
        || baseStatus == TransportStatus::SOCKET_TIMEOUT) {
        return baseStatus;
    }

    HcclResult ret = StatusMachine();
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("[UrmaDirectTransport::GetStatus] StatusMachine failed, ret=%d", ret);
        baseStatus = TransportStatus::CONNECT_FAILED;
    }
    return baseStatus;
}

} // namespace Hccl