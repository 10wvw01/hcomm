/**
* Copyright (c) 2026 Huawei Technologies Co., Ltd.
* This program is free software, you can redistribute it and/or modify it under the terms and conditions of
* CANN Open Software License Agreement Version 2.0 (the "License").
* Please refer to the License for details. You may not use this file except in compliance with the License.
* THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
* INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
* See LICENSE in the root of the software repository for the full text of the License.
*/
#include "aiv_urma_transport.h"
#include "serializable.h"
#include "exchange_ub_buffer_dto.h"
#include "exchange_ub_conn_dto.h"
#include "local_ub_rma_buffer.h"
#include "sal.h"
#include "orion_adapter_hccp.h"
#include "coll_operator_check.h"

namespace Hccl {
constexpr uint32_t FINISH_MSG_SIZE = 128;
constexpr char_t FINISH_MSG[FINISH_MSG_SIZE] = "Ub Comm Pipe ready!";
constexpr uint32_t WQE_SIZE = 64;
constexpr uint32_t QUEUE_INDEX_MEM_UNIT_SIZE = sizeof(void *);

AivUrmaTransport::AivUrmaTransport(BaseMemTransport::CommonLocRes &commonLocRes, BaseMemTransport::Attribution &attr,
    const LinkData &linkData, const Socket &socket, RdmaHandle rdmaHandle)
    : commonLocRes_(commonLocRes),
      attr_(attr),
      linkData_(linkData),
      socket_(const_cast<Socket *>(&socket)),
      transportType_(TransportType::UB),
      rdmaHandle_(rdmaHandle)
{
    CheckCommonLocRes(commonLocRes);
}

std::string AivUrmaTransport::GetLinkDescInfo()
{
    return StringFormat("rank[%u], rmtRank[%u] linkData=%s, type=%s", linkData_.GetLocalRankId(),
        linkData_.GetRemoteRankId(), linkData_.Describe().c_str(), transportType_.Describe().c_str());
}

void AivUrmaTransport::CheckLocBuffer(BaseMemTransport::CommonLocRes &res)
{
    HCCL_INFO("%s buffer check start, bufferNum=%u", GetLinkDescInfo().c_str(), res.bufferVec.size());
    uint32_t bufIndex = 0;
    for (auto &it : res.bufferVec) {
        if (it == nullptr) {
            HCCL_INFO("bufIndex=%u is nullptr", bufIndex);
        } else {
            HCCL_INFO("bufIndex=%u, buf=%s", bufIndex, it->Describe().c_str());
        }
        bufIndex++;
    }

    HCCL_INFO("%s buffer check ok, bufferNum=%u", GetLinkDescInfo().c_str(), res.bufferVec.size());
}

void AivUrmaTransport::CheckLocConn(BaseMemTransport::CommonLocRes &res)
{
    connNum_ = res.connVec.size();

    HCCL_INFO("%s connection check start, connNum=%u", GetLinkDescInfo().c_str(), connNum_);
    for (auto &it : res.connVec) {
        if (it == nullptr) {
            string msg = StringFormat("%s conn is nullptr", GetLinkDescInfo().c_str());
            MACRO_THROW(InvalidParamsException, msg);
        }
        HCCL_INFO("conn=%s", it->Describe().c_str());
    }
    HCCL_INFO("%s connection check ok, connNum=%u", GetLinkDescInfo().c_str(), connNum_);
}

void AivUrmaTransport::CheckCommonLocRes(BaseMemTransport::CommonLocRes &res)
{
    CheckLocBuffer(res);
    CheckLocConn(res);
}

std::string AivUrmaTransport::Describe() const
{
    string msg = StringFormat("UbMemTransport=[commonLocRes=%s, urmaStatus=%s, ",
                            commonLocRes_.Describe().c_str(), urmaStatus_.Describe().c_str());
    msg += StringFormat("exchangeDataSize=%u, ", exchangeDataSize_);
    return msg;
}

void AivUrmaTransport::EnsureQueueIndexDeviceMem()
{
    if (connNum_ == 0) {
        return;
    }
    if (sqPiMem_ && sqCiMem_ && cqPiMem_ && cqCiMem_) {
        return;
    }

    const size_t memSize = static_cast<size_t>(connNum_) * QUEUE_INDEX_MEM_UNIT_SIZE;
    sqPiMem_ = hccl::DeviceMem::alloc(memSize);
    sqCiMem_ = hccl::DeviceMem::alloc(memSize);
    cqPiMem_ = hccl::DeviceMem::alloc(memSize);
    cqCiMem_ = hccl::DeviceMem::alloc(memSize);
    if (!sqPiMem_ || !sqCiMem_ || !cqPiMem_ || !cqCiMem_) {
        MACRO_THROW(InternalException,
            StringFormat("[AivUrmaTransport::%s] DeviceMem::alloc for queue index mem failed, connNum[%u], size[%zu]",
                __func__, connNum_, memSize));
    }
}

void AivUrmaTransport::SetQueueIndexDeviceMem(void *sqPiMem, void *sqCiMem, void *cqPiMem, void *cqCiMem,
    size_t memSize)
{
    sqPiMem_ = hccl::DeviceMem::create(sqPiMem, memSize);
    sqCiMem_ = hccl::DeviceMem::create(sqCiMem, memSize);
    cqPiMem_ = hccl::DeviceMem::create(cqPiMem, memSize);
    cqCiMem_ = hccl::DeviceMem::create(cqCiMem, memSize);
}

void AivUrmaTransport::GetSqContext()
{
    if (transportStatus_ != TransportStatus::READY) {
        MACRO_THROW(InternalException,
            StringFormat("[AivUrmaTransport::%s]transport status is not ready, please check", __func__));
    }
    EnsureQueueIndexDeviceMem();

    sqContextVec_.clear();
    sqContextVec_.resize(connNum_);

    for (uint32_t i = 0; i < connNum_; ++i) {
        auto conn = dynamic_cast<DevUbConnection *>(commonLocRes_.connVec[i]);
        CHECK_NULLPTR(conn, StringFormat("[AivUrmaTransport::%s] failed, connection pointer is nullptr", __func__));
        SqContext sqContext{};
        sqContext.type = SQ_CONTEXT_TYPE_UB_JFS;
        sqContext.contextInfo.ubJfs.wqeSize = WQE_SIZE;
        conn->SetSqContextInfo(sqContext);
        sqContext.contextInfo.ubJfs.headAddr =
            reinterpret_cast<uint64_t>(sqPiMem_.ptr()) + static_cast<uint64_t>(i) * QUEUE_INDEX_MEM_UNIT_SIZE;
        sqContext.contextInfo.ubJfs.tailAddr =
            reinterpret_cast<uint64_t>(sqCiMem_.ptr()) + static_cast<uint64_t>(i) * QUEUE_INDEX_MEM_UNIT_SIZE;
        sqContextVec_[i] = sqContext;
    }
}

void AivUrmaTransport::GetCqContext()
{
    if (transportStatus_ != TransportStatus::READY) {
        MACRO_THROW(InternalException,
            StringFormat("[AivUrmaTransport::%s]transport status is not ready, please check", __func__));
    }
    EnsureQueueIndexDeviceMem();

    cqContextVec_.clear();
    cqContextVec_.resize(connNum_);

    for (uint32_t i = 0; i < connNum_; ++i) {
        auto conn = dynamic_cast<DevUbConnection *>(commonLocRes_.connVec[i]);
        CHECK_NULLPTR(conn, StringFormat("[AivUrmaTransport::%s] failed, connection pointer is nullptr", __func__));
        CqContext cqContext{};
        cqContext.type = CQ_CONTEXT_TYPE_UB_JFC;
        conn->SetCqContextInfo(cqContext);
        cqContext.contextInfo.ubJfc.headAddr =
            reinterpret_cast<uint64_t>(cqPiMem_.ptr()) + static_cast<uint64_t>(i) * QUEUE_INDEX_MEM_UNIT_SIZE;
        cqContext.contextInfo.ubJfc.tailAddr =
            reinterpret_cast<uint64_t>(cqCiMem_.ptr()) + static_cast<uint64_t>(i) * QUEUE_INDEX_MEM_UNIT_SIZE;
        cqContextVec_[i] = cqContext;
    }
}

void AivUrmaTransport::PrepareHostChannelEntity(ChannelEntity *channelEntitiesHost)
{
    CHECK_NULLPTR(channelEntitiesHost,
        StringFormat("[AivUrmaTransport::%s]channelEntitiesHost is nullptr", __func__));
    GetProtectionInfo();

    channelEntitiesHost->localBufferNum = localBufferInfo_.size();
    channelEntitiesHost->localBufferAddr = localBufferInfo_.data();
    channelEntitiesHost->remoteBufferNum = remoteBufferInfo_.size();
    channelEntitiesHost->remoteBufferAddr = remoteBufferInfo_.data();
    channelEntitiesHost->sqNum = connNum_;
    channelEntitiesHost->cqNum = connNum_;
}

void AivUrmaTransport::GetProtectionInfo()
{
    if (transportStatus_ != TransportStatus::READY) {
        MACRO_THROW(InternalException,
            StringFormat("[AivUrmaTransport::%s]transport status is not ready, please check", __func__));
    }

    size_t localBufSize = commonLocRes_.bufferVec.size();
    localBufferInfo_.clear();
    localBufferInfo_.resize(localBufSize);
    for (size_t i = 0; i < localBufSize; ++i) {
        auto& it = commonLocRes_.bufferVec[i];
        if (it != nullptr) {
            LocalUbRmaBuffer *localBuffer = dynamic_cast<LocalUbRmaBuffer *>(it);
            CHECK_NULLPTR(
                localBuffer, StringFormat("[AivUrmaTransport::%s] failed, localBuffer pointer is nullptr", __func__));
            HCCL_INFO("get local buffer, %s", localBuffer->Describe().c_str());
            localBufferInfo_[i].type = REGED_BUFFER_RMA;
            localBufferInfo_[i].bufferInfo.rma.addr = it->GetAddr();
            localBufferInfo_[i].bufferInfo.rma.size = it->GetSize();
            localBufferInfo_[i].bufferInfo.rma.protectionInfo.type = PROTECTION_TYPE_UB;
            localBufferInfo_[i].bufferInfo.rma.protectionInfo.memInfo.ub.tokenId = localBuffer->GetTokenId();
            localBufferInfo_[i].bufferInfo.rma.protectionInfo.memInfo.ub.tokenValue = localBuffer->GetTokenValue();
        }
    }

    size_t remoteBufSize = rmtBufferVec_.size();
    remoteBufferInfo_.clear();
    remoteBufferInfo_.resize(remoteBufSize);
    for (size_t i = 0; i < remoteBufSize; ++i) {
        auto& it = rmtBufferVec_[i];
        if (it != nullptr) {
            HCCL_INFO("get remote buffer, %s", it->Describe().c_str());
            remoteBufferInfo_[i].type = REGED_BUFFER_RMA;
            remoteBufferInfo_[i].bufferInfo.rma.addr = it->GetAddr();
            remoteBufferInfo_[i].bufferInfo.rma.size = it->GetSize();
            remoteBufferInfo_[i].bufferInfo.rma.protectionInfo.type = PROTECTION_TYPE_UB;
            remoteBufferInfo_[i].bufferInfo.rma.protectionInfo.memInfo.ub.tokenId = it->GetTokenId();
            remoteBufferInfo_[i].bufferInfo.rma.protectionInfo.memInfo.ub.tokenValue = it->GetTokenValue();
        }
    }
}

void AivUrmaTransport::HandshakeMsgPack(BinaryStream &binaryStream)
{
    HCCL_INFO("[AivUrmaTransport::%s] start pack %s handshakeMsg, size=%u, accelerator=%s", 
        __func__, transportType_.Describe().c_str(), attr_.handshakeMsg.size(), attr_.opAcceState.Describe().c_str());
    binaryStream << static_cast<uint32_t>(attr_.opAcceState);
    binaryStream << attr_.handshakeMsg;
}

HcclResult AivUrmaTransport::HandshakeMsgUnpack(BinaryStream &binaryStream)
{
    uint32_t rmtAccelerator{0};
    binaryStream >> rmtAccelerator;
    rmtOpAcceState_ = static_cast<AcceleratorState::Value>(rmtAccelerator);
    HCCL_INFO("[AivUrmaTransport::%s] locOpAccelerator[%s], rmtOpAccelerator[%s]", 
        __func__, attr_.opAcceState.Describe().c_str(), rmtOpAcceState_.Describe().c_str());
    if (rmtOpAcceState_ != attr_.opAcceState) {
        HCCL_ERROR("[AivUrmaTransport::HandshakeMsgUnpack] Accelerator information check fail. "
                    "locOpAccelerator[%s], rmtOpAccelerator[%s]",
                    attr_.opAcceState.Describe().c_str(), rmtOpAcceState_.Describe().c_str());
        return HCCL_E_INTERNAL;
    }

    rmtHandshakeMsg_.clear();
    binaryStream >> rmtHandshakeMsg_;
    if (attr_.handshakeMsg.size() != rmtHandshakeMsg_.size()) {
        HCCL_ERROR("handshakeMsg size=%u is not equal to rmt=%u",
                    attr_.handshakeMsg.size(), rmtHandshakeMsg_.size());
        return HCCL_E_INTERNAL;
    }

    //单边通信情况下，handshakeMsg的size为0
    if (attr_.handshakeMsg.size() == 0) {
        return HCCL_SUCCESS;
    }
    auto localCollOperator = CollOperator::GetPackedData(attr_.handshakeMsg);
    auto remoteCollOperator = CollOperator::GetPackedData(rmtHandshakeMsg_);
    CHK_RET(CheckCollOperator(localCollOperator, remoteCollOperator)); // 两端算子参数一致性校验
    return HCCL_SUCCESS;
}

void AivUrmaTransport::BufferVecPack(BinaryStream &binaryStream)
{
    binaryStream << static_cast<u32>(commonLocRes_.bufferVec.size());
    HCCL_INFO("start pack %s bufferVec", transportType_.Describe().c_str());
    uint32_t pos = 0;
    for (auto &it : commonLocRes_.bufferVec) {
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

void AivUrmaTransport::ConnVecPack(BinaryStream &binaryStream)
{
    binaryStream << connNum_;
    HCCL_INFO("start pack %s connVec", transportType_.Describe().c_str());
    uint32_t pos = 0;
    for (auto &it : commonLocRes_.connVec) {
        binaryStream << pos;
        std::unique_ptr<Serializable> dto = it->GetExchangeDto();
        dto->Serialize(binaryStream);
        HCCL_INFO("pack connection pos=%u, dto %s", pos, dto->Describe().c_str());
        pos++;
    }
}

void AivUrmaTransport::SendExchangeData()
{
    HCCL_INFO("bufferNum=%u, connNum=%u notifyNum=%u", commonLocRes_.bufferVec.size(), connNum_,
        commonLocRes_.notifyVec.size());

    BinaryStream binaryStream;
    HandshakeMsgPack(binaryStream);
    BufferVecPack(binaryStream);
    ConnVecPack(binaryStream);

    binaryStream.Dump(sendData_);
    socket_->SendAsync(reinterpret_cast<u8 *>(sendData_.data()), sendData_.size());
    exchangeDataSize_ = sendData_.size();

    HCCL_INFO("send data %s, size=%llu", GetLinkDescInfo().c_str(), exchangeDataSize_);
}

bool AivUrmaTransport::IsResReady()
{
    for (auto &it : commonLocRes_.connVec) {
        if (it == nullptr) {
            HCCL_ERROR("[AivUrmaTransport::%s] failed, connection pointer is nullptr", __func__);
            return false;
        }

        RmaConnType connType = it->GetRmaConnType();
        if (connType != RmaConnType::UB) {
            HCCL_ERROR("[AivUrmaTransport::%s] connection type[%s] is not ub",
                __func__, connType.Describe().c_str());
            return false;
        }

        auto status = it->GetStatus();
        if (status != RmaConnStatus::EXCHANGEABLE &&
            status != RmaConnStatus::READY) {
            return false;
        }
    }

    HCCL_INFO("[AivUrmaTransport::IsResReady] all resources ready.");
    return true;
}

void AivUrmaTransport::RecvExchangeData()
{
    recvData_.resize(exchangeDataSize_);
    socket_->RecvAsync(reinterpret_cast<u8 *>(recvData_.data()), recvData_.size());

    HCCL_INFO("recv data %s, size=%llu", GetLinkDescInfo().c_str(), recvData_.size());
}

HcclResult AivUrmaTransport::ConnVecUnpackProc(BinaryStream &binaryStream, bool &needFinish)
{
    needFinish = false;
    uint32_t rmtConnNum;
    binaryStream >> rmtConnNum;
    HCCL_INFO("start unpack conn %s connNum=%u, rmtConnNum=%u", GetLinkDescInfo().c_str(), connNum_, rmtConnNum);
    if (connNum_ != rmtConnNum) {
        HCCL_ERROR("connNum=%u is not equal to rmtConnNum=%u", connNum_, rmtConnNum);
        return HCCL_E_INTERNAL;
    }

    for (uint32_t i = 0; i < rmtConnNum; i++) {
        uint32_t pos;
        binaryStream >> pos;
        ExchangeUbConnDto rmtDto;
        rmtDto.Deserialize(binaryStream);
        HCCL_INFO("unpack connection pos=%u dto %s", pos, rmtDto.Describe().c_str());
        if (commonLocRes_.connVec[i]->GetStatus() != RmaConnStatus::READY) {
            HCCL_INFO("parse and import pos=%u, rmt dto to connection[%s]", pos,
                    commonLocRes_.connVec[i]->Describe().c_str());
            commonLocRes_.connVec[i]->ParseRmtExchangeDto(rmtDto);
            commonLocRes_.connVec[i]->ImportRmtDto();
            needFinish = true;
        }
    }
    return HCCL_SUCCESS;
}

HcclResult AivUrmaTransport::RmtBufferVecUnpackProc(uint32_t locNum, BinaryStream &binaryStream, RemoteBufferVec &bufferVec)
{
    uint32_t rmtNum;
    binaryStream >> rmtNum;

    HCCL_INFO("unpack BUFFER %s, locNum=%u, rmtNum=%u", GetLinkDescInfo().c_str(), locNum, rmtNum);
    if (rmtNum != locNum) {
        HCCL_ERROR("BUFFER, locNum=%u is not equal to rmtNum=%u", locNum, rmtNum);
        return HCCL_E_INTERNAL;
    }

    for (uint32_t i = 0; i < rmtNum; i++) {
        uint32_t pos;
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
        } else { // size非0，则构造一个remote buffer
            bufferVec.push_back(make_unique<RemoteUbRmaBuffer>(rdmaHandle_, dto));
            HCCL_INFO("unpack buffer pos=%u, rmtRmaBuffer=%s", pos, bufferVec.back()->Describe().c_str());
        }
    }
    return HCCL_SUCCESS;
}

HcclResult AivUrmaTransport::RecvDataProcess(bool &needFinish)
{
    HCCL_INFO("RecvDataProcess: link=%s, size=%llu, exchangeDataSize=%u", GetLinkDescInfo().c_str(), recvData_.size(),
            exchangeDataSize_);
    BinaryStream binaryStream(recvData_);
    CHK_RET(HandshakeMsgUnpack(binaryStream));
    CHK_RET(RmtBufferVecUnpackProc(commonLocRes_.bufferVec.size(), binaryStream, rmtBufferVec_));
    CHK_RET(ConnVecUnpackProc(binaryStream, needFinish));
    return HCCL_SUCCESS;
}

bool AivUrmaTransport::IsConnsReady()
{
    for (uint32_t i = 0; i < connNum_; i++) {
        if (commonLocRes_.connVec[i]->GetStatus() != RmaConnStatus::READY) {
            return false;
        }
    }
    HCCL_INFO("conns are ready.");
    return true;
}

void AivUrmaTransport::SendFinish()
{
    HCCL_INFO("start send Finish Msg %s [%s]", GetLinkDescInfo().c_str(), FINISH_MSG);
    sendFinishMsg_ = std::vector<char>(FINISH_MSG, FINISH_MSG + FINISH_MSG_SIZE);
    socket_->SendAsync(reinterpret_cast<u8 *>(sendFinishMsg_.data()), FINISH_MSG_SIZE);
    HCCL_INFO("end send Finish Msg %s [%s]", GetLinkDescInfo().c_str(), FINISH_MSG);
}

void AivUrmaTransport::RecvFinish()
{
    recvFinishMsg_.resize(FINISH_MSG_SIZE);
    HCCL_INFO("start recv Finish Msg %s [%s]", GetLinkDescInfo().c_str(), FINISH_MSG);
    socket_->RecvAsync(reinterpret_cast<u8 *>(recvFinishMsg_.data()), FINISH_MSG_SIZE);
    HCCL_INFO("end recv Finish Msg %s [%s]", GetLinkDescInfo().c_str(), FINISH_MSG);
}

HcclResult AivUrmaTransport::IsSocketReady(bool &isReady)
{
    isReady = false;
    if (socket_ == nullptr) {
        HCCL_ERROR("%s socket is nullptr, please check", GetLinkDescInfo().c_str());
        return HCCL_E_INTERNAL;
    }

    SocketStatus socketStatus = socket_->GetAsyncStatus();
    if (socketStatus == SocketStatus::OK) {
        transportStatus_ = TransportStatus::SOCKET_OK;
        isReady = true;
    } else if (socketStatus == SocketStatus::TIMEOUT) {
        transportStatus_ = TransportStatus::SOCKET_TIMEOUT;
    }
    return HCCL_SUCCESS;
}

HcclResult AivUrmaTransport::GetRemoteMem(HcclMem **remoteMem, uint32_t *memNum, char **memTags)
{
    CHK_PRT_RET(!remoteMem, HCCL_ERROR("[GetRemoteMem] remoteMem is nullptr"), HCCL_E_PARA);
    CHK_PRT_RET(!memNum, HCCL_ERROR("[GetRemoteMem] memNum is nullptr"), HCCL_E_PARA);

    *remoteMem = nullptr;
    *memNum = 0;

    std::lock_guard<std::mutex> lock(remoteMemsMutex_);

    uint32_t totalCount = rmtBufferVec_.size();
    if (totalCount == 0) {
        HCCL_INFO("[GetRemoteMem] No remote memory regions available");
        return HCCL_SUCCESS;
    }
    // 释放之前的内存
    remoteMemsPtr_.reset();
    remoteMemsPtr_ = std::make_unique<HcclMem[]>(totalCount);
    CHK_PTR_NULL(remoteMemsPtr_);

    for (uint32_t i = 0; i < totalCount; i++) {
        auto &rmtRmaBuffer = rmtBufferVec_[i];
        remoteMemsPtr_[i].type = rmtRmaBuffer->GetMemType();
        remoteMemsPtr_[i].addr = reinterpret_cast<void *>(rmtRmaBuffer->GetAddr());
        remoteMemsPtr_[i].size = rmtRmaBuffer->GetSize();
        memTags[i] = const_cast<char *>(rmtRmaBuffer->GetMemTag().c_str());
        HCCL_INFO("[%s] addr[%p] size[%zu] rmtRmaBuffer[%p]", __func__,
            reinterpret_cast<void *>(rmtRmaBuffer->GetAddr()), rmtRmaBuffer->GetSize(), rmtRmaBuffer.get());
    }

    *memNum = totalCount;
    *remoteMem = remoteMemsPtr_.get();
    return HCCL_SUCCESS;
}

HcclResult AivUrmaTransport::GetUserRemoteMem(CommMem **remoteMem, char ***memTags, uint32_t *memNum)
{
    std::lock_guard<std::mutex> lock(remoteMemsMutex_);
    CHK_PRT_RET(remoteMem == nullptr, HCCL_ERROR("[AivUrmaTransport::%s] remoteMem is nullptr", __func__), HCCL_E_PTR);
    CHK_PRT_RET(memTags == nullptr, HCCL_ERROR("[AivUrmaTransport::%s] memTags is nullptr", __func__), HCCL_E_PTR);
    CHK_PRT_RET(memNum == nullptr, HCCL_ERROR("[AivUrmaTransport::%s] memNum is nullptr", __func__), HCCL_E_PTR);
    *remoteMem = nullptr;
    *memTags = nullptr;
    *memNum = 0;
 
    if (rmtBufferVec_.size() == 0) {
        HCCL_ERROR("[AivUrmaTransport::%s] bufferNum is 0.", __func__);
        return HCCL_E_PARA;
    }
 
    uint32_t userMemCount = static_cast<uint32_t>(rmtBufferVec_.size()) - 1;
 
    if (!cacheValid_) {
        remoteUserMems_.resize(userMemCount);
        tagCopies_.clear();
        tagCopies_.reserve(userMemCount);
        tagPointers_.clear();
        tagPointers_.reserve(userMemCount);
        for (uint32_t i = 0; i < userMemCount; ++i) {
            auto& rmtBuffer = rmtBufferVec_[i + 1];
            if (rmtBuffer == nullptr) {
                continue;
            }
            switch (rmtBuffer->GetMemType()) {
                case HCCL_MEM_TYPE_DEVICE:
                    remoteUserMems_[i].type = COMM_MEM_TYPE_DEVICE;
                    break;
                case HCCL_MEM_TYPE_HOST:
                    remoteUserMems_[i].type = COMM_MEM_TYPE_HOST;
                    break;
                default:
                    remoteUserMems_[i].type = COMM_MEM_TYPE_INVALID;
            }
            remoteUserMems_[i].addr = reinterpret_cast<void *>(rmtBuffer->GetAddr());
            remoteUserMems_[i].size = rmtBuffer->GetSize();
            std::string tagCopy = rmtBuffer->GetMemTag();
            tagCopies_.push_back(std::move(tagCopy));
            tagPointers_.push_back(const_cast<char*>(tagCopies_.back().c_str()));
        }
        cacheValid_ = true;
    }
 
    *remoteMem = remoteUserMems_.data();
    *memTags = tagPointers_.data();
    *memNum = userMemCount;
    return HCCL_SUCCESS;
}
 
HcclResult AivUrmaTransport::PrepareGetStatus(bool &isSocketReady)
{
    if (transportStatus_ == TransportStatus::READY) {
        isSocketReady = false;
        return HCCL_SUCCESS;
    } else if (transportStatus_ == TransportStatus::INIT) {
        urmaStatus_ = UrmaStatus::INIT;
    }

    return IsSocketReady(isSocketReady);
}

HcclResult AivUrmaTransport::ProcessUrmaStatus()
{
    switch (urmaStatus_) {
        case UrmaStatus::INIT:
            urmaStatus_ = UrmaStatus::SOCKET_OK;
            transportStatus_ = TransportStatus::SOCKET_OK;
            break;
        case UrmaStatus::SOCKET_OK:
            if (IsResReady()) {
                urmaStatus_ = UrmaStatus::SEND_DATA;
                SendExchangeData();
            }
            break;
        case UrmaStatus::SEND_DATA:
            RecvExchangeData();
            urmaStatus_ = UrmaStatus::RECV_DATA;
            break;
        case UrmaStatus::RECV_DATA:
        {
            bool needFinish = false;
            HcclResult ret = RecvDataProcess(needFinish);
            CHK_RET(ret);
            if (needFinish) {
                urmaStatus_ = UrmaStatus::PROCESS_DATA;
            } else {
                urmaStatus_ = UrmaStatus::RECV_FIN;
                transportStatus_ = TransportStatus::READY;
            }
            break;
        }
        case UrmaStatus::PROCESS_DATA:
            if (IsConnsReady()) {
                urmaStatus_ = UrmaStatus::CONN_OK;
                SendFinish();
            }
            break;
        case UrmaStatus::CONN_OK:
            RecvFinish();
            urmaStatus_ = UrmaStatus::SEND_FIN;
            break;
        case UrmaStatus::SEND_FIN:
            urmaStatus_ = UrmaStatus::RECV_FIN;
            transportStatus_ = TransportStatus::READY;
            break;
        default:
            break;
    }
    return HCCL_SUCCESS;
}

HcclResult AivUrmaTransport::GetStatus()
{
    bool isSocketReady = false;
    CHK_RET(PrepareGetStatus(isSocketReady));
    if (isSocketReady) {
        CHK_RET(ProcessUrmaStatus());
    }
    return HCCL_SUCCESS;
}

TransportStatus AivUrmaTransport::GetTransportStatus()
{
    return transportStatus_;
}

void AivUrmaTransport::GetHostChannelEntity(ChannelEntity *channelEntitiesHost)
{
    PrepareHostChannelEntity(channelEntitiesHost);
    GetSqContext();
    GetCqContext();
    channelEntitiesHost->sqNum = sqContextVec_.size();
    channelEntitiesHost->sqContextAddr = sqContextVec_.data();
    channelEntitiesHost->cqNum = cqContextVec_.size();
    channelEntitiesHost->cqContextAddr = cqContextVec_.data();

    HCCL_INFO("localBufferNum[%u] localBufferAddr[0x%x] remoteBufferNum[%u] remoteBufferAddr[0x%x] sqNum[%u] "
              "sqContextAddr[0x%x] cqNum[%u] cqContextAddr[0x%x]",
        channelEntitiesHost->localBufferNum, channelEntitiesHost->localBufferAddr, channelEntitiesHost->remoteBufferNum,
        channelEntitiesHost->remoteBufferAddr, channelEntitiesHost->sqNum, channelEntitiesHost->sqContextAddr,
        channelEntitiesHost->cqNum, channelEntitiesHost->cqContextAddr);
}

} // namespace Hccl
