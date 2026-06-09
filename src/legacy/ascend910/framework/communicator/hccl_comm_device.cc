/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */


#include "hccl_comm_pub.h"
#include "hccl_communicator.h"
 
namespace hccl {
HcclResult hcclComm::RegistTaskAbortHandler() const
{
    return HCCL_SUCCESS;
}
 
HcclResult hcclComm::UnRegistTaskAbortHandler() const
{
    return HCCL_SUCCESS;
}

HcclResult hcclComm::GetOneSidedService(IHcclOneSidedService** service)
{
    (void)service;
    return HCCL_SUCCESS;
}
HcclResult hcclComm::InitOneSidedServiceNetDevCtx(u32 remoteRankId)
{
    (void)remoteRankId;
    return HCCL_SUCCESS;
}
HcclResult hcclComm::OneSidedServiceStartListen(NicType nicType,HcclNetDevCtx netDevCtx)
{
    (void)netDevCtx;
    (void)nicType;
    return HCCL_SUCCESS;
}
HcclResult hcclComm::GetOneSidedServiceDevIpAndPort(NicType nicType, HcclIpAddress& ipAddress, u32& port)
{
    (void)ipAddress;
    (void)nicType;
    (void)port;
    return HCCL_SUCCESS;
}
HcclResult hcclComm::DeinitOneSidedService()
{
    return HCCL_SUCCESS;
}

HcclResult hcclComm::RegisterCommUserMem(void* addr, u64 size, void **handle)
{
    (void)addr;
    (void)handle;
    (void)size;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::DeregisterCommUserMem(void* handle)
{
    (void)handle;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::ExchangeCommUserMem(void* handle, std::vector<u32>& peerRanks)
{
    (void)handle;
    (void)peerRanks;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::SetIndependentOpConfig(const CommConfig &commConfig, const RankTable_t &rankTable)
{
    (void)commConfig;
    (void)rankTable;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::InitIndependentOp()
{
    return HCCL_SUCCESS;
}

HcclResult hcclComm::PrepareChannelMem(const std::string &tag, TransportIOMem &transMem)
{
    (void)tag;
    (void)transMem;
    return HCCL_SUCCESS;
}
HcclResult hcclComm::IndOpTransportAlloc(const std::string &tag, OpCommTransport &opCommTransport, bool isAicpuModeEn)
{
    (void)isAicpuModeEn;
    (void)opCommTransport;
    (void)tag;
    return HCCL_SUCCESS;
}
HcclResult hcclComm::CommGetNetLayers(uint32_t **netLayers, uint32_t *netLayerNum)
{
    (void)netLayerNum;
    (void)netLayers;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::CommGetInstSizeByNetLayer(uint32_t netLayer, uint32_t *rankNum)
{
    (void)netLayer;
    (void)rankNum;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::CommGetInstTopoTypeByNetLayer(uint32_t netLayer, u32 *topoType)
{
    (void)netLayer;
    (void)topoType;
    return HCCL_SUCCESS;
}
HcclResult hcclComm::GetNetLayers(uint32_t **netLayers, uint32_t *netLayerNum)
{
    (void)netLayerNum;
    (void)netLayers;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::GetInstSizeByNetLayer(uint32_t netLayer, uint32_t *rankNum)
{
    (void)netLayer;
    (void)rankNum;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::GetInstTopoTypeByNetLayer(uint32_t netLayer, CommTopo *topoType)
{
    (void)netLayer;
    (void)topoType;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::GetInstRanksByNetLayer(uint32_t netLayer, uint32_t **rankList, uint32_t *rankNum)
{
    (void)netLayer;
    (void)rankList;
    (void)rankNum;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::GetInstSizeListByNetLayer(uint32_t netLayer, uint32_t **instSizeList, uint32_t *listSize)
{
    (void)instSizeList;
    (void)listSize;
    (void)netLayer;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::GetRankGraph(GraphType type, void **graph, uint32_t *len)
{
    (void)graph;
    (void)len;
    (void)type;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::GetLinks(uint32_t netLayer, uint32_t srcRank, uint32_t dstRank,
    CommLink **linkList, uint32_t *listSize)
{
    (void)dstRank;
    (void)linkList;
    (void)listSize;
    (void)netLayer;
    (void)srcRank;
    return HCCL_SUCCESS;
}

HcclResult hcclComm::GetHeterogMode(HcclHeterogMode *mode)
{
    (void)mode;
    return HCCL_SUCCESS;
}

HcclComm hcclComm::GetCommunicatorV2()
{
    HCCL_ERROR("[HcclComm][GetCommunicatorV2]collComm_ is nullptr");
    return nullptr;
}

void hcclComm::BinaryUnLoad()
{
    binHandle_ = nullptr;
}

HcclResult hcclComm::Resume()
{
    if (!IsCommunicatorV2()) {
        CHK_RET(communicator_->Resume());
    }
    return HCCL_SUCCESS;
}

}  // namespace hccl
 
