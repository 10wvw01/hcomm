/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "tp_qos.h"

#include <arpa/inet.h>
#include <cctype>
#include <string>
#include <vector>

#include "log.h"
#include "hccp.h"
#include "hccp_async_ctx.h"
#include "hccp_ctx.h"
#include "network_api_exception.h"
#include "securec.h"

namespace Hccl {

namespace {

static bool ParseDscpFromCfgByQos(const std::string &cfg, uint8_t qos, uint8_t &dscpOut)
{
    constexpr size_t initialReserveSize = 32;
    std::vector<uint32_t> nums;
    nums.reserve(initialReserveSize);
    uint32_t cur = 0;
    bool inNum = false;
    for (char ch : cfg) {
        if (std::isdigit(static_cast<unsigned char>(ch)) != 0) {
            cur = cur * 10U + static_cast<uint32_t>(ch - '0');
            inNum = true;
            continue;
        }
        if (inNum) {
            nums.push_back(cur);
            cur = 0;
            inNum = false;
        }
    }
    if (inNum) {
        nums.push_back(cur);
    }

    if (nums.empty()) {
        return false;
    }

    if (nums.size() > static_cast<size_t>(qos)) {
        const uint32_t dscp = nums[qos];
        if (dscp <= 63U) {
            dscpOut = static_cast<uint8_t>(dscp);
            return true;
        }
    }

    constexpr size_t pairStep = 2;
    for (size_t i = 0; i + 1 < nums.size(); i += pairStep) {
        if (nums[i] == qos && nums[i + 1] <= 63U) {
            dscpOut = static_cast<uint8_t>(nums[i + 1]);
            return true;
        }
    }
    return false;
}

static HcclResult SetTpAttrAsync(RdmaHandle ctxHandle, uint64_t tpHandle, uint32_t attrBitmap, struct TpAttr &attr,
    const char *logTag)
{
    RequestHandle reqHandle = 0;
    try {
        const HcclResult hret = HrtRaSetTpAttrAsync(ctxHandle, tpHandle, attrBitmap, attr, reqHandle);
        if (hret != HcclResult::HCCL_SUCCESS) {
            HCCL_ERROR("[%s] HrtRaSetTpAttrAsync failed hcclRet[%d] tpHandle[%llu].", logTag, static_cast<int>(hret),
                tpHandle);
        }
        return hret;
    } catch (const NetworkApiException &ex) {
        HCCL_ERROR("[%s] HrtRaSetTpAttrAsync exception: %s tpHandle[%llu].", logTag, ex.what(), tpHandle);
        return HcclResult::HCCL_E_NETWORK;
    }
}

static HcclResult SetTpAttrSync(RdmaHandle ctxHandle, uint64_t tpHandle, uint32_t attrBitmap, struct TpAttr &attr,
    const char *logTag)
{
    const s32 ret = RaCtxSetTpAttr(ctxHandle, tpHandle, attrBitmap, &attr);
    if (ret != 0) {
        HCCL_ERROR("[%s] RaCtxSetTpAttr failed ret[%d] tpHandle[%llu] attrBitmap[0x%x].", logTag, ret, tpHandle,
            attrBitmap);
        return HcclResult::HCCL_E_NETWORK;
    }
    return HcclResult::HCCL_SUCCESS;
}

static HcclResult SetTpAttrByPath(const bool isSync, RdmaHandle ctxHandle, uint64_t tpHandle, uint32_t attrBitmap,
    struct TpAttr &attr, const char *logTag)
{
    if (isSync) {
        return SetTpAttrSync(ctxHandle, tpHandle, attrBitmap, attr, logTag);
    }
    return SetTpAttrAsync(ctxHandle, tpHandle, attrBitmap, attr, logTag);
}

} // namespace

HcclResult TpQosIpv4ToIpArray(const char *ipv4Str, uint8_t ipArr[16U])
{
    if (ipv4Str == nullptr || ipArr == nullptr) {
        return HcclResult::HCCL_E_PARA;
    }
    struct in_addr addr {};
    if (inet_pton(AF_INET, ipv4Str, &addr) != 1) {
        return HcclResult::HCCL_E_PARA;
    }
    if (memset_s(ipArr, 16U, 0, 16U) != EOK) {
        return HcclResult::HCCL_E_INTERNAL;
    }
    const uint32_t ipNet = addr.s_addr;
    ipArr[12] = static_cast<uint8_t>(ipNet & 0xFFU);
    ipArr[13] = static_cast<uint8_t>((ipNet >> 8U) & 0xFFU);
    ipArr[14] = static_cast<uint8_t>((ipNet >> 16U) & 0xFFU);
    ipArr[15] = static_cast<uint8_t>((ipNet >> 24U) & 0xFFU);
    return HcclResult::HCCL_SUCCESS;
}

HcclResult TpQosCommitMappedSlToTpAttr(const bool isSync, RdmaHandle rdmaHandle, uint64_t tpHandle,
    const uint32_t mappedSl, const char *logTag)
{
    if (tpHandle == 0U) {
        HCCL_ERROR("[%s][CommitMappedSlToTpAttr] tpHandle is 0", logTag);
        return HcclResult::HCCL_E_INTERNAL;
    }
    if (!rdmaHandle) {
        HCCL_ERROR("[%s][CommitMappedSlToTpAttr] rdmaHandle is null tpHandle[%llu]", logTag, tpHandle);
        return HcclResult::HCCL_E_INTERNAL;
    }
    struct TpAttr tpSlAttr {};
    tpSlAttr.sl = static_cast<uint8_t>(mappedSl & 0xFU);
    return SetTpAttrByPath(isSync, rdmaHandle, tpHandle, kTpQosAttrBitmapSl, tpSlAttr, logTag);
}

HcclResult TpQosCommitUboeNetAttrsToTpAttr(const bool isSync, RdmaHandle rdmaHandle, uint64_t tpHandle,
    const struct TpAttr &tpAttr, const IpAddress &locIpv4Addr, const IpAddress &rmtIpv4Addr, const bool setDscp,
    const uint8_t dscp, const char *logTag)
{
    if (tpHandle == 0U || !rdmaHandle) {
        return HcclResult::HCCL_E_INTERNAL;
    }
    struct TpAttr netAttr = tpAttr;
    const std::string localIp = locIpv4Addr.GetIpStr();
    const std::string rmtIp = rmtIpv4Addr.GetIpStr();
    CHK_RET(TpQosIpv4ToIpArray(localIp.c_str(), netAttr.sip));
    CHK_RET(TpQosIpv4ToIpArray(rmtIp.c_str(), netAttr.dip));
    if (setDscp) {
        netAttr.dscp = static_cast<uint8_t>(dscp & 0x3FU);
    }
    HCCL_INFO("[%s][CommitUboeNetAttrsToTpAttr] tpHandle[%llu] localIpv4[%s] rmtIpv4[%s] setDscp[%d] "
              "dscp[%u] attrBitmap[0x%x].",
        logTag, tpHandle, localIp.c_str(), rmtIp.c_str(), static_cast<int>(setDscp),
        static_cast<unsigned>(netAttr.dscp & 0x3FU), kTpQosAttrBitmapUboeNet);
    return SetTpAttrByPath(isSync, rdmaHandle, tpHandle, kTpQosAttrBitmapUboeNet, netAttr, logTag);
}

bool TpQosGetDscpByQosFromHccnCfg(const uint32_t devPhyId, uint8_t qos, uint8_t &dscpOut)
{
    struct RaInfo info {};
    info.mode = NETWORK_OFFLINE;
    info.phyId = devPhyId;

    constexpr unsigned int kCfgBufLen = 2048U;
    std::vector<char> value(kCfgBufLen, 0);
    unsigned int valueLen = kCfgBufLen;
    const int ret = RaGetHccnCfg(&info, HCCN_CFG_QOS_DSCP, value.data(), &valueLen);
    unsigned int logLen = valueLen;
    if (logLen > kCfgBufLen) {
        logLen = kCfgBufLen;
    }
    const std::string cfgLog(value.data(), logLen);
    HCCL_INFO("[TpQos][%s] RaGetHccnCfg ret[%d] phyId[%u] valueLen[%u] qos_dscp[%s].", __func__, ret, devPhyId,
        valueLen, cfgLog.c_str());
    if (ret != 0 || valueLen == 0U) {
        return false;
    }
    if (valueLen > kCfgBufLen) {
        valueLen = kCfgBufLen;
    }
    const std::string cfg(value.data(), valueLen);
    return ParseDscpFromCfgByQos(cfg, qos, dscpOut);
}

} // namespace Hccl
