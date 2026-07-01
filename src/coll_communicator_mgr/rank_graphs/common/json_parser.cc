/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "json_parser.h"

#include <climits>
#include <limits>

#include "adapter_error_manager_pub.h"

namespace Hccl {

std::string GetJsonProperty(const nlohmann::json &obj, const char *propName, bool required)
{
    if (propName == nullptr) {
        THROW<NullPtrException>("[Get][JsonProperty] propName is nullptr");
    }
    if (!required) {
        return obj.value<std::string>(propName, "");
    }
    if (!obj.contains(propName)) {
        RPT_INPUT_ERR(true, "EI0017", std::vector<std::string>({"config"}),
            std::vector<std::string>({std::string(propName)}));
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonProperty] json object does not contain property[%s].", propName));
    }
    return obj.at(propName).get<std::string>();
}

u32 GetJsonPropertyUInt(const nlohmann::json &obj, const char *propName, bool required, u32 defaultValue)
{
    if (!required) {
        return obj.value<u32>(propName, defaultValue);
    }
    if (!obj.contains(propName)) {
        RPT_INPUT_ERR(true, "EI0017", std::vector<std::string>({"config"}),
            std::vector<std::string>({std::string(propName)}));
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertyUInt] json object does not contain property[%s].", propName));
    }

    const s64 value = obj.at(propName).get<s64>();
    if (value < 0 || value > std::numeric_limits<u32>::max()) {
        RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
            std::vector<std::string>({std::to_string(value), std::string(propName), "0 ~ UINT32_MAX"}));
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertyUInt] property[%s] should be uint32.", propName));
    }
    return static_cast<u32>(value);
}

s32 GetJsonPropertySInt(const nlohmann::json &obj, const char *propName, bool required, s32 defaultValue)
{
    if (!required) {
        return obj.value<s32>(propName, defaultValue);
    }
    if (!obj.contains(propName)) {
        RPT_INPUT_ERR(true, "EI0017", std::vector<std::string>({"config"}),
            std::vector<std::string>({std::string(propName)}));
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertySInt] json object does not contain property[%s].", propName));
    }

    const s64 value = obj.at(propName).get<s64>();
    if (value < INT_MIN || value > INT_MAX) {
        RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
            std::vector<std::string>({std::to_string(value), std::string(propName), "INT_MIN ~ INT_MAX"}));
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertySInt] property[%s] should be int32.", propName));
    }
    return static_cast<s32>(value);
}

void GetJsonPropertyList(const nlohmann::json &obj, const char *propName, nlohmann::json &listObj)
{
    if (!obj.contains(propName)) {
        RPT_INPUT_ERR(true, "EI0017", std::vector<std::string>({"config"}),
            std::vector<std::string>({std::string(propName)}));
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertyList] json object does not contain property[%s].", propName));
    }

    listObj = obj.at(propName);
    if (!listObj.is_array()) {
        RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}),
            std::vector<std::string>({std::string(listObj.type_name()), std::string(propName), "array"}));
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertyList] property[%s] is not list.", propName));
    }
}

void JsonParser::ParseFileToJson(const std::string &filePath, nlohmann::json &parseInformation) const
{
    char resolvedPath[PATH_MAX] = {0};
    if (realpath(filePath.c_str(), resolvedPath) == nullptr) {
        RPT_INPUT_ERR(true, "EI0004", std::vector<std::string>({"error_reason", "ranktable_path"}),
            std::vector<std::string>({filePath,
                "The rankTable file path does not exist, permission is insufficient, or JSON format is incorrect."}));
        THROW<InvalidParamsException>(
            StringFormat("[Get][RanktableRealPath] path %s is not a valid real path", filePath.c_str()));
    }

    std::ifstream infoFile(resolvedPath, std::ifstream::in);
    if (!infoFile) {
        THROW<InternalException>(StringFormat("[Read][File] open file %s failed", resolvedPath));
    }
    ParseInformation(parseInformation, infoFile);
}

} // namespace Hccl
