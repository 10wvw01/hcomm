#ifndef EXCHANGE_INFO_MGR_H
#define EXCHANGE_INFO_MGR_H

#include <string>
#include <vector>
#include "hccl/hccl_types.h"
#include "hccl/base.h"
#include "hccl/hccl_res.h"
#include "hcomm_res_defs.h"
#include "common.h"
#include "coll_comm_config_consistency.h"
#include "rank_consistency_checker_v2.h"
#include "channel_process.h"

namespace hccl {

enum class ExchangeStatus : uint8_t {
    START_EXCHANGE,
    SENDING,
    RECEIVING_HCOMM_SIZE,
    RECEIVING_HCOMM_DATA,
    RECEIVING_HCCL_SIZE,
    RECEIVING_HCCL_DATA,
    END_EXCHANGE
};

class ExchangeInfoMgr {
public:
    ExchangeInfoMgr();
    ~ExchangeInfoMgr();

    HcclResult BatchExchangeAndCheckConsistency(
        uint32_t channelNum,
        const ChannelHandle *channels,
        const uint32_t *rankIds,
        CollCommConfigConsistency &collCommConfigConsistency);

private:
    HcclResult PackExchangeInfo(std::vector<u8> &packedBuf,
        CollCommConfigConsistency &collCommConfigConsistency);

    HcclResult BatchExchangePackedDatas(
        std::vector<u8> &packedSendBuf,
        uint32_t &endCount,
        std::vector<ExchangeStatus> &statusList,
        std::vector<uint32_t> &remoteHcommSize,
        std::vector<uint32_t> &remoteHcclSize,
        std::vector<std::vector<u8>> &remoteHcommData,
        std::vector<std::vector<u8>> &remoteHcclData);

    HcclResult ProcessRemoteExchangeInfos(
        const std::vector<std::vector<u8>> &remoteHcommData,
        std::vector<std::vector<u8>> &remoteHcclData,
        CollCommConfigConsistency &collCommConfigConsistency);

    uint32_t channelNum_{0};
    const ChannelHandle *channels_{nullptr};
    const uint32_t *rankIds_{nullptr};
    uint32_t localHcommSize_{sizeof(CheckFrameV2)};
    uint32_t localHcclSize_{0};
};
} // namespace hccl
#endif // EXCHANGE_INFO_MGR_H
