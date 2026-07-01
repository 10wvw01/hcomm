/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "whitelist.h"

#include <fstream>

#include "internal_exception.h"
#include "invalid_params_exception.h"

namespace Hccl {

Whitelist &Whitelist::GetInstance()
{
    static Whitelist whitelist;
    return whitelist;
}

Whitelist::~Whitelist()
{
    std::unique_lock<std::mutex> lock(whiteListsMutex_);
    whiteLists_.clear();
}

void Whitelist::GetHostWhiteList(std::vector<IpAddress> &whiteList)
{
    std::unique_lock<std::mutex> lock(whiteListsMutex_);
    whiteList.clear();
    auto iter = whiteLists_.find(WhiteListType::HCCL_WHITELIST_HOST);
    if (iter != whiteLists_.end()) {
        whiteList = iter->second;
    }
}

void Whitelist::LoadConfigFile(const std::string &realName)
{
    if (realName.empty()) {
        THROW<InvalidParamsException>("[Load][ConfigFile] whitelist file path is empty.");
    }

    std::ifstream infile(realName.c_str(), std::ifstream::in);
    if (!infile) {
        THROW<InternalException>(StringFormat("[Load][ConfigFile] open file %s failed", realName.c_str()));
    }

    nlohmann::json fileContent;
    try {
        infile >> fileContent;
    } catch (...) {
        THROW<InternalException>(
            StringFormat("[Load][ConfigFile] load file[%s] to json failed.", realName.c_str()));
    }

    nlohmann::json hostWhitelist = GetHostIp(fileContent);
    std::unique_lock<std::mutex> lock(whiteListsMutex_);
    whiteLists_.clear();
    for (auto &ipJson : hostWhitelist) {
        whiteLists_[WhiteListType::HCCL_WHITELIST_HOST].emplace_back(ipJson.get<std::string>());
    }
}

nlohmann::json Whitelist::GetHostIp(nlohmann::json fileContent) const
{
    if (!fileContent.contains("host_ip")) {
        THROW<InternalException>("[Get][JsonProperty] json object has no property called host_ip");
    }
    auto hostWhitelist = fileContent["host_ip"];
    if (!hostWhitelist.is_array()) {
        THROW<InternalException>("[Get][JsonProperty] host_ip should be an array");
    }
    return hostWhitelist;
}

} // namespace Hccl
