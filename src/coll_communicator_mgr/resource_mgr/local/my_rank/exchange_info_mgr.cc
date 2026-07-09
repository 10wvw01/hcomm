/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "exchange_info_mgr.h"
#include "env_config/env_config.h"
#include "hcomm_res_defs.h"
#include "comm_engine_utils.h"

namespace hccl {
ExchangeInfoMgr::ExchangeInfoMgr()
{
}

ExchangeInfoMgr::~ExchangeInfoMgr()
{
    HCCL_INFO("[ExchangeInfoMgr][~ExchangeInfoMgr] CollCommConfigConsistency deinit");
}

HcclResult ExchangeInfoMgr::BatchExchangeAndCheckConsistency(
    const HcclChannelDesc* channelDescs,
    const std::vector<HcommChannelDesc> &hcommDescs,
    uint32_t channelNum,
    CollCommConfigConsistency &collCommConfigConsistency,
    CommEngine engine)
{
    std::vector<Hccl::Socket*> sockets;
    std::vector<u32> remoteRanks;

    if (channelNum == 0) {
        HCCL_INFO("[BatchExchangeAndCheckConsistency] channelNum is 0.");
        return HCCL_SUCCESS;
    }

    for (uint32_t i = 0; i < channelNum; i++) {
        u32 remoteRank = channelDescs[i].remoteRank;
        HcommSocket rawSocket = hcommDescs[i].socket;
        Hccl::Socket *socket = static_cast<Hccl::Socket *>(rawSocket);
        CHK_PRT_RET(socket == nullptr,
            HCCL_ERROR("[BatchExchangeAndCheckConsistency] socket is null for channel[%u] remoteRank[%u].",
                i, remoteRank),
            HCCL_E_INTERNAL);
        sockets.push_back(socket);
        remoteRanks.push_back(remoteRank);
    }

    bool isHostLoc = (channelDescs[0].localEndpoint.loc.locType == ENDPOINT_LOC_TYPE_HOST);
    HCCL_INFO("[BatchExchangeAndCheckConsistency] isHostLoc[%d], engine[%s]", isHostLoc,
        GetEnumToString(GetCommEngineStatusStrMap(), engine).c_str());

    u32 localExchangeInfoLen = collCommConfigConsistency.GetExchangeInfoLen();
    if (localExchangeInfoLen == 0) {
        HCCL_INFO("[BatchExchangeAndCheckConsistency] localExchangeInfoLen is 0.");
        return HCCL_SUCCESS;
    } else {
        CHK_RET(PrepareExchangeData(collCommConfigConsistency));
        std::vector<CheckFrameV2> remoteFrames;
        remoteFrames.resize(channelNum);
        if (isHostLoc && engine == COMM_ENGINE_CPU) {
            CHK_RET(BatchExchangeUserInfos(sockets, remoteRanks, collCommConfigConsistency, false, remoteFrames));
        } else {
            CHK_RET(BatchExchangeUserInfos(sockets, remoteRanks, collCommConfigConsistency, true, remoteFrames));
        }
        s32 deviceLogicId = 0;
        hrtGetDeviceRefresh(&deviceLogicId);
        auto &checker = RankConsistencyCheckerV2::GetInstance(deviceLogicId);
        CheckFrameV2 localFrame;
        CHK_RET(checker.GenerateCheckFrameV2(localFrame));
        for (u32 i = 0; i < channelNum; i++) {
            CHK_RET(checker.CompareCheckFrameV2(localFrame,
                remoteFrames[i]));
        }
        HCCL_INFO("[BatchExchangeAndCheckConsistency] hcomm compare check suc.");
    }

    CHK_RET(collCommConfigConsistency.ResetExchangeInfo());
    return HCCL_SUCCESS;
}

HcclResult ExchangeInfoMgr::PrepareExchangeData(CollCommConfigConsistency &collCommConfigConsistency)
{
    memset_s(exchangeData_, sizeof(exchangeData_), 0, sizeof(exchangeData_));

    // ====== 打包Hcomm侧参数信息 ======
    s32 deviceLogicId = 0;
    hrtGetDeviceRefresh(&deviceLogicId);
    auto &checker = RankConsistencyCheckerV2::GetInstance(deviceLogicId);
    u32 frameLenV2 = checker.GetCheckFrameLengthV2();
    CheckFrameV2 localFrame;
    CHK_RET(checker.GenerateCheckFrameV2(localFrame));
    u32 offset = 0;
    CHK_SAFETY_FUNC_RET(memcpy_s(exchangeData_ + offset, sizeof(exchangeData_) - offset,
        &frameLenV2, sizeof(frameLenV2)));
    offset += sizeof(frameLenV2);
    CHK_SAFETY_FUNC_RET(memcpy_s(exchangeData_ + offset, sizeof(exchangeData_) - offset,
        &localFrame, frameLenV2));
    offset += frameLenV2;

    // ====== 打包Hccl侧参数信息 ======
    u32 localExchangeInfoLen = collCommConfigConsistency.GetExchangeInfoLen();
    std::vector<u8> exchangeBuf;
    collCommConfigConsistency.GetExchangeInfoBuf(exchangeBuf);
    CHK_SAFETY_FUNC_RET(memcpy_s(exchangeData_ + offset, sizeof(exchangeData_) - offset,
        &localExchangeInfoLen, sizeof(localExchangeInfoLen)));
    offset += sizeof(localExchangeInfoLen);
    if (localExchangeInfoLen > 0) {
        CHK_SAFETY_FUNC_RET(memcpy_s(exchangeData_ + offset, sizeof(exchangeData_) - offset,
            exchangeBuf.data(), localExchangeInfoLen));
    }

    return HCCL_SUCCESS;
}

HcclResult ExchangeInfoMgr::BatchExchangeUserInfos(
    const std::vector<Hccl::Socket*> &sockets,
    const std::vector<u32> &remoteRanks,
    CollCommConfigConsistency &collCommConfigConsistency,
    bool isAsync,
    std::vector<CheckFrameV2> &remoteFrames)
{
    std::vector<std::vector<u8>> remoteUserDatas(sockets.size());
    // 确保 Socket 连接完成
    CHK_RET(WaitAllAsyncComplete(sockets, remoteRanks));
    if (!isAsync) {
        // 使用 Socket 同步收发接口
        for (u32 i = 0; i < sockets.size(); i++) {
            sockets[i]->Send(exchangeData_, MAX_EXCHANGE_DATA_LEN_HDC);
            remoteUserDatas[i].resize(MAX_EXCHANGE_DATA_LEN_HDC, 0);
            sockets[i]->Recv(remoteUserDatas[i].data(), MAX_EXCHANGE_DATA_LEN_HDC);
        }
    } else {
        // 建链串行，统一先发后收
        for (u32 i = 0; i < sockets.size(); i++) {
            sockets[i]->SendAsync(exchangeData_, MAX_EXCHANGE_DATA_LEN_HDC);
        }
        CHK_RET(WaitAllAsyncComplete(sockets, remoteRanks));
        for (u32 i = 0; i < sockets.size(); i++) {
            remoteUserDatas[i].resize(MAX_EXCHANGE_DATA_LEN_HDC, 0);
            sockets[i]->RecvAsync(remoteUserDatas[i].data(), MAX_EXCHANGE_DATA_LEN_HDC);
        }
        CHK_RET(WaitAllAsyncComplete(sockets, remoteRanks));
    }

    for (u32 i = 0; i < sockets.size(); i++) {
        const u8 *data = remoteUserDatas[i].data();
        u32 offset = 0;
        // 存储Hcomm参数信息
        u32 hcommFrameLen;
        CHK_SAFETY_FUNC_RET(memcpy_s(&hcommFrameLen, sizeof(hcommFrameLen), data + offset, sizeof(hcommFrameLen)));
        offset += sizeof(hcommFrameLen);
        CHK_PRT_RET(hcommFrameLen != sizeof(CheckFrameV2),
            HCCL_ERROR("[BatchExchangeUserInfos] hcommFrameLen[%u] != sizeof(CheckFrameV2)[%zu]",
                hcommFrameLen, sizeof(CheckFrameV2)),
            HCCL_E_INTERNAL);
        CHK_SAFETY_FUNC_RET(memcpy_s(&remoteFrames[i], sizeof(CheckFrameV2), data + offset, hcommFrameLen));
        offset += hcommFrameLen;
        // 存储Hccl参数信息
        u32 hcclInfoSize;
        CHK_SAFETY_FUNC_RET(memcpy_s(&hcclInfoSize, sizeof(hcclInfoSize), data + offset, sizeof(hcclInfoSize)));
        offset += sizeof(hcclInfoSize);
        std::vector<u8> remoteExchangeInfo(data + offset, data + offset + hcclInfoSize);
        if (hcclInfoSize > 0 && !remoteExchangeInfo.empty()) {
            CHK_RET(collCommConfigConsistency.StoreRemoteExchangeInfo(remoteRanks[i], remoteExchangeInfo));
        }
    }

    HCCL_INFO("[BatchExchangeUserInfos] suc.");
    return HCCL_SUCCESS;
}

HcclResult ExchangeInfoMgr::WaitAllAsyncComplete(
    const std::vector<Hccl::Socket*> &sockets,
    const std::vector<u32> &remoteRanks) const
{
    auto timeout = std::chrono::seconds(Hccl::EnvConfig::GetInstance().GetSocketConfig().GetLinkTimeOut());
    auto startTime = std::chrono::steady_clock::now();
    std::vector<bool> done(sockets.size(), false);
    uint32_t doneCount = 0;

    while (doneCount < sockets.size()) {
        for (size_t i = 0; i < sockets.size(); i++) {
            if (done[i]) {
                continue;
            }
            Hccl::SocketStatus status = sockets[i]->GetAsyncStatus();
            if (status == Hccl::SocketStatus::OK) {
                done[i] = true;
                doneCount++;
                continue;
            }
            if (status == Hccl::SocketStatus::TIMEOUT) {
                auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - startTime).count();
                HCCL_ERROR("[WaitAllAsyncComplete] socket timeout for remoteRank[%u], elapsed[%lld]ms.",
                    remoteRanks[i], elapsed);
                return HCCL_E_TIMEOUT;
            }
        }
        if ((std::chrono::steady_clock::now() - startTime) >= timeout) {
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - startTime).count();
            for (size_t i = 0; i < sockets.size(); i++) {
                if (!done[i]) {
                    HCCL_ERROR("[WaitAllAsyncComplete] wall-clock timeout for remoteRank[%u], elapsed[%lld]ms.",
                        remoteRanks[i], elapsed);
                }
            }
            return HCCL_E_TIMEOUT;
        }
    }

    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - startTime).count();
    HCCL_INFO("[WaitAllAsyncComplete] all[%zu] sockets completed, elapsed[%lld]ms.",
        sockets.size(), elapsed);
    return HCCL_SUCCESS;
}

}
