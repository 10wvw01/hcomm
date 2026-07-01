/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <climits>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <mutex>
#include <sstream>

#include "hccp_peer_manager.h"
#include "host_buffer.h"
#include "host_socket_handle_manager.h"
#include "internal_exception.h"
#include "invalid_params_exception.h"
#include "json_parser.h"
#include "orion_adapter_hccp.h"
#include "orion_adapter_rts.h"
#include "socket.h"
#include "socket_manager.h"
#include "topo_addr_info.h"
#include "whitelist.h"

namespace {
const char *GetStubRootInfo()
{
    return R"({"version":"2.0","topo_file_path":"/tmp","rank_count":1,"rank_list":[{"device_id":0,"local_id":0,"level_list":[{"net_layer":0,"net_instance_id":"0","rank_addr_list":[]}]}]})";
}
} // namespace

extern "C" {
int TopoAddrInfoGetSize(int phyId, size_t *size)
{
    (void)phyId;
    if (size == nullptr) {
        return -1;
    }
    *size = std::strlen(GetStubRootInfo()) + 1U;
    return 0;
}

int TopoAddrInfoGetTopoFilePath(int phyId, char *filePath, size_t bufSize)
{
    (void)phyId;
    constexpr const char *stubTopoFilePath = "/tmp";
    const size_t requiredSize = std::strlen(stubTopoFilePath) + 1U;
    if (filePath == nullptr || bufSize < requiredSize) {
        return -1;
    }
    std::memcpy(filePath, stubTopoFilePath, requiredSize);
    return 0;
}

int TopoAddrInfoGet(int phyId, char *rankInfo, size_t *bufSize)
{
    (void)phyId;
    if (rankInfo == nullptr || bufSize == nullptr) {
        return -1;
    }

    const char *stubRootInfo = GetStubRootInfo();
    const size_t jsonSize = std::strlen(stubRootInfo);
    const size_t requiredSize = jsonSize + 1U;
    if (*bufSize < requiredSize) {
        *bufSize = requiredSize;
        return -1;
    }

    std::memcpy(rankInfo, stubRootInfo, requiredSize);
    *bufSize = jsonSize;
    return 0;
}
}

namespace Hccl {
std::string GetJsonProperty(const nlohmann::json &obj, const char *propName, bool required)
{
    if (propName == nullptr) {
        THROW<InvalidParamsException>("[Get][JsonProperty] propName is nullptr");
    }
    if (!required) {
        return obj.value<std::string>(propName, "");
    }
    if (!obj.contains(propName)) {
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonProperty] json object does not contain property[%s].", propName));
    }
    return obj.at(propName).get<std::string>();
}

u32 GetJsonPropertyUInt(const nlohmann::json &obj, const char *propName, bool required, u32 defaultValue)
{
    if (propName == nullptr) {
        THROW<InvalidParamsException>("[Get][JsonPropertyUInt] propName is nullptr");
    }
    if (!required) {
        return obj.value<u32>(propName, defaultValue);
    }
    if (!obj.contains(propName)) {
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertyUInt] json object does not contain property[%s].", propName));
    }

    const s64 value = obj.at(propName).get<s64>();
    if (value < 0 || value > std::numeric_limits<u32>::max()) {
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertyUInt] property[%s] should be uint32, value[%lld].", propName, value));
    }
    return static_cast<u32>(value);
}

s32 GetJsonPropertySInt(const nlohmann::json &obj, const char *propName, bool required, s32 defaultValue)
{
    if (propName == nullptr) {
        THROW<InvalidParamsException>("[Get][JsonPropertySInt] propName is nullptr");
    }
    if (!required) {
        return obj.value<s32>(propName, defaultValue);
    }
    if (!obj.contains(propName)) {
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertySInt] json object does not contain property[%s].", propName));
    }

    const s64 value = obj.at(propName).get<s64>();
    if (value < std::numeric_limits<s32>::min() || value > std::numeric_limits<s32>::max()) {
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertySInt] property[%s] should be int32, value[%lld].", propName, value));
    }
    return static_cast<s32>(value);
}

void GetJsonPropertyList(const nlohmann::json &obj, const char *propName, nlohmann::json &listObj)
{
    if (propName == nullptr) {
        THROW<InvalidParamsException>("[Get][JsonPropertyList] propName is nullptr");
    }
    if (!obj.contains(propName)) {
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertyList] json object does not contain property[%s].", propName));
    }
    listObj = obj.at(propName);
    if (!listObj.is_array()) {
        THROW<InvalidParamsException>(
            StringFormat("[Get][JsonPropertyList] property[%s] is not list.", propName));
    }
}

void JsonParser::ParseFileToJson(const std::string &filePath, nlohmann::json &parseInformation) const
{
    char resolvedPath[PATH_MAX] = {0};
    if (realpath(filePath.c_str(), resolvedPath) == nullptr) {
        THROW<InvalidParamsException>(
            StringFormat("[Get][RanktableRealPath] path %s is not a valid real path", filePath.c_str()));
    }

    std::ifstream infoFile(resolvedPath, std::ifstream::in);
    if (!infoFile) {
        THROW<InternalException>(StringFormat("[Read][File] open file %s failed", resolvedPath));
    }
    ParseInformation(parseInformation, infoFile);
}

Whitelist &Whitelist::GetInstance()
{
    static Whitelist whitelist;
    return whitelist;
}

Whitelist::~Whitelist()
{
    std::unique_lock<std::mutex> lock(whiteListsMutex);
    whiteLists.clear();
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
    infile >> fileContent;
    nlohmann::json hostWhitelist = GetHostIp(fileContent);

    std::unique_lock<std::mutex> lock(whiteListsMutex);
    whiteLists.clear();
    for (auto &ipJson : hostWhitelist) {
        whiteLists[WhiteListType::HCCL_WHITELIST_HOST].emplace_back(ipJson.get<std::string>());
    }
}

void Whitelist::GetHostWhiteList(std::vector<IpAddress> &whiteList)
{
    std::unique_lock<std::mutex> lock(whiteListsMutex);
    whiteList.clear();
    auto iter = whiteLists.find(WhiteListType::HCCL_WHITELIST_HOST);
    if (iter != whiteLists.end()) {
        whiteList = iter->second;
    }
}

nlohmann::json Whitelist::GetHostIp(nlohmann::json fileContent) const
{
    if (!fileContent.contains("host_ip")) {
        THROW<InternalException>("[Get][JsonProperty] json object has no property called host_ip");
    }
    nlohmann::json hostWhitelist = fileContent["host_ip"];
    if (!hostWhitelist.is_array()) {
        THROW<InternalException>("[Get][JsonProperty] host_ip should be an array");
    }
    return hostWhitelist;
}

void HrtSetDevice(s32 deviceLogicId)
{
    (void)deviceLogicId;
}

u32 HrtGetDeviceCount()
{
    return 8U;
}

std::vector<std::pair<std::string, IpAddress>> HrtGetHostIf(u32 devPhyId)
{
    (void)devPhyId;
    return {{"lo", IpAddress("127.0.0.1")}};
}

void HrtRaSocketSetWhiteListStatus(u32 enable)
{
    (void)enable;
}

HcclResult HrtRaWaitEventHandle(int eventHandle, std::vector<SocketEventInfo> &eventInfos, int timeout,
    unsigned int maxEvents, u32 &eventsNum)
{
    (void)eventHandle;
    (void)eventInfos;
    (void)timeout;
    (void)maxEvents;
    eventsNum = 0U;
    return HCCL_SUCCESS;
}

void HccpPeerManager::DeInit(s32 deviceLogicId)
{
    (void)deviceLogicId;
}

void Socket::Close()
{
}

HostBuffer::HostBuffer(uintptr_t devAddr, std::size_t devSize) : Buffer(devSize), selfOwned(false)
{
    addr_ = devAddr;
    size_ = devSize;
}

HostBuffer::HostBuffer(std::size_t allocSize) : Buffer(allocSize), selfOwned(true)
{
    if (allocSize == 0U) {
        THROW<InternalException>("allocSize should not be 0.");
    }
    addr_ = reinterpret_cast<uintptr_t>(std::malloc(allocSize));
    if (addr_ == 0U) {
        THROW<InternalException>("alloc host buffer failed.");
    }
}

HostBuffer::~HostBuffer()
{
    if (selfOwned) {
        std::free(reinterpret_cast<void *>(addr_));
    }
}

std::string HostBuffer::Describe() const
{
    std::ostringstream oss;
    oss << "HostBuffer[addr=0x" << std::hex << addr_ << ", size=0x" << size_ << ", selfOwned=" << selfOwned << "]";
    return oss.str();
}

bool HostBuffer::GetSelfOwned() const
{
    return selfOwned;
}

void SocketManager::ServerInitAll(NewRankInfo &rankInfo)
{
    (void)rankInfo;
}

void HostSocketHandleManager::Destroy(DevId devicePhyId, const IpAddress &hostIp)
{
    (void)devicePhyId;
    (void)hostIp;
}
} // namespace Hccl
