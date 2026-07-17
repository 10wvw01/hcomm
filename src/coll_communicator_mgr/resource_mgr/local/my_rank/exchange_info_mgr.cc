#include "exchange_info_mgr.h"
#include "env_config/env_config.h"
#include "rank_consistency_checker_v2.h"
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

    std::vector<u8> hcclBuf;
    collCommConfigConsistency.GetExchangeInfoBuf(hcclBuf);

    uint32_t totalSize = sizeof(localHcommSize_) + sizeof(frame) + sizeof(localHcclSize_) + hcclBuf.size();
    packedBuf.resize(totalSize);

    uint32_t offset = 0;
    CHK_SAFETY_FUNC_RET(memcpy_s(packedBuf.data() + offset, totalSize - offset,
        &localHcommSize_, sizeof(localHcommSize_)));
    offset += sizeof(localHcommSize_);
    CHK_SAFETY_FUNC_RET(memcpy_s(packedBuf.data() + offset, totalSize - offset, &frame, sizeof(frame)));
    offset += sizeof(frame);
    CHK_SAFETY_FUNC_RET(memcpy_s(packedBuf.data() + offset, totalSize - offset,
        &localHcclSize_, sizeof(localHcclSize_)));
    offset += sizeof(localHcclSize_);
    if (!hcclBuf.empty()) {
        CHK_SAFETY_FUNC_RET(memcpy_s(packedBuf.data() + offset, totalSize - offset,
            hcclBuf.data(), hcclBuf.size()));
    }

    HCCL_DEBUG("[PackExchangeInfo] pack size[%zu] (remoteHcommSize[%u] + CheckFrameV2[%u] + remoteHcclSize[%u] + hccl[%u]).",
        packedBuf.size(), localHcommSize_, sizeof(CheckFrameV2), localHcclSize_, localHcclSize_);
    return HCCL_SUCCESS;
}

HcclResult ExchangeInfoMgr::BatchExchangeAndCheckConsistency(
    uint32_t channelNum,
    const ChannelHandle *channels,
    const uint32_t *rankIds,
    CollCommConfigConsistency &collCommConfigConsistency)
{
    if (channelNum == 0) {
        HCCL_RUN_WARNING("[BatchExchangeAndCheckConsistency] channelNum is 0.");
        return HCCL_SUCCESS;
    }

    localHcclSize_ = collCommConfigConsistency.GetExchangeInfoLen();
    if (localHcclSize_ == 0) {
        HCCL_RUN_WARNING("[BatchExchangeAndCheckConsistency] GetExchangeInfoLen is 0, skip exchange.");
        return HCCL_SUCCESS;
    }

    channelNum_ = channelNum;
    channels_ = channels;
    rankIds_ = rankIds;

    HCCL_INFO("[BatchExchangeAndCheckConsistency] enter, channelNum[%u].", channelNum_);

    std::vector<u8> packedSendBuf;
    CHK_RET(PackExchangeInfo(packedSendBuf, collCommConfigConsistency));

    std::vector<uint32_t> remoteHcommSize(channelNum_, 0);
    std::vector<uint32_t> remoteHcclSize(channelNum_, 0);
    std::vector<std::vector<u8>> remoteHcommData(channelNum_);
    std::vector<std::vector<u8>> remoteHcclData(channelNum_);

    uint32_t endCount = 0;
    std::vector<ExchangeStatus> statusList;
    statusList.resize(channelNum_, ExchangeStatus::START_EXCHANGE);

    auto startTime = std::chrono::steady_clock::now();
    auto timeout = std::chrono::seconds(
        Hccl::EnvConfig::GetInstance().GetSocketConfig().GetLinkTimeOut());

    while (endCount != channelNum_) {
        auto elapsed = std::chrono::steady_clock::now() - startTime;
        if (elapsed >= timeout) {
            for (uint32_t i = 0; i < channelNum_; i++) {
                if (statusList[i] != ExchangeStatus::END_EXCHANGE) {
                    HCCL_ERROR("[BatchExchangeAndCheckConsistency] wall-clock timeout for remoteRank[%u], "
                        "status[%d].", rankIds_[i], static_cast<int>(statusList[i]));
                }
            }
            return HCCL_E_TIMEOUT;
        }
        CHK_RET(BatchExchangePackedDatas(packedSendBuf, endCount, statusList,
            remoteHcommSize, remoteHcclSize, remoteHcommData, remoteHcclData));
    }

    CHK_RET(ProcessRemoteExchangeInfos(remoteHcommData, remoteHcclData, collCommConfigConsistency));
    CHK_RET(collCommConfigConsistency.ResetExchangeInfo());

    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - startTime).count();
    HCCL_INFO("[BatchExchangeAndCheckConsistency] done, channelNum[%u], elapsed[%lld]ms.",
        channelNum_, elapsed);
    return HCCL_SUCCESS;
}

HcclResult ExchangeInfoMgr::BatchExchangePackedDatas(
    std::vector<u8> &packedSendBuf,
    uint32_t &endCount,
    std::vector<ExchangeStatus> &statusList,
    std::vector<uint32_t> &remoteHcommSize,
    std::vector<uint32_t> &remoteHcclSize,
    std::vector<std::vector<u8>> &remoteHcommData,
    std::vector<std::vector<u8>> &remoteHcclData)
{
    for (uint32_t i = 0; i < channelNum_; i++) {
        HcclResult ret = hcomm::ChannelProcess::CheckAsyncStatus(channels_[i]);
        if (ret == HCCL_E_AGAIN) {
            continue;
        }
        CHK_RET(ret);

        switch (statusList[i]) {
            case ExchangeStatus::START_EXCHANGE:
                CHK_RET(hcomm::ChannelProcess::ExchangePackedData(channels_[i],
                    packedSendBuf.data(), static_cast<uint32_t>(packedSendBuf.size()), true));
                statusList[i] = ExchangeStatus::SENDING;
                break;

            case ExchangeStatus::SENDING:
                CHK_RET(hcomm::ChannelProcess::ExchangePackedData(channels_[i],
                    reinterpret_cast<u8 *>(&remoteHcommSize[i]), sizeof(uint32_t), false));
                statusList[i] = ExchangeStatus::RECEIVING_HCOMM_SIZE;
                break;

            case ExchangeStatus::RECEIVING_HCOMM_SIZE:
                if (remoteHcommSize[i] != localHcommSize_) {
                    HCCL_ERROR("[BatchExchangePackedDatas] remotekRank[%u] remoteHcommSize[%u] != local[%u].",
                        rankIds_[i], remoteHcommSize[i], localHcommSize_);
                    return HCCL_E_PARA;
                }
                remoteHcommData[i].resize(remoteHcommSize[i]);
                CHK_RET(hcomm::ChannelProcess::ExchangePackedData(channels_[i],
                    remoteHcommData[i].data(), remoteHcommSize[i], false));
                statusList[i] = ExchangeStatus::RECEIVING_HCOMM_DATA;
                break;

            case ExchangeStatus::RECEIVING_HCOMM_DATA:
                CHK_RET(hcomm::ChannelProcess::ExchangePackedData(channels_[i],
                    reinterpret_cast<u8 *>(&remoteHcclSize[i]), sizeof(uint32_t), false));
                statusList[i] = ExchangeStatus::RECEIVING_HCCL_SIZE;
                break;

            case ExchangeStatus::RECEIVING_HCCL_SIZE:
                if (remoteHcclSize[i] != localHcclSize_) {
                    HCCL_ERROR("[BatchExchangePackedDatas] remotekRank[%u] remoteHcclSize[%u] != local[%u].",
                        rankIds_[i], remoteHcclSize[i], localHcclSize_);
                    return HCCL_E_PARA;
                }
                remoteHcclData[i].resize(remoteHcclSize[i]);
                CHK_RET(hcomm::ChannelProcess::ExchangePackedData(channels_[i],
                    remoteHcclData[i].data(), remoteHcclSize[i], false));
                statusList[i] = ExchangeStatus::RECEIVING_HCCL_DATA;
                break;

            case ExchangeStatus::RECEIVING_HCCL_DATA:
                statusList[i] = ExchangeStatus::END_EXCHANGE;
                HCCL_DEBUG("[BatchExchangePackedDatas] channel[%u] done, remoteRank[%u], endCount[%u].",
                    i, rankIds_[i], endCount);
                break;

            case ExchangeStatus::END_EXCHANGE:
                endCount++;
                break;

            default:
                HCCL_ERROR("[BatchExchangePackedDatas] invalid status[%d] for channel[%u] remoteRank[%u].",
                    static_cast<int>(statusList[i]), i, rankIds_[i]);
                return HCCL_E_PARA;
        }
    }
    return HCCL_SUCCESS;
}

HcclResult ExchangeInfoMgr::ProcessRemoteExchangeInfos(
    const std::vector<std::vector<u8>> &remoteHcommData,
    std::vector<std::vector<u8>> &remoteHcclData,
    CollCommConfigConsistency &collCommConfigConsistency)
{
    s32 deviceLogicId = 0;
    (void)hrtGetDeviceRefresh(&deviceLogicId);

    for (uint32_t i = 0; i < channelNum_; i++) {
        CheckFrameV2 localFrame;
        CHK_RET(RankConsistencyCheckerV2::GetInstance(deviceLogicId).GenerateCheckFrameV2(localFrame));

        CheckFrameV2 remoteFrame;
        CHK_SAFETY_FUNC_RET(memcpy_s(&remoteFrame, sizeof(remoteFrame),
            remoteHcommData[i].data(), remoteHcommData[i].size()));

        CHK_RET(RankConsistencyCheckerV2::GetInstance(deviceLogicId).CompareCheckFrameV2(localFrame, remoteFrame));
        HCCL_DEBUG("[ProcessRemoteExchangeInfos] check success for remoteRank[%u].", rankIds_[i]);

        if (!remoteHcclData[i].empty()) {
            CHK_RET(collCommConfigConsistency.StoreRemoteExchangeInfo(rankIds_[i], remoteHcclData[i]));
        }
    }

    HCCL_INFO("[ProcessRemoteExchangeInfos] all[%u] channels compared and restored.", channelNum_);
    return HCCL_SUCCESS;
}
} // namespace hccl
