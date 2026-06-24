/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef HOST_CPU_UBOE_CHANNEL_H
#define HOST_CPU_UBOE_CHANNEL_H

#include <mutex>

#include "../channel.h"
#include "enum_factory.h"
#include "hccl_common.h"
#include "../../sockets/socket_mgr.h"

#include "host_cpu_uboe_connection.h"
#include "local_ub_rma_buffer.h"
#include "remote_rma_buffer.h"
#include "urma_types.h"
namespace hcomm {

class HostCpuUboeChannel final : public Channel {
public:
    
    MAKE_ENUM(RdmaStatus, INIT, SOCKET_OK, JETTY_CREATED,  DATA_EXCHANGE, JETTY_IMPORTED, CONN_OK)

    HostCpuUboeChannel(EndpointHandle endpointHandle, HcommChannelDesc channelDesc);
    ~HostCpuUboeChannel();

    HcclResult Init() override;
    HcclResult GetNotifyNum(uint32_t *notifyNum) const override;
    HcclResult GetRemoteMems(uint32_t *memNum, CommMem **remoteMem, char ***memInfos) override;
    HcclResult GetRemoteMem(HcclMem **remoteMem, uint32_t *memNum, char** memTags);
    ChannelStatus GetStatus() override;
    HcclResult GetStatus(ChannelStatus &status);

    std::string Describe() const;

    // 数据面接口
    HcclResult NotifyRecord(const uint32_t remoteNotifyIdx) override;
    HcclResult NotifyWait(const uint32_t localNotifyIdx, const uint32_t timeout) override;
    HcclResult WriteWithNotify(void *dst, const void *src, const uint64_t len, uint32_t remoteNotifyIdx) override;
    HcclResult Write(void *dst, const void *src, uint64_t len) override;
    HcclResult Read(void *dst, const void *src, uint64_t len) override;
    HcclResult ChannelFence() override;

    HcclResult Clean() override 
    {
        return HCCL_SUCCESS;
    }
    HcclResult Resume() override
    {
        return HCCL_SUCCESS;
    }

private:
    HcclResult ParseInputParam();
    HcclResult StartListen();
    HcclResult BuildSocket();
    HcclResult BuildConnection();
    HcclResult BuildBuffer();

    HcclResult CheckSocketStatus();
    HcclResult CreateJetty();
    HcclResult ExchangeData();
    HcclResult ImportJetty();

    HcclResult BufferVecPack(Hccl::BinaryStream &binaryStream);
    HcclResult ConnVecPack(Hccl::BinaryStream &binaryStream);

    HcclResult RmtBufferVecUnpackProc(Hccl::BinaryStream &binaryStream);
    HcclResult ConnVecUnpackProc(Hccl::BinaryStream &binaryStream);

   // 数据面write
    HcclResult UrmaPostJettySendWr(urma_opcode_t opcode, void *dst, const void *src, uint64_t len);
    HcclResult GetRemoteSeg(const void *addr, const size_t size, std::vector<u64> &segs) const;
    HcclResult GetLocSeg(const void *addr, const size_t size, std::vector<u64> &segs) const;
    HcclResult GetSplitNum(uint64_t len, uint64_t maxJettyWrDataLen, uint64_t &splitNum);
    HcclResult GetLocalAndRemoteSeg(urma_opcode_t opcode, void *dst, const void *src, uint64_t len,
        std::vector<u64> &localSegs, std::vector<u64> &remoteSegs);

    // 入参
    EndpointHandle endpointHandle_;
    HcommChannelDesc channelDesc_;

    // 状态
    ChannelStatus channelStatus_{ChannelStatus::INIT};
    RdmaStatus rdmaStatus_{RdmaStatus::INIT};
    
    // 转换参数
    EndpointDesc localEpDesc_;
    EndpointDesc remoteEpDesc_;
    Hccl::Socket *socket_{nullptr};
    const Hccl::SocketConfig *socketConfig_{nullptr};

    struct PortAggregationCtx
    {
        bool fenceFlag{false};
        uint32_t wqeNum{0};

        RdmaHandle rdmaHandle_{};
        std::unique_ptr<HostCpuUboeConnection> connection_;
        Hccl::ExchangeUbConnDto rmtConnDto_;
    };
    
    std::vector<PortAggregationCtx> portCtxs_;
    std::vector<std::shared_ptr<Hccl::LocalUbAggregatedRmaBuffer>> localRmaBuffers_;
    std::vector<std::unique_ptr<Hccl::RemoteUbAggregatedRmaBuffer>> remoteRmaBuffers_;
    uint32_t devicePhyId_{0};
    // 数据面
    uint64_t maxWriteSize_{1 * 1024 * 1024};
    uint64_t maxReadSize_{1 * 1024 * 1024};
    std::mutex fenceMutex_;
    uint8_t nextPortIdx_{0};
};

} // namespace hcomm

#endif // HOST_CPU_UBOE_CHANNEL_H
