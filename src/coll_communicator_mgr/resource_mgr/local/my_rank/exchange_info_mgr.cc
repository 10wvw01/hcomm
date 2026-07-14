#include "exchange_info_mgr.h"
#include "env_config/env_config.h"
#include "rank_consistency_checker_v2.h"
#include "hcomm_res_defs.h"
#include "adapter_rts_common.h"
#include <chrono>

namespace hccl {
ExchangeInfoMgr::ExchangeInfoMgr()
{
}

ExchangeInfoMgr::~ExchangeInfoMgr()
{
    HCCL_INFO("[ExchangeInfoMgr][~ExchangeInfoMgr] CollCommConfigConsistency deinit");
}

HcclResult ExchangeInfoMgr::PackExchangeInfo(std::vector<u8> &packedBuf,
    CollCommConfigConsistency &collCommConfigConsistency)
{
    packedBuf.clear();

    s32 deviceLogicId = 0;
    (void)hrtGetDeviceRefresh(&deviceLogicId);
    CheckFrameV2 frame;
    CHK_RET(RankConsistencyCheckerV2::GetInstance(deviceLogicId).GenerateCheckFrameV2(frame));

    const u8 *framePtr = reinterpret_cast<const u8 *>(&frame);
    packedBuf.insert(packedBuf.end(), framePtr, framePtr + sizeof(frame));

    std::vector<u8> hcclBuf;
    collCommConfigConsistency.GetExchangeInfoBuf(hcclBuf);
    if (!hcclBuf.empty()) {
        packedBuf.insert(packedBuf.end(), hcclBuf.begin(), hcclBuf.end());
    }

    HCCL_DEBUG("[PackExchangeInfo] pack size[%zu] (CheckFrameV2[%zu] + Hccl[%zu]).",
        packedBuf.size(), sizeof(CheckFrameV2), hcclBuf.size());
    return HCCL_SUCCESS;
}

HcclResult ExchangeInfoMgr::BatchExchangeFixedData(
    const std::vector<ChannelHandle> &handles,
    bool isSend,
    const std::vector<u8> &dataList,
    std::vector<std::vector<u8>> &recvDataList,
    const std::vector<u32> &rankIds)
{
    HCCL_INFO("[BatchExchangeFixedData] start %s, channelNum[%zu], len[%u].",
        isSend ? "Send" : "Recv", handles.size(), static_cast<u32>(dataList.size()));
    auto startTime = std::chrono::steady_clock::now();
    auto timeout = std::chrono::seconds(
        Hccl::EnvConfig::GetInstance().GetSocketConfig().GetLinkTimeOut());

    // 阶段一：先全量发起 async 操作
    for (size_t i = 0; i < handles.size(); i++) {
        const u8 *buf = isSend ? dataList.data() : recvDataList[i].data();
        u32 len = static_cast<u32>(isSend ? dataList.size() : recvDataList[i].size());
        CHK_RET(hcomm::ChannelProcess::ExchangeFixedData(handles[i], buf, len, isSend));
    }
    HCCL_DEBUG("[BatchExchangeFixedData] %s all kicked off.", isSend ? "Send" : "Recv");

    // 阶段二：轮询所有 socket 直到全部完成或超时
    std::vector<bool> done(handles.size(), false);
    uint32_t doneCount = 0;
    while (doneCount < handles.size()) {
        auto elapsed = std::chrono::steady_clock::now() - startTime;
        if (elapsed >= timeout) {
            for (size_t i = 0; i < handles.size(); i++) {
                if (!done[i]) {
                    HCCL_ERROR("[BatchExchangeFixedData] wall-clock timeout for remoteRank[%u].",
                        rankIds[i]);
                }
            }
            return HCCL_E_TIMEOUT;
        }

        for (size_t i = 0; i < handles.size(); i++) {
            if (done[i]) {
                continue;
            }
            HcclResult ret = hcomm::ChannelProcess::CheckAsyncStatus(handles[i]);
            if (ret == HCCL_E_TIMEOUT) {
                HCCL_ERROR("[BatchExchangeFixedData] socket timeout for remoteRank[%u].",
                    rankIds[i]);
                return HCCL_E_TIMEOUT;
            }
            if (ret == HCCL_SUCCESS) {
                done[i] = true;
                doneCount++;
                HCCL_DEBUG("[BatchExchangeFixedData] %s done for handle[%zu], remoteRank[%u].",
                    isSend ? "Send" : "Recv", i, rankIds[i]);
            }
        }
    }

    HCCL_INFO("[BatchExchangeFixedData] %s all[%zu] channels done, elapsed[%lld]ms.",
        isSend ? "Send" : "Recv", handles.size(),
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - startTime).count());
    return HCCL_SUCCESS;
}

HcclResult ExchangeInfoMgr::ParseAndCompare(
    const std::vector<std::vector<u8>> &remoteBufs,
    const std::vector<u32> &rankIds,
    CollCommConfigConsistency &collCommConfigConsistency)
{
    u32 consumedLen = sizeof(CheckFrameV2);

    s32 deviceLogicId = 0;
    (void)hrtGetDeviceRefresh(&deviceLogicId);

    for (size_t i = 0; i < remoteBufs.size(); i++) {
        if (remoteBufs[i].size() < consumedLen) {
            HCCL_ERROR("[ParseAndCompare] remoteBuf[%zu] size[%zu] < CheckFrameV2[%u].",
                i, remoteBufs[i].size(), consumedLen);
            return HCCL_E_INTERNAL;
        }

        CheckFrameV2 localFrame;
        CHK_RET(RankConsistencyCheckerV2::GetInstance(deviceLogicId).GenerateCheckFrameV2(localFrame));
        CheckFrameV2 remoteFrame;
        s32 sRet = memcpy_s(&remoteFrame, sizeof(remoteFrame),
            remoteBufs[i].data(), sizeof(remoteFrame));
        CHK_PRT_RET(sRet != EOK,
            HCCL_ERROR("[ParseAndCompare] memcpy_s failed."), HCCL_E_INTERNAL);
        CHK_RET(RankConsistencyCheckerV2::GetInstance(deviceLogicId).CompareCheckFrameV2(localFrame, remoteFrame));
        HCCL_DEBUG("[ParseAndCompare] check success for remoteRank[%u].", rankIds[i]);

        u32 hcclLen = (exchangeDataLen_ > consumedLen) ? (exchangeDataLen_ - consumedLen) : 0;
        if (hcclLen > 0 && remoteBufs[i].size() >= consumedLen + hcclLen) {
            std::vector<u8> hcclRemote(remoteBufs[i].begin() + consumedLen,
                remoteBufs[i].begin() + consumedLen + hcclLen);
            CHK_RET(collCommConfigConsistency.StoreRemoteExchangeInfo(rankIds[i], hcclRemote));
        }
    }

    HCCL_INFO("[ParseAndCompare] all[%zu] channels parsed and compared successfully.",
        remoteBufs.size());
    return HCCL_SUCCESS;
}

HcclResult ExchangeInfoMgr::BatchExchangeAndCheckConsistency(
    uint32_t channelNum,
    ChannelHandle *channels,
    const std::vector<u32> &rankIds,
    CollCommConfigConsistency &collCommConfigConsistency)
{
    if (channelNum == 0) {
        HCCL_INFO("[BatchExchangeAndCheckConsistency] channelNum is 0.");
        return HCCL_SUCCESS;
    }

    auto startTime = std::chrono::steady_clock::now();
    HCCL_INFO("[BatchExchangeAndCheckConsistency] enter, channelNum[%u].", channelNum);

    std::vector<u8> packedBuf;
    CHK_RET(PackExchangeInfo(packedBuf, collCommConfigConsistency));
    exchangeDataLen_ = static_cast<u32>(packedBuf.size());

    std::vector<ChannelHandle> handles(channels, channels + channelNum);

    std::vector<std::vector<u8>> recvBufs(channelNum,
        std::vector<u8>(exchangeDataLen_, 0));

    CHK_RET(BatchExchangeFixedData(handles, true, packedBuf, recvBufs, rankIds));

    CHK_RET(BatchExchangeFixedData(handles, false, packedBuf, recvBufs, rankIds));

    CHK_RET(ParseAndCompare(recvBufs, rankIds, collCommConfigConsistency));

    CHK_RET(collCommConfigConsistency.ResetExchangeInfo());

    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - startTime).count();
    HCCL_INFO("[BatchExchangeAndCheckConsistency] done, channelNum[%u], elapsed[%lld]ms.",
        channelNum, elapsed);
    return HCCL_SUCCESS;
}
} // namespace hccl
