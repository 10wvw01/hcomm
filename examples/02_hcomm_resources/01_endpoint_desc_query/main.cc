/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software; you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <acl/acl.h>
#include <arpa/inet.h>

#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "hcomm_res.h"

namespace {
constexpr HcommResult HCOMM_SUCCESS = 0;

std::string ProtocolName(const CommProtocol protocol)
{
    switch (protocol) {
        case COMM_PROTOCOL_UBC_CTP:
            return "UBC_CTP";
        case COMM_PROTOCOL_UBG:
            return "UBG";
        case COMM_PROTOCOL_UBOE:
            return "UBOE";
        default:
            return "UNKNOWN";
    }
}

std::string AddressToString(const CommAddr &address)
{
    if (address.type == COMM_ADDR_TYPE_IP_V4) {
        char buffer[INET_ADDRSTRLEN] = {};
        const char *result = inet_ntop(AF_INET, &address.addr, buffer, sizeof(buffer));
        return result == nullptr ? "<invalid-ipv4>" : std::string(result);
    }

    if (address.type == COMM_ADDR_TYPE_EID) {
        std::ostringstream output;
        output << std::hex << std::setfill('0');
        for (uint32_t i = 0; i < COMM_ADDR_EID_LEN; ++i) {
            output << std::setw(2) << static_cast<uint32_t>(address.eid[i]);
        }
        return output.str();
    }
    return "<unsupported-address-type>";
}

bool ValidateEndpointDesc(const EndpointDesc &desc)
{
    if (desc.loc.locType != ENDPOINT_LOC_TYPE_DEVICE) {
        std::cerr << "unexpected endpoint location type: " << desc.loc.locType << std::endl;
        return false;
    }

    if (desc.protocol == COMM_PROTOCOL_UBC_CTP || desc.protocol == COMM_PROTOCOL_UBG) {
        if (desc.commAddr.type != COMM_ADDR_TYPE_EID) {
            std::cerr << ProtocolName(desc.protocol) << " endpoint must use an EID address" << std::endl;
            return false;
        }
        return true;
    }

    if (desc.protocol == COMM_PROTOCOL_UBOE) {
        if (desc.commAddr.type != COMM_ADDR_TYPE_IP_V4) {
            std::cerr << "UBOE endpoint must use an IPv4 address" << std::endl;
            return false;
        }
        return true;
    }

    std::cerr << "unexpected endpoint protocol: " << desc.protocol << std::endl;
    return false;
}

bool CreateAndDestroyEndpoints(const std::vector<EndpointDesc> &endpointDescs)
{
    std::vector<EndpointHandle> endpointHandles;
    endpointHandles.reserve(endpointDescs.size());
    for (uint32_t i = 0; i < endpointDescs.size(); ++i) {
        EndpointHandle endpointHandle = nullptr;
        const HcommResult result = HcommEndpointCreate(&endpointDescs[i], &endpointHandle);
        if (result != HCOMM_SUCCESS) {
            std::cerr << "HcommEndpointCreate failed, endpoint=" << i << ", protocol="
                      << ProtocolName(endpointDescs[i].protocol) << ", ret=" << result << std::endl;
            for (const EndpointHandle handle : endpointHandles) {
                (void)HcommEndpointDestroy(handle);
            }
            return false;
        }
        endpointHandles.push_back(endpointHandle);
        std::cout << "endpoint[" << i << "] create success, handle=" << endpointHandle << std::endl;
    }

    bool success = true;
    for (const EndpointHandle handle : endpointHandles) {
        const HcommResult result = HcommEndpointDestroy(handle);
        if (result != HCOMM_SUCCESS) {
            std::cerr << "HcommEndpointDestroy failed, handle=" << handle << ", ret=" << result << std::endl;
            success = false;
        }
    }
    return success;
}
}

int main(int argc, char **argv)
{
    const int32_t deviceLogicId = argc > 1 ? static_cast<int32_t>(std::strtol(argv[1], nullptr, 10)) : 0;
    const bool createEndpoint = argc > 2 && std::string(argv[2]) == "--create";

    aclError aclResult = aclInit(nullptr);
    if (aclResult != ACL_SUCCESS) {
        std::cerr << "aclInit failed, ret=" << aclResult << std::endl;
        return 1;
    }

    aclResult = aclrtSetDevice(deviceLogicId);
    if (aclResult != ACL_SUCCESS) {
        std::cerr << "aclrtSetDevice failed, device=" << deviceLogicId << ", ret=" << aclResult << std::endl;
        (void)aclFinalize();
        return 1;
    }

    int exitCode = 0;
    uint32_t descNum = 0;
    HcommResult hcommResult = HcommEndpointGetDescNum(deviceLogicId, &descNum);
    if (hcommResult != HCOMM_SUCCESS || descNum == 0) {
        std::cerr << "HcommEndpointGetDescNum failed, ret=" << hcommResult
                  << ", descNum=" << descNum << std::endl;
        exitCode = 1;
    } else {
        std::cout << "device=" << deviceLogicId << ", endpoint count=" << descNum << std::endl;
        std::vector<EndpointDesc> endpointDescs(descNum);
        uint32_t capacity = descNum;
        hcommResult = HcommEndpointGetDescs(deviceLogicId, &capacity, endpointDescs.data());
        if (hcommResult != HCOMM_SUCCESS) {
            std::cerr << "HcommEndpointGetDescs failed, ret=" << hcommResult
                      << ", capacity=" << descNum << std::endl;
            exitCode = 1;
        } else {
            endpointDescs.resize(capacity);
            for (uint32_t i = 0; i < endpointDescs.size(); ++i) {
                const EndpointDesc &desc = endpointDescs[i];
                std::cout << "endpoint[" << i << "]: phyDevice=" << desc.loc.device.devPhyId
                          << ", protocol=" << ProtocolName(desc.protocol)
                          << ", addressType=" << desc.commAddr.type
                          << ", address=" << AddressToString(desc.commAddr) << std::endl;
                if (!ValidateEndpointDesc(desc)) {
                    exitCode = 1;
                }
            }

            if (exitCode == 0 && createEndpoint && !CreateAndDestroyEndpoints(endpointDescs)) {
                exitCode = 1;
            }
        }
    }

    aclResult = aclrtResetDevice(deviceLogicId);
    if (aclResult != ACL_SUCCESS) {
        std::cerr << "aclrtResetDevice failed, ret=" << aclResult << std::endl;
        exitCode = 1;
    }
    aclResult = aclFinalize();
    if (aclResult != ACL_SUCCESS) {
        std::cerr << "aclFinalize failed, ret=" << aclResult << std::endl;
        exitCode = 1;
    }

    if (exitCode == 0) {
        std::cout << "ENDPOINT_DESC_REAL_DEVICE_PASS" << std::endl;
    }
    return exitCode;
}
