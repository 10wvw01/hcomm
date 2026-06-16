/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "address_info.h"

#include <sstream>
#include <vector>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include "json_parser.h"
#include "invalid_params_exception.h"
#include "types.h"
#include "const_val.h"
#include "dev_type.h"
#include "exception_util.h"
#include "adapter_error_manager_pub.h"

namespace Hccl {
using namespace std;
const unordered_map<string, AddrType> AddressInfo::strToAddrType
    = (unordered_map<string, AddrType>{{"EID", AddrType::EID}, {"IPV4", AddrType::IPV4}, {"IPV6", AddrType::IPV6}});

void AddressInfo::Deserialize(const nlohmann::json &addressInfoJson)
{
    std::string addrTypeStr;
    std::string msgAddrtype = "error occurs when parser object of propName \"addr_type\"";
    TRY_CATCH_THROW(InvalidParamsException, msgAddrtype, addrTypeStr = GetJsonProperty(addressInfoJson, "addr_type"););
    
    if (!IsStringInAddrType(addrTypeStr)) {
        THROW<InvalidParamsException>(StringFormat("[AddressInfo::%s] failed with Invalid addrType. ",
                                                   __func__));
    }
    addrType = strToAddrType.at(addrTypeStr);
    
    std::string address;
    std::string msgAddr = "error occurs when parser object of propName \"addr\"";
    const int MAX_DISPLAY_LEN = 128;
    TRY_CATCH_THROW(InvalidParamsException, msgAddr, address = GetJsonProperty(addressInfoJson, "addr", false););
   
    if (address.length() < MIN_VALUE_ADDR_LENGRH || address.length() > MAX_VALUE_ADDR_LENGRH) {
        RPT_INPUT_ERR(true, "EI0014", std::vector<std::string>({"value", "variable", "expect"}), 
            std::vector<std::string>({address, "addr", "A ip address."}));
        THROW<InvalidParamsException>(StringFormat("addr [%.*s] length is out of range [%u] to [%u]", MAX_DISPLAY_LEN, address.c_str(), MIN_VALUE_ADDR_LENGRH, MAX_VALUE_ADDR_LENGRH));
    }

    HCCL_INFO("[AddressInfo::%s] addrTypeStr is[%s]", __func__, addrTypeStr.c_str());
    if (addrTypeStr == "IPV4") {
        IPV4ToAddr(address);
    } else if (addrTypeStr == "IPV6") {
        IPV6ToAddr(address);
    } else if (addrTypeStr == "EID"){
        EidToAddr(address);
    }
    DeserializeBackupAddrs(addressInfoJson);

    planeId=addressInfoJson.value<std::string>("plane_id", "0");
    if (planeId.length() > MAX_VALUE_PLANEID) {
        THROW<InvalidParamsException>(StringFormat("plane_id [%s] length is out of range [%u] to [%u]", planeId.c_str(),MIN_VALUE_PLANEID, MAX_VALUE_PLANEID));
    }

    nlohmann::json portsJsons;
    std::string msgPortlist = "error occurs when parser object of propName \"ports\"";
    TRY_CATCH_THROW(InvalidParamsException, msgPortlist, GetJsonPropertyList(addressInfoJson, "ports", portsJsons););
    for (auto &portsJson : portsJsons) {
    if (portsJson.get<std::string>().size() < MIN_VALUE_PORT_LENGTH || portsJson.get<std::string>().size() > MAX_VALUE_PORT_LENGTH){
        THROW<InvalidParamsException>(StringFormat("portsString [%u] length is out of range [%u] to [%u]", portsJson.get<std::string>().size(), MIN_VALUE_PORT_LENGTH, MAX_VALUE_PORT_LENGTH));
    }
        ports.emplace(portsJson);
    }
    if (ports.size() < MIN_VALUE_PORT || ports.size() > MAX_VALUE_PORT) {
        THROW<InvalidParamsException>(StringFormat("ports [%u] length is out of range [%u] to [%u]", ports.size(), MIN_VALUE_PORT, MAX_VALUE_PORT));
    }
}

IpAddress AddressInfo::ParseAddrByType(const std::string &address) const
{
    if (addrType == AddrType::IPV4) {
        if (!IpAddress::IsIPv4(address)) {
            THROW<InvalidParamsException>(StringFormat("[AddressInfo::%s] failed with backup_addr is error.",
                __func__));
        }
        return IpAddress(address, AF_INET);
    }
    if (addrType == AddrType::IPV6) {
        if (!IpAddress::IsIPv6(address)) {
            THROW<InvalidParamsException>(StringFormat("[AddressInfo::%s] failed with backup_addr is error.",
                __func__));
        }
        return IpAddress(address, AF_INET6);
    }
    THROW<InvalidParamsException>(
        StringFormat("[AddressInfo::%s] backup_addr does not support addrType[%s].",
            __func__, addrType.Describe().c_str()));
}

void AddressInfo::DeserializeBackupAddrs(const nlohmann::json &addressInfoJson)
{
    // ranktable不会配置back_addr
    if (!addressInfoJson.contains("backup_addr")) {
        return;
    }

    const auto &backupAddrJson = addressInfoJson.at("backup_addr");
    if (!backupAddrJson.is_array()) {
        THROW<InvalidParamsException>(
            StringFormat("[AddressInfo::%s] backup_addr should be an array.", __func__));
    }

    std::unordered_set<std::string> parsedAddrs;
    parsedAddrs.insert(addr.Describe());
    for (const auto &backupAddr : backupAddrJson) {
        if (!backupAddr.is_string()) {
            THROW<InvalidParamsException>(
                StringFormat("[AddressInfo::%s] backup_addr element should be string.", __func__));
        }
        std::string backupAddrStr = backupAddr.get<std::string>();
        if (backupAddrStr.length() < MIN_VALUE_ADDR_LENGRH || backupAddrStr.length() > MAX_VALUE_ADDR_LENGRH) {
            THROW<InvalidParamsException>(
                StringFormat("backup_addr [%s] length is out of range [%u] to [%u]",
                    backupAddrStr.c_str(), MIN_VALUE_ADDR_LENGRH, MAX_VALUE_ADDR_LENGRH));
        }
        IpAddress backupIp = ParseAddrByType(backupAddrStr);
        std::string backupIpStr = backupIp.Describe();
        if (parsedAddrs.count(backupIpStr) > 0) {
            HCCL_WARNING("[AddressInfo::%s] ignore duplicate backup_addr[%s].",
                __func__, backupIpStr.c_str());
            continue;
        }
        parsedAddrs.insert(backupIpStr);
        backupAddrs.emplace_back(backupIp);
    }
}

void AddressInfo::EidToAddr(std::string address)
{
    if(address.length() != URMA_EID_LEN * URMA_EID_NUM_TWO) {
        THROW<InvalidParamsException>(StringFormat("[AddressInfo::%s] failed with rankAddrs : error in length. ", __func__));
    }else if(!IpAddress::IsEID(address)) {
        THROW<InvalidParamsException>(StringFormat("[AddressInfo::%s] failed with rankAddrs : error in format. ", __func__));
    }
    Eid eid = IpAddress::StrToEID(address);
    IpAddress ipAddress0(eid);
    addr = ipAddress0;
}

void AddressInfo::IPV4ToAddr(std::string address)
{
    s32 ipFamily = AF_INET;

        if (IpAddress::IsIPv4(address)) {
            ipFamily = AF_INET;
        }else {
            THROW<InvalidParamsException>(StringFormat("[AddressInfo::%s] failed with addrs is error. "
                                                       ,__func__));
        }
       IpAddress ipAddress0(address, ipFamily);
       addr=ipAddress0;
    HCCL_INFO("[AddressInfo::%s] IpAddress is[%s]", __func__, ipAddress0.Describe().c_str());
}

void AddressInfo::IPV6ToAddr(std::string address)
{
    s32 ipFamily = AF_INET6;

    if (IpAddress::IsIPv6(address)) {
        ipFamily = AF_INET6;
    }else {
        THROW<InvalidParamsException>(StringFormat("[AddressInfo::%s] failed with addr is error. "
                                                    ,__func__));
    }
    IpAddress ipAddress0(address, ipFamily);
    addr=ipAddress0;
}

std::string AddressInfo::Describe() const
{
    return StringFormat("AddressInfo[addrType=%s, addr=%s, backupAddrSize=%u, planeId=%s, portsize=%u socketPort_=%u]",
                        addrType.Describe().c_str(), addr.Describe().c_str(), static_cast<u32>(backupAddrs.size()),
                        planeId.c_str(), static_cast<u32>(ports.size()), socketPort_);
}

AddressInfo::AddressInfo(BinaryStream &binStream)
{
    IpAddress address(binStream);
    addr=address;
    size_t backupAddrSize{0};
    binStream >> backupAddrSize;
    for (u32 i = 0; i < backupAddrSize; i++) {
        IpAddress backupAddr(binStream);
        backupAddrs.emplace_back(backupAddr);
    }
    u32 addrTypeInt{0};
    binStream >> addrTypeInt;
    addrType = static_cast<AddrType::Value>(addrTypeInt);
    size_t portsSize{0};
    binStream >> portsSize;
    for (u32 i = 0; i < portsSize; i++) {
        string port;
        binStream>>port;
        ports.emplace(port);
    }
    binStream>>planeId;
    binStream>>socketPort_;
}

void AddressInfo::GetBinStream(BinaryStream &binStream) const
{
    if (ports.size() == 0) {
        std::string msg = StringFormat("ports size is zero.");
        THROW<InvalidParamsException>(msg);
    }
    addr.GetBinStream(binStream);
    binStream << backupAddrs.size();
    for (auto &backupAddr : backupAddrs) {
        backupAddr.GetBinStream(binStream);
    }
    binStream << static_cast<u32>(addrType);
    binStream << ports.size();
    for (auto &it : ports) {
        binStream<<it;
    }
    binStream<<planeId;
    binStream<<socketPort_;
}   

} // namespace Hccl
