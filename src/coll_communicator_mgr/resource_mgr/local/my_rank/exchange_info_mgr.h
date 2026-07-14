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
#include "socket/socket.h"
#include "channel_process.h"

namespace hccl {
class ExchangeInfoMgr {
public:
    ExchangeInfoMgr();
    ~ExchangeInfoMgr();

    HcclResult BatchExchangeAndCheckConsistency(
        uint32_t channelNum,
        ChannelHandle *channels,
        const std::vector<u32> &rankIds,
        CollCommConfigConsistency &collCommConfigConsistency);

private:
    HcclResult PackExchangeInfo(std::vector<u8> &packedBuf,
        CollCommConfigConsistency &collCommConfigConsistency);

    HcclResult BatchExchangeFixedData(
        const std::vector<ChannelHandle> &handles,
        bool isSend,
        const std::vector<u8> &dataList,
        std::vector<std::vector<u8>> &recvDataList,
        const std::vector<u32> &rankIds);

    HcclResult ParseAndCompare(
        const std::vector<std::vector<u8>> &remoteBufs,
        const std::vector<u32> &rankIds,
        CollCommConfigConsistency &collCommConfigConsistency);

    u32 exchangeDataLen_{0};
};
} // namespace hccl
#endif // EXCHANGE_INFO_MGR_H
