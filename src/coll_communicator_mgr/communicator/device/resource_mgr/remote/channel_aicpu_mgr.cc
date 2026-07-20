/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "channel_aicpu_mgr.h"
#include "aicpu_res_package_helper.h"
#include "hcclCommOp.h"
#include "log.h"
#include "aicpu_indop_env.h"
#include "ub_transport_lite_impl.h"
#include "p2p_transport_lite_impl.h"
#include "roce_transport_lite_impl.h"

HcclResult ChannelAicpuMgr::AllocChannelResource(HcclChannelUrmaRes *commParam)
{
    HCCL_INFO("[ChannelAicpuMgr][%s] commParam->channelList[%p], commParam->listNum[%u], "
              "commParam->uniqueIdAddr[%p], commParam->uniqueIdSize[%u]",
              __func__, commParam->channelList, commParam->listNum,
              commParam->uniqueIdAddr, commParam->uniqueIdSize);
    CHK_RET(InitUrmaChannel(commParam));
    return HCCL_SUCCESS;
}

HcclResult ChannelAicpuMgr::InitUrmaChannel(HcclChannelUrmaRes *commParam)
{
    return ProcessUrmaRes(commParam, true);
}

HcclResult ChannelAicpuMgr::Resume(HcclChannelUrmaRes *commParam)
{
    CHK_PTR_NULL(commParam);
    return ProcessUrmaRes(commParam, false);
}

HcclResult ChannelAicpuMgr::ProcessUrmaRes(HcclChannelUrmaRes *commParam, bool isInit)
{
    HCCL_INFO("[ChannelAicpuMgr][%s] commParam->uniqueIdAddr[%p], commParam->uniqueIdSize[%u]",
        __func__, commParam->uniqueIdAddr, commParam->uniqueIdSize);
    ChannelHandle* channelList = reinterpret_cast<ChannelHandle*>(commParam->channelList);
    u8* currentSrcAddr = reinterpret_cast<u8*>(commParam->uniqueIdAddr);
    u32* addSize = reinterpret_cast<u32*>(commParam->channelSizeAddr);
    CHK_PTR_NULL(channelList);
    CHK_PTR_NULL(currentSrcAddr);
    CHK_PTR_NULL(addSize);

    for (u32 index = 0; index < commParam->listNum; index++) {
        std::vector<char> data(*addSize);

        CHK_SAFETY_FUNC_RET(memcpy_s(data.data(), data.size(), currentSrcAddr, *addSize));
        currentSrcAddr += *addSize;
        addSize++;

        Hccl::AicpuResPackageHelper helper;
        auto dataVec = helper.ParsePackedData(data);

        Hccl::AicpuResMgrType resType = Hccl::AicpuResMgrType::STREAM;
        if (static_cast<u32>(resType) >= dataVec.size()) {
            HCCL_ERROR("[ChannelAicpuMgr][%s] fail, resType[%d], dataVec size[%u]", __func__, resType, dataVec.size());
            return HCCL_E_PARA;
        }

        ChannelHandle channelHandle{0};
        if (isInit) {
            CHK_RET(ParsePackData(dataVec[resType].data, channelHandle));
            channelList[index] = channelHandle;
            CHK_RET(RegisterChannelAddDfxTaskInfo(channelHandle));
            if (addChannelRemoteRankIdCallback_) {
                addChannelRemoteRankIdCallback_(channelHandle, commParam->remoteRankList[index]);
            }
        } else {
            channelHandle = channelList[index];
            if (!transportMap_.count(channelHandle)) {
                HCCL_ERROR("[ChannelAicpuMgr][%s] fail, resType[%d], current ChannelHandle nullptr", __func__, resType);
                return HCCL_E_PARA;
            }
            CHK_RET(ResumePackData(dataVec[resType].data, channelHandle));
        }

        HCCL_INFO("[ChannelAicpuMgr][%s] index[%u], currentSrcAddr[%p], channelSizeAddr[%p], channelHandle[0x%llx]",
            __func__, index, currentSrcAddr, commParam->channelSizeAddr, channelHandle);
    }

    return HCCL_SUCCESS;
}

HcclResult ChannelAicpuMgr::ParsePackData(std::vector<char> &data, ChannelHandle &handle)
{
    HCCL_DEBUG("[ChannelAicpuMgr][%s] data: ptr[%p], size[%u]", __func__, data.data(), data.size());
    Hccl::BinaryStream binaryStream(data);

    std::vector<char> transpUniqueId;
    binaryStream >> transpUniqueId;

    Hccl::BinaryStream binaryStreamForType(transpUniqueId);
    u32 transType;
    binaryStreamForType >> transType;
    HCCL_INFO("[ChannelAicpuMgr][ParsePackData] transType[%u]", transType);
    if (transType == Hccl::TransportType::UB) {
        std::unique_ptr<Hccl::UbTransportLiteImpl> ubTransportLiteImpl;
        EXCEPTION_CATCH((ubTransportLiteImpl = std::make_unique<Hccl::UbTransportLiteImpl>(transpUniqueId)),
            return HCCL_E_PTR);
        CHK_SMART_PTR_NULL(ubTransportLiteImpl);
        ubTransportLiteImpl->SetTaskExceptionEnable(hcomm::GetTaskExceptionEnable());
        handle = reinterpret_cast<uint64_t>(ubTransportLiteImpl.get());
        transportMap_.insert({handle, std::move(ubTransportLiteImpl)});
    } else if (transType == Hccl::TransportType::P2P) {
        std::unique_ptr<Hccl::P2PTransportLiteImpl> p2pTransportLiteImpl;
        EXCEPTION_CATCH((p2pTransportLiteImpl = std::make_unique<Hccl::P2PTransportLiteImpl>(transpUniqueId)),
            return HCCL_E_PTR);
        CHK_SMART_PTR_NULL(p2pTransportLiteImpl);
        handle = reinterpret_cast<uint64_t>(p2pTransportLiteImpl.get());
        transportMap_.insert({handle, std::move(p2pTransportLiteImpl)});
    } else if (transType == Hccl::TransportType::ROCE) {
        std::unique_ptr<Hccl::RoceTransportLiteImpl> roceTransportLiteImpl;
        EXCEPTION_CATCH((roceTransportLiteImpl = std::make_unique<Hccl::RoceTransportLiteImpl>(transpUniqueId)),
            return HCCL_E_PTR);
        CHK_SMART_PTR_NULL(roceTransportLiteImpl);
        handle = reinterpret_cast<uint64_t>(roceTransportLiteImpl.get());
        transportMap_.insert({handle, std::move(roceTransportLiteImpl)});
    } else {
        HCCL_ERROR("[ChannelAicpuMgr][ParsePackData] unsupported transportType[%u]", transType);
        return HCCL_E_INTERNAL;
    }

    return HCCL_SUCCESS;
}

HcclResult ChannelAicpuMgr::ResumePackData(std::vector<char> &data, ChannelHandle &handle)
{
    Hccl::BinaryStream binaryStream(data);
    std::vector<char> transpUniqueId;
    binaryStream >> transpUniqueId;

    auto& transPortPtr = transportMap_[handle];
    auto* ubTransport = dynamic_cast<Hccl::UbTransportLiteImpl*>(transPortPtr.get());
    CHK_PTR_NULL(ubTransport);
    CHK_RET(ubTransport->Resume(transpUniqueId));
    return HCCL_SUCCESS;
}

HcclResult ChannelAicpuMgr::RegisterChannelAddDfxTaskInfo(ChannelHandle channel)
{
    if (dfxCallback_) {
        int hert = HcommChannelRegisterDfx(channel, dfxCallback_);
        return static_cast<HcclResult>(hert);
    }
    return HCCL_SUCCESS;
}

HcclResult ChannelAicpuMgr::Clean()
{
    for (auto& transPort : transportMap_) {
        auto* ubTransport = dynamic_cast<Hccl::UbTransportLiteImpl*>(transPort.second.get());
        if (ubTransport != nullptr) {
            CHK_RET(ubTransport->Clean());
        }
    }
    HCCL_INFO("ChannelAicpuMgr::Clean() finished");
    return HCCL_SUCCESS;
}
