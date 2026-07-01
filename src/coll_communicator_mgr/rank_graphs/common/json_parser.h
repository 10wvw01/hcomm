/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_RANK_GRAPHS_JSON_PARSER_H
#define HCOMM_RANK_GRAPHS_JSON_PARSER_H

#include <fstream>
#include <string>
#include <vector>
#include <linux/limits.h>

#include "nlohmann/json.hpp"
#include "exception_util.h"
#include "internal_exception.h"
#include "invalid_params_exception.h"

namespace Hccl {

std::string GetJsonProperty(const nlohmann::json &obj, const char *propName, bool required = true);
u32 GetJsonPropertyUInt(const nlohmann::json &obj, const char *propName, bool required = true, u32 defaultValue = 0);
s32 GetJsonPropertySInt(const nlohmann::json &obj, const char *propName, bool required = true, s32 defaultValue = 0);
void GetJsonPropertyList(const nlohmann::json &obj, const char *propName, nlohmann::json &listObj);

class JsonParser {
public:
    template <typename T> void ParseString(const std::string &jsonString, T &info) const;
    template <typename T> void ParseFile(const std::string &filePath, T &info) const;
    template <typename T> void GetString(const T &info, std::string &infoStr) const;
    void ParseFileToJson(const std::string &filePath, nlohmann::json &parseInformation) const;

private:
    template <typename T> void ParseInformation(nlohmann::json &parseInformation, T &information) const;
};

template <typename T> void JsonParser::ParseString(const std::string &jsonString, T &info) const
{
    if (jsonString.empty()) {
        THROW<InvalidParamsException>(StringFormat("[Load][JsonString] json string length is zero"));
    }

    nlohmann::json json;
    ParseInformation(json, jsonString);
    try {
        info.Deserialize(json);
    } catch (nlohmann::json::exception &e) {
        THROW<InvalidParamsException>(e.what());
    }
}

template <typename T> void JsonParser::ParseFile(const std::string &filePath, T &info) const
{
    nlohmann::json json;
    ParseFileToJson(filePath, json);
    try {
        info.Deserialize(json);
    } catch (nlohmann::json::exception &e) {
        THROW<InvalidParamsException>(e.what());
    }
}

template <typename T> void JsonParser::GetString(const T &info, std::string &infoStr) const
{
    nlohmann::json json;
    info.Serialize(json);
    infoStr = json.dump();
}

template <typename T> void JsonParser::ParseInformation(nlohmann::json &parseInformation, T &information) const
{
    try {
        parseInformation = nlohmann::json::parse(information);
    } catch (const nlohmann::json::parse_error &e) {
        HCCL_ERROR("JSON parse error: %s at byte %d", e.what(), e.byte);
        THROW<InvalidParamsException>(StringFormat("[Parse][Information] JSON parse error: %s", e.what()));
    } catch (const nlohmann::json::exception &e) {
        HCCL_ERROR("JSON parse error: %s", e.what());
        THROW<InvalidParamsException>(StringFormat("[Parse][Information] JSON parse error: %s", e.what()));
    } catch (...) {
        THROW<InvalidParamsException>("[Parse][Information] load information to json failed.");
    }
}

} // namespace Hccl

#endif // HCOMM_RANK_GRAPHS_JSON_PARSER_H
