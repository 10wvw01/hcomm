/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software; you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "aicpu_ts_ub_channel.h"
#include "endpoint.h"
#include "orion_adpt_utils.h"
#include "hcomm_c_adpt.h"
#include "exception_handler.h"
#include "user_remote_mem_getter.h"

// Orion
#include "adapter_rts_common.h"
#include "coll_alg_param.h"
#include "topo_common_types.h"
#include "virtual_topo.h"
#include "aicpu_res_package_helper.h"
#include "tp_manager.h"
#include "exchange_ub_buffer_dto.h"
#include "exchange_ub_conn_dto.h"
#include "user_remote_mem_getter.h"
#include "makebufs_helper.h"

namespace hcomm {

static HcclResult SetUbModuleDataName(Hccl::ModuleData &module, const std::string &name)
{
    int ret = strcpy_s(module.name, sizeof(module.name), name.c_str());
    if (ret != 0) {
        HCCL_ERROR("[SetModuleDataName] strcpy_s name %s failed", name.c_str());
        return HCCL_E_INTERNAL;
    }
    return HCCL_SUCCESS;
}

AicpuTsUbChannel::AicpuTsUbChannel(EndpointHandle endpointHandle, const HcommChannelDesc &channelDesc)
    : endpointHandle_(endpointHandle),
      channelDesc_(channelDesc)
{
}

AicpuTsUbChannel::~AicpuTsUbChannel()
{
    if (socket_ != nullptr) {
        SocketMgr::GetInstance(devicePhyId_).PutSocket(socketConfig_, socket_);
        socket_ = nullptr;
    }
}

HcclResult AicpuTsUbChannel::Makebufs(HcommMemHandle *memHandles, uint32_t memHandleNum,
    std::vector<std::shared_ptr<Hccl::Buffer>> &bufs)
{
    return MakebufsFromLocalRmaBuffer(memHandles, memHandleNum, bufs, GetModuleName());
}

HcclResult AicpuTsUbChannel::ParseInputParam()
{
    Endpoint* localEpPtr = reinterpret_cast<Endpoint*>(endpointHandle_);
    CHK_PTR_NULL(localEpPtr);
    localEp_ = localEpPtr->GetEndpointDesc();
    rdmaHandle_ = localEpPtr->GetRdmaHandle();

    HCCL_INFO("[%s][%s] localProtocol[%d]", GetModuleName(), __func__, localEp_.protocol);

    remoteEp_ = channelDesc_.remoteEndpoint;
    socket_ = reinterpret_cast<Hccl::Socket*>(channelDesc_.socket);
    notifyNum_ = channelDesc_.notifyNum;

    if (channelDesc_.exchangeAllMems) {
        HCCL_INFO("[%s][%s] exchangeAllMems == True. Get memHandles from endpoint.", GetModuleName(), __func__);
        std::shared_ptr<Hccl::LocalUbRmaBuffer> *memHandles = nullptr;
        uint32_t memHandleNum = 0;
        CHK_RET(static_cast<HcclResult>(HcommMemGetAllMemHandles(
            endpointHandle_, reinterpret_cast<void**>(&memHandles), &memHandleNum)));
        HCCL_INFO("[%s][%s] Got memHandleNum[%u].", GetModuleName(), __func__, memHandleNum);
        for (uint32_t i = 0; i < memHandleNum; ++i) {
            std::shared_ptr<Hccl::LocalUbRmaBuffer> &localUbRmaBuffer = memHandles[i];
            CHK_SMART_PTR_NULL(localUbRmaBuffer);
            auto buf = localUbRmaBuffer->GetBuf();
            CHK_PTR_NULL(buf);
            HCCL_INFO("[%s][%s] Got memHandle No.%u: addr[0x%llx], size[0x%llx], "
                "memType[%d], memTag[%s].",
                GetModuleName(), __func__, i, static_cast<unsigned long long>(localUbRmaBuffer->GetAddr()),
                static_cast<unsigned long long>(localUbRmaBuffer->GetSize()), static_cast<int>(buf->GetMemType()),
                buf->GetMemTag().c_str());
            bufs_.emplace_back(std::move(std::make_shared<Hccl::Buffer>(
                localUbRmaBuffer->GetAddr(), localUbRmaBuffer->GetSize(),
                buf->GetMemType(), buf->GetMemTag().c_str())
            ));
        }
    } else {
        HCCL_INFO("[%s][%s] exchangeAllMems == false. Get memHandles from channelDesc.", GetModuleName(), __func__);
        CHK_RET(Makebufs(channelDesc_.memHandles, channelDesc_.memHandleNum, bufs_));
    }

    return HCCL_SUCCESS;
}

HcclResult AicpuTsUbChannel::BuildConnection()
{
    Hccl::OpMode        opMode = Hccl::OpMode::OPBASE;
    bool                devUsed  = true;
    Hccl::LinkProtocol  protocol;
    CHK_RET(CommProtocolToLinkProtocol(localEp_.protocol, protocol));

    Hccl::IpAddress locIpv4Addr;
    Hccl::IpAddress rmtIpv4Addr;
    CHK_RET(CommAddrToIpAddress(localEp_.commAddr, locIpv4Addr));
    CHK_RET(CommAddrToIpAddress(remoteEp_.commAddr, rmtIpv4Addr));
    HCCL_INFO("[%s][%s] LinkProtocol[%s], locIpv4Addr[%s], rmtIpv4Addr[%s]",
        GetModuleName(), __func__, protocol.Describe().c_str(), locIpv4Addr.Describe().c_str(), rmtIpv4Addr.Describe().c_str());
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

void AicpuTsUbChannel::BuildConn()
{
    if (BuildConnection() != HCCL_SUCCESS) {
        HCCL_ERROR("[%s::%s] BuildConnection failed", GetModuleName(), __func__);
    }
}

HcclResult AicpuTsUbChannel::BuildNotify()
{
    localNotifies_.clear();
    commonRes_.notifyVec.clear();
    bool devUsed = true;
    for (uint32_t i = 0; i < notifyNum_; ++i) {
        std::unique_ptr<Hccl::UbLocalNotify> notifyPtr = nullptr;
        EXCEPTION_CATCH(
            notifyPtr = std::make_unique<Hccl::UbLocalNotify>(rdmaHandle_, devUsed),
            return HCCL_E_PTR
        );
        commonRes_.notifyVec.push_back(notifyPtr.get());
        localNotifies_.push_back(std::move(notifyPtr));
    }
    return HCCL_SUCCESS;
}

HcclResult AicpuTsUbChannel::FillTagVec(std::vector<Hccl::LocalRmaBuffer *> &bufferVec,
    std::vector<std::array<char, HCCL_RES_TAG_MAX_LEN>> &localUserMemTag)
{
    uint64_t bufferNum = bufferVec.size();
    if (bufferNum == 0) {
        HCCL_WARNING("[%s][FillTagVec] bufferNum is 0.", GetModuleName());
    }
    if (bufferNum > MAX_BUFFER_NUM) {
        HCCL_ERROR("[%s][FillTagVec] bufferNum[%u] exceeds limit[%u]", GetModuleName(), bufferNum, MAX_BUFFER_NUM);
        return HCCL_E_PARA;
    }
    HCCL_INFO("[%s][FillTagVec] bufferNum[%u]", GetModuleName(), bufferNum);
    localUserMemTag.clear();
    uint32_t index = 0;
    for (auto &localRmaBuffer : bufferVec) {
        std::array<char, HCCL_RES_TAG_MAX_LEN> memTag{};
        if (localRmaBuffer == nullptr) {
            HCCL_ERROR("[%s][FillTagVec] localRmaBuffer is nullptr. memHandleNum[%u]", GetModuleName(), index);
            return HCCL_E_PARA;
        } else {
            CHK_PTR_NULL(localRmaBuffer->GetBuf());
            std::string tag = localRmaBuffer->GetBuf()->GetMemTag();
            if (tag.size() >= HCCL_RES_TAG_MAX_LEN) {
                HCCL_ERROR("[%s][FillTagVec] tagSize exceeds limit[%u]", GetModuleName(), HCCL_RES_TAG_MAX_LEN);
                return HCCL_E_PARA;
            }
            CHK_SAFETY_FUNC_RET(memcpy_s(memTag.data(), memTag.size(), tag.c_str(), tag.size()));
            HCCL_INFO("[%s][FillTagVec] memHandleNum[%u] memTag[%s]", GetModuleName(), index, memTag.data());
        }
        localUserMemTag.push_back(memTag);
        index++;
    }
    return HCCL_SUCCESS;
}

HcclResult AicpuTsUbChannel::BuildBuffer(std::vector<std::shared_ptr<Hccl::Buffer>> &bufs)
{
    bufferVecTemp_.clear();
    for (size_t i = 0; i < bufs.size(); i++) {
        std::unique_ptr<Hccl::LocalUbRmaBuffer> bufferPtr = nullptr;
        EXCEPTION_CATCH(
            bufferPtr = std::make_unique<Hccl::LocalUbRmaBuffer>(bufs[i], rdmaHandle_),
            return HCCL_E_PTR
        );
        bufferVecTemp_.push_back(bufferPtr.get());
        commonRes_.bufferVec.push_back(bufferPtr.get());
        localRmaBuffers_.push_back(std::move(bufferPtr));
    }
    CHK_RET(FillTagVec(commonRes_.bufferVec, localUserMemTag_));

    return HCCL_SUCCESS;
}

HcclResult AicpuTsUbChannel::BuildSocket()
{
    if (socket_ != nullptr) {
        return HCCL_SUCCESS;
    }
    HCCL_INFO("[%s][%s] socket ptr is NULL, rebuildSocket", GetModuleName(), __func__);

    Hccl::IpAddress ipaddr{};
    CHK_RET(CommAddrToIpAddress(localEp_.commAddr, ipaddr));
    Hccl::DevNetPortType type = Hccl::DevNetPortType(Hccl::ConnectProtoType::UB);
    Hccl::PortData localPort = Hccl::PortData(static_cast<Hccl::RankId>(localEp_.loc.device.devPhyId), type, 0, ipaddr);
    Hccl::SocketHandle socketHandle = Hccl::SocketHandleManager::GetInstance().Create(localEp_.loc.device.devPhyId, localPort);
    EXCEPTION_CATCH(serverSocket_ = std::make_unique<Hccl::Socket>(socketHandle, ipaddr, 60001,
        ipaddr, "server", Hccl::SocketRole::SERVER, Hccl::NicType::DEVICE_NIC_TYPE), return HCCL_E_PARA);
    HCCL_INFO("[%s][%s] listen_socket_info[%s]", GetModuleName(), __func__, serverSocket_->Describe().c_str());
    EXCEPTION_CATCH(serverSocket_->Listen(), return HCCL_E_INTERNAL);

    Hccl::LinkData linkData = BuildDefaultLinkData();
    CHK_RET(EndpointDescPairToLinkData(localEp_, remoteEp_, linkData));
    HCCL_INFO("[%s][%s] built linkData: %s", GetModuleName(), __func__, linkData.Describe().c_str());
    std::string socketTag = "AUTOMATIC_SOCKET_TAG";
    bool noRankId = true;
    Hccl::SocketConfig socketConfig = Hccl::SocketConfig(linkData, socketTag, noRankId);
    CHK_RET(SocketMgr::GetInstance(devicePhyId_).GetSocket(socketConfig, socket_));
    isRecvFirst_ = socket_->GetRole() == Hccl::SocketRole::CLIENT ? true : false;

    return HCCL_SUCCESS;
}

HcclResult AicpuTsUbChannel::Init()
{
    s32 devLogicId;
    CHK_RET(hrtGetDevice(&devLogicId));
    CHK_RET(hrtGetDevicePhyIdByIndex(static_cast<u32>(devLogicId), devicePhyId_));
    CHK_RET(ParseInputParam());
    CHK_RET(BuildSocket());
    CHK_RET(BuildNotify());
    localRmaBuffers_.clear();
    commonRes_.bufferVec.clear();
    CHK_RET(BuildBuffer(bufs_));

    return HCCL_SUCCESS;
}

HcclResult AicpuTsUbChannel::GetNotifyNum(uint32_t *notifyNum) const
{
    *notifyNum = this->notifyNum_;
    return HCCL_SUCCESS;
}

HcclResult AicpuTsUbChannel::GetRemoteMem(HcclMem **remoteMem, uint32_t *memNum, char **memTags)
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
    remoteMemsPtr_.reset();
    remoteMemsPtr_ = std::make_unique<HcclMem[]>(totalCount);
    CHK_PTR_NULL(remoteMemsPtr_);

    for (uint32_t i = 0; i < totalCount; i++) {
        auto& rmtRmaBuffer = rmtBufferVec_[i];
        remoteMemsPtr_[i].type = rmtRmaBuffer->GetMemType();
        remoteMemsPtr_[i].addr = reinterpret_cast<void *>(rmtRmaBuffer->GetAddr());
        remoteMemsPtr_[i].size = rmtRmaBuffer->GetSize();
        memTags[i] = const_cast<char*>(rmtRmaBuffer->GetMemTag().c_str());
        HCCL_INFO("[%s] addr[%p] size[%zu] rmtRmaBuffer[%p]",
            __func__, reinterpret_cast<void *>(rmtRmaBuffer->GetAddr()), rmtRmaBuffer->GetSize(), rmtRmaBuffer.get());
    }

    *memNum = totalCount;
    *remoteMem = remoteMemsPtr_.get();
    return HCCL_SUCCESS;
}

HcclResult AicpuTsUbChannel::GetUserRemoteMem(CommMem **remoteMem, char ***memTag, uint32_t *memNum)
{
    std::lock_guard<std::mutex> lock(remoteMemsMutex_);
    if (rmtBufferVec_.size() == 0) {
        HCCL_ERROR("[GetUserRemoteMem] bufferNum is 0.");
        return HCCL_E_PARA;
    }
    uint32_t userMemCount = rmtBufferVec_.size() - 1;
    auto cacheBuilder = [](Hccl::RemoteMemCtx<std::unique_ptr<Hccl::RemoteUbRmaBuffer>> &remoteMemCtx, uint32_t index) {
        auto &rmtBuffer = remoteMemCtx.rmtBufferVec[index + 1];
        if (rmtBuffer == nullptr) {
            return;
        }
        switch (rmtBuffer->GetMemType()) {
                case HCCL_MEM_TYPE_DEVICE:
                    remoteMemCtx.remoteUserMems[index].type = COMM_MEM_TYPE_DEVICE;
                    break;
                case HCCL_MEM_TYPE_HOST:
                    remoteMemCtx.remoteUserMems[index].type = COMM_MEM_TYPE_HOST;
                    break;
                default:
                    remoteMemCtx.remoteUserMems[index].type = COMM_MEM_TYPE_INVALID;
        }
        remoteMemCtx.remoteUserMems[index].addr = reinterpret_cast<void *>(rmtBuffer->GetAddr());
        remoteMemCtx.remoteUserMems[index].size = rmtBuffer->GetSize();
    };
    Hccl::RemoteMemCtx<std::unique_ptr<Hccl::RemoteUbRmaBuffer>> remoteMemCtx{
        userMemCount, cacheValid_, rmtBufferVec_, remoteUserMemTag_, remoteUserMems_, tagCopies_, tagPointers_,
        cacheBuilder, remoteMem, memTag, memNum};
    CHK_RET(GetRemoteUserMem(remoteMemCtx));
    return HCCL_SUCCESS;
}

bool AicpuTsUbChannel::IsSocketReady()
{
    if (socket_ == nullptr) {
        HCCL_ERROR("[%s] socket is nullptr, please check", __func__);
        channelStatus = ChannelStatus::INVALID;
        return false;
    }

    Hccl::SocketStatus socketStatus = socket_->GetAsyncStatus();
    if (socketStatus == Hccl::SocketStatus::OK) {
        channelStatus = ChannelStatus::SOCKET_OK;
        return true;
    } else if (socketStatus == Hccl::SocketStatus::TIMEOUT) {
        channelStatus = ChannelStatus::SOCKET_TIMEOUT;
        return false;
    }

    return false;
}

bool AicpuTsUbChannel::IsResReady()
{
    for (auto &it : commonRes_.connVec) {
        if (it == nullptr) {
            Hccl::THROW<Hccl::InternalException>("[%s::%s] failed, connection pointer is nullptr", GetModuleName(), __func__);
        }
        Hccl::RmaConnType connType = it->GetRmaConnType();
        if (connType != Hccl::RmaConnType::UB) {
            Hccl::THROW<Hccl::InternalException>("[%s::%s] connection type[%s] is not ub",
                GetModuleName(), __func__, connType.Describe().c_str());
        }

        auto status = it->GetStatus();
        if (status != Hccl::RmaConnStatus::EXCHANGEABLE &&
            status != Hccl::RmaConnStatus::READY) {
            return false;
        }
    }
    HCCL_INFO("[%s::%s] all resources ready.", GetModuleName(), __func__);
    return true;
}

bool AicpuTsUbChannel::IsConnsReady()
{
    for (u32 i = 0; i < connNum_; i++) {
        if (commonRes_.connVec[i]->GetStatus() != Hccl::RmaConnStatus::READY) {
            return false;
        }
    }
    HCCL_INFO("[%s::%s] conns are ready.", GetModuleName(), __func__);
    return true;
}

void AicpuTsUbChannel::NotifyVecPack(Hccl::BinaryStream &binaryStream)
{
    binaryStream << notifyNum_;
    u32 pos = 0;
    HCCL_INFO("[%s::%s] pack notify size[%d]", GetModuleName(), __func__, commonRes_.notifyVec.size());
    for (auto &it : commonRes_.notifyVec) {
        binaryStream << pos;
        std::unique_ptr<Hccl::Serializable> dto = it->GetExchangeDto();
        dto->Serialize(binaryStream);
        HCCL_INFO("[%s::%s] pack notify pos=%u, dto %s",
            GetModuleName(), __func__, pos, dto->Describe().c_str());
        pos++;
    }
}

void AicpuTsUbChannel::BufferVecPack(Hccl::BinaryStream &binaryStream, std::vector<Hccl::LocalRmaBuffer *> &bufferVec,
    std::vector<std::array<char, HCCL_RES_TAG_MAX_LEN>> &tagVec)
{
    binaryStream << static_cast<u32>(bufferVec.size());
    u32 pos = 0;
    HCCL_INFO("[%s::%s] pack buffer size[%d]", GetModuleName(), __func__, bufferVec.size());
    for (auto &it : bufferVec) {
        binaryStream << pos;
        if (it != nullptr) {
            std::unique_ptr<Hccl::Serializable> dto = it->GetExchangeDto();
            dto->Serialize(binaryStream);
            HCCL_INFO("[%s::%s] pack buffer pos=%u dto %s",
                GetModuleName(), __func__, pos, dto->Describe().c_str());
        } else {
            Hccl::ExchangeUbBufferDto exchangeDto;
            exchangeDto.Serialize(binaryStream);
            HCCL_INFO("[%s::%s] pack buffer pos=%u, dto is null %s",
                GetModuleName(), __func__, pos, exchangeDto.Describe().c_str());
        }
        pos++;
    }

    for (const auto& tag : tagVec) {
        for (uint32_t i = 0; i < HCCL_RES_TAG_MAX_LEN; ++i) {
            binaryStream << static_cast<u8>(tag[i]);
        }
    }
}

void AicpuTsUbChannel::ConnVecPack(Hccl::BinaryStream &binaryStream)
{
    binaryStream << connNum_;
    u32 pos = 0;
    HCCL_INFO("[%s::%s] pack conn size[%d]", GetModuleName(), __func__, commonRes_.connVec.size());
    for (auto &it : commonRes_.connVec) {
        binaryStream << pos;
        std::unique_ptr<Hccl::Serializable> dto = it->GetExchangeDto();
        dto->Serialize(binaryStream);
        HCCL_INFO("[%s::%s] pack connection pos=%u, dto %s",
            GetModuleName(), __func__, pos, dto->Describe().c_str());
        pos++;
    }
}

void AicpuTsUbChannel::SendDataSize()
{
    sendData_.clear();
    bufferNum_    = commonRes_.bufferVec.size();
    connNum_      = commonRes_.connVec.size();

    HCCL_INFO("notifyNum=%u, bufferNum=%u, connNum=%u", notifyNum_, bufferNum_, connNum_);

    Hccl::BinaryStream binaryStream;
    NotifyVecPack(binaryStream);
    BufferVecPack(binaryStream, commonRes_.bufferVec, localUserMemTag_);
    ConnVecPack(binaryStream);

    binaryStream.Dump(sendData_);
    u32 sendSize = sendData_.size();

    socket_->SendAsync(reinterpret_cast<u8 *>(&sendSize), sizeof(sendSize));
    HCCL_INFO("[%s::%s] Send size[%u] of data success. [%zu] bytes sent.",
        GetModuleName(), __func__, sendSize, sizeof(sendSize));
}

void AicpuTsUbChannel::RecvDataSize()
{
    socket_->RecvAsync(reinterpret_cast<u8 *>(&recvDataSize_), sizeof(recvDataSize_));
    HCCL_INFO("[%s::%s] Receive Data Size", GetModuleName(), __func__);
}

void AicpuTsUbChannel::SendExchangeData()
{
    socket_->SendAsync(reinterpret_cast<u8 *>(sendData_.data()), sendData_.size());
    HCCL_INFO("[%s::%s] send data, size=%llu", GetModuleName(), __func__, sendData_.size());
}

void AicpuTsUbChannel::RecvExchangeData()
{
    recvData_.resize(recvDataSize_);
    socket_->RecvAsync(reinterpret_cast<u8 *>(recvData_.data()), recvData_.size());
    HCCL_INFO("[%s::%s] recv data", GetModuleName(), __func__);
}

bool AicpuTsUbChannel::RecvDataProcess()
{
    HCCL_INFO("RecvDataProcess: size=%llu, recvDataSize=%u", recvData_.size(), recvDataSize_);
    Hccl::BinaryStream binaryStream(recvData_);
    RmtBufferVecUnpackProc(notifyNum_, binaryStream, rmtNotifyVec_, UbRmtBufType::NOTIFY);
    RmtBufferVecUnpackProc(bufferNum_, binaryStream, rmtBufferVec_, UbRmtBufType::BUFFER);
    return ConnVecUnpackProc(binaryStream);
}

void AicpuTsUbChannel::RmtBufferVecUnpackProc(u32 locNum, Hccl::BinaryStream &binaryStream, RemoteBufferVec &bufferVec,
                                            UbRmtBufType type)
{
    u32 rmtNum;
    binaryStream >> rmtNum;
    if (type == UbRmtBufType::BUFFER && rmtNum > MAX_BUFFER_NUM) {
        MACRO_THROW(Hccl::InvalidParamsException,
            Hccl::StringFormat("[%s][RmtBufferVecUnpackProc] rmtNum[%u] exceeds limit[%u]",
            GetModuleName(), rmtNum, MAX_BUFFER_NUM));
    }

    HCCL_INFO("unpack %s, locNum=%u, rmtNum=%u", type.Describe().c_str(), locNum, rmtNum);

    for (u32 i = 0; i < rmtNum; i++) {
        u32 pos;
        binaryStream >> pos;
        Hccl::ExchangeUbBufferDto dto;
        dto.Deserialize(binaryStream);
        if (bufferVec.size() > pos) {
            continue;
        }
        HCCL_INFO("unpack %s pos=%u, dto %s", type.Describe().c_str(), pos, dto.Describe().c_str());
        if (dto.size == 0) {
            HCCL_INFO("unpack nullptr, pos=%u", pos);
            bufferVec.push_back(nullptr);
        } else {
            bufferVec.push_back(std::make_unique<Hccl::RemoteUbRmaBuffer>(rdmaHandle_, dto));
            HCCL_INFO("unpack buffer pos=%u, rmtRmaBuffer=%s", pos, bufferVec.back()->Describe().c_str());
        }
    }

    rmtMemTagTemp_.clear();
    if (type == UbRmtBufType::BUFFER) {
        rmtMemTagTemp_.resize(rmtNum);
        for (auto& tag : rmtMemTagTemp_) {
            for (uint32_t i = 0; i < HCCL_RES_TAG_MAX_LEN; ++i) {
                u8 byte;
                binaryStream >> byte;
                tag[i] = static_cast<char>(byte);
            }
        }
    }
    remoteUserMemTag_.insert(remoteUserMemTag_.end(), rmtMemTagTemp_.begin(), rmtMemTagTemp_.end());
}

bool AicpuTsUbChannel::ConnVecUnpackProc(Hccl::BinaryStream &binaryStream)
{
    u32 rmtConnNum;
    binaryStream >> rmtConnNum;
    HCCL_INFO("start unpack conn connNum=%u, rmtConnNum=%u", connNum_, rmtConnNum);
    if (connNum_ != rmtConnNum) {
        MACRO_THROW(Hccl::InvalidParamsException,
                    Hccl::StringFormat("connNum=%u is not equal to rmtConnNum=%u", connNum_, rmtConnNum));
    }

    bool result = false;
    for (u32 i = 0; i < rmtConnNum; i++) {
        u32 pos;
        binaryStream >> pos;
        Hccl::ExchangeUbConnDto rmtDto;
        rmtDto.Deserialize(binaryStream);
        HCCL_INFO("unpack connection pos=%u dto %s", pos, rmtDto.Describe().c_str());
        if (commonRes_.connVec[i]->GetStatus() != Hccl::RmaConnStatus::READY) {
            HCCL_INFO("parse and import pos=%u, rmt dto to connection[%s]", pos,
                       commonRes_.connVec[i]->Describe().c_str());
            commonRes_.connVec[i]->ParseRmtExchangeDto(rmtDto);
            commonRes_.connVec[i]->ImportRmtDto();
            result = true;
        }
    }
    return result;
}

std::vector<char> AicpuTsUbChannel::GetNotifyUniqueIds()
{
    HCCL_INFO("start packing all notify uniqueIds");
    std::vector<char> result(0);
    for (auto &it : commonRes_.notifyVec) {
        HCCL_INFO("%s Notify %s", GetModuleName(), it->Describe().c_str());
        auto uniqueId = it->GetUniqueId();
        result.insert(result.end(), uniqueId.begin(), uniqueId.end());
    }
    return result;
}

std::vector<char> AicpuTsUbChannel::GetSingleRmtBufferUniqueId(u64 addr, u64 size, u32 tokenId, u32 tokenValue) const
{
    Hccl::BinaryStream binaryStream;
    binaryStream << addr;
    binaryStream << size;
    binaryStream << tokenId;
    binaryStream << tokenValue;
    HCCL_INFO("%s RmtBuffer[addr=0x%llx, size=0x%llx]", GetModuleName(), addr, size);
    std::vector<char> result;
    binaryStream.Dump(result);
    return result;
}

std::vector<char> AicpuTsUbChannel::GetRmtBufferUniqueIds(RemoteBufferVec &bufferVec, UbRmtBufType type) const
{
    HCCL_INFO("start packing all remote buffer %s uniqueIds", type.Describe().c_str());
    std::vector<char> result(0);
    for (auto &it : bufferVec) {
        std::vector<char> uniqueId;
        if (it != nullptr) {
            uniqueId = GetSingleRmtBufferUniqueId(it->GetAddr(), it->GetSize(), it->GetTokenId(), it->GetTokenValue());
            HCCL_INFO("%s::GetRmtBufferUniqueIds, %s", GetModuleName(), it->Describe().c_str());
        } else {
            uniqueId = GetSingleRmtBufferUniqueId(0, 0, 0, 0);
            HCCL_INFO("%s::GetRmtBufferUniqueIds, null buffer", GetModuleName());
        }
        result.insert(result.end(), uniqueId.begin(), uniqueId.end());
    }
    return result;
}

std::vector<char> AicpuTsUbChannel::GetLocBufferUniqueIds(LocalBufferVec &bufferVec, UbRmtBufType type) const
{
    HCCL_INFO("start packing all local buffer %s uniqueIds", type.Describe().c_str());
    std::vector<char> result(0);
    for (auto &it : bufferVec) {
        std::vector<char> uniqueId;
        if (it != nullptr) {
            uniqueId = GetSingleRmtBufferUniqueId(it->GetAddr(), it->GetSize(), it->GetTokenId(), it->GetTokenValue());
            HCCL_INFO("UbMemTransport::GetLocBufferUniqueIds, %s", it->Describe().c_str());
        } else {
            uniqueId = GetSingleRmtBufferUniqueId(0, 0, 0, 0);
            HCCL_INFO("UbMemTransport::GetLocBufferUniqueIds, null buffer");
        }
        result.insert(result.end(), uniqueId.begin(), uniqueId.end());
    }
    return result;
}

std::vector<char> AicpuTsUbChannel::GetConnUniqueIds()
{
    HCCL_INFO("start packing all conn uniqueIds");
    std::vector<char> result(0);
    for (auto &it : commonRes_.connVec) {
        HCCL_INFO("[%s::%s] conn[%s]", GetModuleName(), __func__, it->Describe().c_str());
        auto uniqueId = it->GetUniqueId();
        result.insert(result.end(), uniqueId.begin(), uniqueId.end());
    }
    return result;
}

std::vector<char> AicpuTsUbChannel::GetUniqueIdV2()
{
    if (channelStatus != ChannelStatus::READY) {
        MACRO_THROW(Hccl::InternalException, Hccl::StringFormat("channel status[%d] is not ready[%d], please check.",
            channelStatus, ChannelStatus::READY));
    }
    u32 type = static_cast<u32>(Hccl::TransportType::UB);
    Hccl::BinaryStream binaryStream;
    binaryStream << type;
    binaryStream << notifyNum_;
    binaryStream << bufferNum_;
    binaryStream << static_cast<u32>(rmtBufferVec_.size());
    binaryStream << connNum_;

    auto notifyUniqueIds = GetNotifyUniqueIds();
    binaryStream << notifyUniqueIds;

    auto rmtNotifyUniqueIds = GetRmtBufferUniqueIds(rmtNotifyVec_, UbRmtBufType::NOTIFY);
    binaryStream << rmtNotifyUniqueIds;

    for (auto &it : commonRes_.bufferVec) {
        locBufferVec_.emplace_back(reinterpret_cast<Hccl::LocalUbRmaBuffer *>(it));
    }

    auto locBufferUniqueIds = GetLocBufferUniqueIds(locBufferVec_, UbRmtBufType::BUFFER);
    binaryStream << locBufferUniqueIds;

    auto rmtBufferUniqueIds = GetRmtBufferUniqueIds(rmtBufferVec_, UbRmtBufType::BUFFER);
    binaryStream << rmtBufferUniqueIds;

    auto connUniqueIds = GetConnUniqueIds();
    binaryStream << connUniqueIds;

    std::vector<char> result;
    binaryStream.Dump(result);
    return result;
}

HcclResult AicpuTsUbChannel::H2DResPack(std::vector<char>& buffer)
{
    std::vector<Hccl::ModuleData> dataVec;
    dataVec.resize(Hccl::AicpuResMgrType::__COUNT__);

    Hccl::AicpuResMgrType resType = Hccl::AicpuResMgrType::STREAM;
    CHK_RET(SetUbModuleDataName(dataVec[resType], GetModuleName()));

    std::vector<char> result;
    Hccl::BinaryStream      binaryStream;
    binaryStream << GetUniqueIdV2();

    binaryStream.Dump(result);

    dataVec[resType].data = result;

    Hccl::AicpuResPackageHelper helper;
    buffer = helper.GetPackedData(dataVec);
    HCCL_INFO("[%s][%s] Pack Buffer data[%p], Pack Buffer size[%zu].",
        GetModuleName(), __func__, buffer.data(), buffer.size());
    return HCCL_SUCCESS;
}

HcclResult AicpuTsUbChannel::Clean()
{
    return HCCL_SUCCESS;
}

HcclResult AicpuTsUbChannel::Resume()
{
    return HCCL_SUCCESS;
}

HcclResult AicpuTsUbChannel::NotifyRecord(const uint32_t remoteNotifyIdx)
{
    HCCL_INFO("[%s::%s] not supported yet.", GetModuleName(), __func__);
    return HCCL_E_NOT_SUPPORT;
}

HcclResult AicpuTsUbChannel::NotifyWait(const uint32_t localNotifyIdx, const uint32_t timeout)
{
    HCCL_INFO("[%s::%s] not supported yet.", GetModuleName(), __func__);
    return HCCL_E_NOT_SUPPORT;
}

HcclResult AicpuTsUbChannel::WriteWithNotify(void *dst, const void *src, const uint64_t len, uint32_t remoteNotifyIdx)
{
    HCCL_INFO("[%s::%s] not supported yet.", GetModuleName(), __func__);
    return HCCL_E_NOT_SUPPORT;
}

HcclResult AicpuTsUbChannel::Write(void *dst, const void *src, uint64_t len)
{
    HCCL_INFO("[%s::%s] not supported yet.", GetModuleName(), __func__);
    return HCCL_E_NOT_SUPPORT;
}

HcclResult AicpuTsUbChannel::Read(void *dst, const void *src, uint64_t len)
{
    HCCL_INFO("[%s::%s] not supported yet.", GetModuleName(), __func__);
    return HCCL_E_NOT_SUPPORT;
}

HcclResult AicpuTsUbChannel::ChannelFence()
{
    HCCL_INFO("[%s::%s] not supported yet.", GetModuleName(), __func__);
    return HCCL_E_NOT_SUPPORT;
}

} // namespace hcomm
