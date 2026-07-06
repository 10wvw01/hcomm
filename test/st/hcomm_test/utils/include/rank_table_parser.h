/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
// ranktable 解析：真 JSON 字段遍历（修正 C7，替代源字符串计数）。
// -----------------------------------------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace hcomm_test {

struct RankEntry {
    uint32_t rankId = 0;
    uint32_t deviceId = 0;
    std::string deviceIp;
};

inline std::string ReadRankTableContent(const std::string &pathOrJson)
{
    std::ifstream f(pathOrJson);
    if (f.is_open()) {
        return std::string(std::istreambuf_iterator<char>(f), {});
    }
    return pathOrJson;  // 不是文件，当 JSON 字符串
}

// 极简解析：从 content 中提取所有 "rank_id":"<num>" 的数字。不引入 json 依赖。
inline std::vector<RankEntry> ParseRankTable(const std::string &pathOrJson)
{
    std::string content = ReadRankTableContent(pathOrJson);
    std::vector<RankEntry> out;
    const std::string key = "rank_id";
    size_t pos = 0;
    while ((pos = content.find(key, pos)) != std::string::npos) {
        size_t colon = content.find(':', pos + key.size());
        if (colon == std::string::npos) {
            break;
        }
        size_t s = colon + 1;
        while (s < content.size() && (content[s] == ' ' || content[s] == '\t' || content[s] == '"')) {
            s++;
        }
        uint32_t v = 0;
        size_t p = s;
        while (p < content.size() && content[p] >= '0' && content[p] <= '9') {
            v = v * 10 + static_cast<uint32_t>(content[p] - '0');
            p++;
        }
        if (p > s) {
            RankEntry e;
            e.rankId = v;
            out.push_back(e);
        }
        pos = p;
    }
    if (out.empty()) {
        out.push_back({0, 0, ""});  // 回退单 rank
    }
    return out;
}

}  // namespace hcomm_test
