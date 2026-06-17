/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software; you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef AICPU_TS_UB_CHANNEL_H
#define AICPU_TS_UB_CHANNEL_H

#include "channel.h"
#include "socket_mgr.h"

// Orion
#include "../../../../../../legacy/ascend950/unified_platform/resource/socket/socket.h"
#include "../../../../../../legacy/ascend950/framework/resource_manager/socket/socket_manager.h"
#include "../../../../../../legacy/ascend950/unified_platform/pub_inc/buffer_key.h"
#include "rma_connection.h"
#include "ub_mem_transport.h"
#include "dev_ub_connection.h"
#include "ub_local_notify.h"

namespace hcomm {

constexpr u32    FINISH_MSG_SIZE             = 128;

class AicpuTsUbChannel : public Channel {
public:
    AicpuTsUbChannel(EndpointHandle endpointHandle, const HcommChannelDesc &channelDesc);
    ~AicpuTsUbChannel();

    HcclResult Init() override;
    HcclResult GetNotifyNum(uint32_t *notifyNum) const override;
    HcclResult GetRemoteMem(HcclMem **remoteMem, uint32_t *memNum, char **memTags) override;
    ChannelStatus GetStatus() override;
    HcclResult GetUserRemoteMem(CommMem **remoteMem, char ***memTag, uint32_t *memNum) override;

    HcclResult H2DResPack(std::vector<char>& buffer);

    virtual HcclResult Clean() override;
    virtual HcclResult Resume() override;

    HcclResult WriteWithNotify(void *dst, const void *src, const uint64_t len, uint32_t remoteNotifyIdx) override;
    HcclResult NotifyRecord(const uint32_t remoteNotifyIdx) override;
    HcclResult NotifyWait(const uint32_t localNotifyIdx, const uint32_t timeout) override;
    HcclResult Write(void *dst, const void *src, uint64_t len) override;
    HcclResult Read(void *dst, const void *src, uint64_t len) override;
    HcclResult ChannelFence() override;

protected:
    MAKE_ENUM(UbRmtBufType, NOTIFY, BUFFER)
    using RemoteBufferVec = std::vector<std::unique_ptr<Hccl::RemoteUbRmaBuffer>>;
    using LocalBufferVec = std::vector<Hccl::LocalUbRmaBuffer *>;

    HcclResult Makebufs(HcommMemHandle *memHandles, uint32_t memHandleNum,
        std::vector<std::shared_ptr<Hccl::Buffer>> &bufs);
    HcclResult ParseInputParam();
    virtual HcclResult BuildConnection();
    HcclResult BuildNotify();
    HcclResult BuildBuffer(std::vector<std::shared_ptr<Hccl::Buffer>> &bufs);
    HcclResult BuildUbMemTransport();
    HcclResult BuildSocket();

    std::vector<char> GetUniqueIdV2();
    HcclResult PackOpData(std::vector<char> &data);

    HcclResult FillTagVec(std::vector<Hccl::LocalRmaBuffer *> &bufferVec,
        std::vector<std::array<char, HCCL_RES_TAG_MAX_LEN>> &localUserMemTag);
    bool IsSocketReady();
    bool IsResReady();
    bool IsConnsReady();
    bool RecvDataProcess();
    void RecvEidDataProcess();
    void SendDataSize();
    void RecvDataSize();
    void SendExchangeData();
    void RecvExchangeData();
    void BuildConn();

    void NotifyVecPack(Hccl::BinaryStream &binaryStream);
    void BufferVecPack(Hccl::BinaryStream &binaryStream, std::vector<Hccl::LocalRmaBuffer *> &bufferVec,
        std::vector<std::array<char, HCCL_RES_TAG_MAX_LEN>> &tagVec);
    void ConnVecPack(Hccl::BinaryStream &binaryStream);
    void RmtBufferVecUnpackProc(u32 locNum, Hccl::BinaryStream &binaryStream,
        RemoteBufferVec &bufferVec, UbRmtBufType type);
    bool ConnVecUnpackProc(Hccl::BinaryStream &binaryStream);

    std::vector<char> GetNotifyUniqueIds();
    std::vector<char> GetRmtBufferUniqueIds(RemoteBufferVec &bufferVec, UbRmtBufType type) const;
    std::vector<char> GetLocBufferUniqueIds(LocalBufferVec &bufferVec, UbRmtBufType type) const;
    std::vector<char> GetSingleRmtBufferUniqueId(u64 addr, u64 size, u32 tokenId, u32 tokenValue) const;
    std::vector<char> GetConnUniqueIds();

    virtual const char_t* GetFinishMsg() const = 0;
    virtual const char_t* GetModuleName() const = 0;

    // --------------------- 入参 ---------------------
    EndpointHandle                                              endpointHandle_;
    HcommChannelDesc                                            channelDesc_;

    // --------------------- 转换参数 ---------------------
    EndpointDesc                                                localEp_{};
    EndpointDesc                                                remoteEp_{};
    uint32_t                                                    notifyNum_{0};
    std::vector<std::shared_ptr<Hccl::Buffer>>                  bufs_{};
    std::vector<std::shared_ptr<Hccl::Buffer>>                  bufsTemp{};

    // --------------------- 具体成员 ---------------------
    Hccl::Socket*                                               socket_{nullptr};
    RdmaHandle                                                  rdmaHandle_{nullptr};
    std::unique_ptr<Hccl::UbMemTransport>                       memTransport_{nullptr};
    Hccl::BaseMemTransport::CommonLocRes                        commonRes_{};
    std::vector<Hccl::LocalRmaBuffer *>                         bufferVecTemp_;
    std::vector<Hccl::LocalUbRmaBuffer *>                       localRmaBuffers_{};
    std::vector<std::unique_ptr<Hccl::UbLocalNotify>>           localNotifies_{};
    std::unique_ptr<Hccl::Socket>                               serverSocket_;

    ChannelStatus                                               channelStatus{ChannelStatus::INIT};

    u32 bufferNum_{0};
    u32 connNum_{0};
    u32 recvDataSize_{0};
    std::vector<std::array<char, HCCL_RES_TAG_MAX_LEN>> localUserMemTag_{};
    std::vector<std::array<char, HCCL_RES_TAG_MAX_LEN>> remoteUserMemTag_{};
    std::vector<std::array<char, HCCL_RES_TAG_MAX_LEN>> rmtMemTagTemp_{};

    RemoteBufferVec rmtNotifyVec_;
    RemoteBufferVec rmtBufferVec_;
    LocalBufferVec  locBufferVec_;
    std::vector<char> recvData_{};
    std::vector<char> recvFinishMsg_{};
    std::vector<char> recvEidData_{};
    std::vector<char> sendData_{};
    std::vector<char> sendFinishMsg_{};
    std::vector<char> sendEidData_{};
    bool isRecvFirst_{false};

    Hccl::IpAddress     locAddr_;
    Hccl::IpAddress     rmtAddr_;

    std::mutex remoteMemsMutex_;
    std::unique_ptr<HcclMem[]> remoteMemsPtr_;
    bool cacheValid_ = false;
    std::vector<CommMem>         remoteUserMems_;
    std::vector<std::string>     tagCopies_;
    std::vector<char*>           tagPointers_;
    const Hccl::SocketConfig*    socketConfig_{nullptr};
    uint32_t    devicePhyId_{};
};

} // namespace hcomm

#endif // AICPU_TS_UB_CHANNEL_H
