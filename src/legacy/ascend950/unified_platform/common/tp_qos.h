/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCCL_TP_QOS_H
#define HCCL_TP_QOS_H

#include <cstdint>

#include "hccl_types.h"
#include "hccp_tp.h"
#include "orion_adapter_hccp.h"

namespace Hccl {

constexpr uint32_t kTpQosAttrBitmapSl = (1U << 10U);
constexpr uint32_t kTpQosAttrBitmapUboeNet = 0x1FCU;

/// IPv4 点分十进制 → TpAttr.sip/dip 用的 16 字节数组（IPv4-mapped IPv6 布局）
HcclResult TpQosIpv4ToIpArray(const char *ipv4Str, uint8_t ipArr[16U]);

/// 将 QoS/SL 策略映射得到的 SL 写回 TP
HcclResult TpQosCommitMappedSlToTpAttr(bool isSync, RdmaHandle rdmaHandle, uint64_t tpHandle, uint32_t mappedSl,
    const char *logTag = "TpQos");

/// UBOE SetTpAttr：sip/dip（及可选 dscp），bitmap kTpQosAttrBitmapUboeNet
HcclResult TpQosCommitUboeNetAttrsToTpAttr(bool isSync, RdmaHandle rdmaHandle, uint64_t tpHandle,
    const struct TpAttr &tpAttr, const IpAddress &locIpv4Addr, const IpAddress &rmtIpv4Addr, bool setDscp,
    uint8_t dscp, const char *logTag = "TpQos");

/// 从 HCCN_CFG_QOS_DSCP 配置中按 qos 解析 DSCP 值
bool TpQosGetDscpByQosFromHccnCfg(uint32_t devPhyId, uint8_t qos, uint8_t &dscpOut);

} // namespace Hccl

#endif // HCCL_TP_QOS_H
