/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "rank_addr_utils.h"

#include <algorithm>

namespace {
bool IsSameRankAddr(const json &lhs, const json &rhs)
{
    return lhs.value("addr", "") == rhs.value("addr", "") && lhs.value("addr_type", "") == rhs.value("addr_type", "")
           && lhs.value("plane_id", "") == rhs.value("plane_id", "");
}
} // namespace

void AppendOrMergeRankAddr(json &rankAddrList, const json &addrEntry)
{
    auto iter = std::find_if(rankAddrList.begin(), rankAddrList.end(), [&addrEntry](const json &item) {
        return IsSameRankAddr(item, addrEntry);
    });
    if (iter == rankAddrList.end()) {
        rankAddrList.push_back(addrEntry);
        return;
    }

    auto &ports = (*iter)["ports"];
    for (const auto &port : addrEntry.value("ports", json::array())) {
        if (std::find(ports.begin(), ports.end(), port) == ports.end()) {
            ports.push_back(port);
        }
    }
}
