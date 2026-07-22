/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include <ifaddrs.h>
#include <vector>
#include <unistd.h>
#include <net/if.h>
#include <algorithm>
#include <cctype>

#include "endpoint_mgr.h"
#include "hccl_mem_defs.h"
#include "cpu_uboe_endpoint.h"
#include "hccl/hccl_res.h"
#include "log.h"
#include "urma_mem.h"
#include "adapter_rts_common.h"
#include "hccp_peer_manager.h"
#include "server_socket_manager.h"
#include "hccp.h"
#include "urma_types.h"

using Hccl::HcclException;
using std::exception;
using std::string;

namespace hcomm {
constexpr const char *URMA_ADMIN_CMD_ABSOLUTE_PATH = "/usr/bin/urma_admin";
constexpr const char *URMA_ADMIN_CMD_RELATIVE_PATH = "urma_admin";
constexpr size_t EID_STR_MAX_LEN = 32;

static bool IsValidNetDevName(const std::string &name)
{
    if (name.empty() || name.size() >= IFNAMSIZ) {
        return false;
    }
    return std::all_of(name.begin(), name.end(), [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.';
    });
}

CpuUboeEndpoint::CpuUboeEndpoint(const EndpointDesc &endpointDesc) : Endpoint(endpointDesc)
{
}

CpuUboeEndpoint::~CpuUboeEndpoint() noexcept
{
    std::lock_guard<std::mutex> lock(portMutex_);
    if (dynamicPort_ != Hccl::HCCL_INVALID_PORT) {
        ServerSocketStopListen(dynamicPort_);
    }
    dynamicPort_ = Hccl::HCCL_INVALID_PORT;
}

HcclResult CpuUboeEndpoint::QueryNetDevNameByCommAddr(std::string &name) const
{
    int family;
    if (endpointDesc_.commAddr.type == COMM_ADDR_TYPE_IP_V4) {
        family = AF_INET;
    } else if (endpointDesc_.commAddr.type == COMM_ADDR_TYPE_IP_V6) {
        family = AF_INET6;
    } else {
        HCCL_ERROR("[CpuUboeEndpoint::%s] commAddr.type[%d] not support.", __func__, endpointDesc_.commAddr.type);
        return HCCL_E_NOT_SUPPORT;
    }

    struct ifaddrs *ifaddr;
    if (getifaddrs(&ifaddr) == -1) {
        HCCL_ERROR("[CpuUboeEndpoint::%s] getIfaddrs failed.", __func__);
        return HCCL_E_INTERNAL;
    }

    for (struct ifaddrs *ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr == nullptr || ifa->ifa_addr->sa_family != family || ifa->ifa_name == nullptr) {
            continue;
        }
        if (ifa->ifa_addr->sa_family == AF_INET) {
            struct sockaddr_in *addr_in = (struct sockaddr_in *)ifa->ifa_addr;
            if (addr_in->sin_addr.s_addr == endpointDesc_.commAddr.addr.s_addr) {
                name = ifa->ifa_name;
                freeifaddrs(ifaddr);
                return HCCL_SUCCESS;
            }
        } else if (ifa->ifa_addr->sa_family == AF_INET6) {
            struct sockaddr_in6 *addr_in6 = (struct sockaddr_in6 *)ifa->ifa_addr;
            if (std::memcmp(&addr_in6->sin6_addr, &endpointDesc_.commAddr.addr6, sizeof(in6_addr)) == 0) {
                name = ifa->ifa_name;
                freeifaddrs(ifaddr);
                return HCCL_SUCCESS;
            }
        }
    }

    freeifaddrs(ifaddr);
    std::array<char, INET6_ADDRSTRLEN> buffer{};
    const char *ipStr = nullptr;
    if (family == AF_INET) {
        ipStr = inet_ntop(AF_INET, &endpointDesc_.commAddr.addr, buffer.data(), buffer.size());
    } else if (family == AF_INET6) {
        ipStr = inet_ntop(AF_INET6, &endpointDesc_.commAddr.addr6, buffer.data(), buffer.size());
    }
    HCCL_ERROR("[CpuUboeEndpoint::%s] cannot find netDev for ip[%s].", __func__, ipStr == nullptr ? "unknown" : ipStr);
    return HCCL_E_NOT_FOUND;
}

static std::string GetUrmaAdminPath()
{
    if (access(URMA_ADMIN_CMD_ABSOLUTE_PATH, F_OK) == 0) {
        return URMA_ADMIN_CMD_ABSOLUTE_PATH;
    }
    return URMA_ADMIN_CMD_RELATIVE_PATH;
}

static HcclResult QueryEidByNetDevName(const std::string &netdevName, std::string &eid)
{
    if (!IsValidNetDevName(netdevName)) {
        HCCL_ERROR("[QueryEidByNetDevName] invalid netdevName[%s].", netdevName.c_str());
        return HCCL_E_PARA;
    }
    auto urmaPath = GetUrmaAdminPath();
    HCCL_INFO("[QueryEidByNetDevName] urmaPath[%s], netdevName[%s].", urmaPath.c_str(), netdevName.c_str());

    // format: 0 hiudma3_p23s6f1 UB eid0 2001:0000:0000:0000:0000:0000:0000:0001 ACTIVE enp23s0f2v1
    std::string cmdStr = urmaPath + " show | grep " + netdevName + " | head -n 1 | awk '{print $5}'";
    FILE *pipeFd = popen(cmdStr.c_str(), "r");
    if (pipeFd == nullptr) {
        HCCL_ERROR("[QueryEidByNetDevName] popen failed.");
        return HCCL_E_INTERNAL;
    }

    char buffer[64];
    if (fgets(buffer, sizeof(buffer), pipeFd) != nullptr) {
        eid = buffer;
    }
    pclose(pipeFd);
    if (eid.empty()) {
        HCCL_ERROR("[QueryEidByNetDevName] failed to get eid, netdevName[%s].", netdevName.c_str());
        return HCCL_E_NOT_FOUND;
    }
    eid.erase(std::remove(eid.begin(), eid.end(), ':'), eid.end());
    eid.erase(std::remove(eid.begin(), eid.end(), '\n'), eid.end());
    eid.erase(std::remove(eid.begin(), eid.end(), '\r'), eid.end());
    if (eid.size() < EID_STR_MAX_LEN) {
        HCCL_ERROR("[QueryEidByNetDevName] invalid eid[%s].", eid.c_str());
        return HCCL_E_NOT_FOUND;
    }
    eid = eid.substr(0, EID_STR_MAX_LEN);
    HCCL_INFO("[QueryEidByNetDevName] netdevName[%s], eid[%s].", netdevName.c_str(), eid.c_str());
    return HCCL_SUCCESS;
}

static HcclResult EidStringToIpAddress(const std::string &eid, Hccl::IpAddress &ipAddr)
{
    if (!Hccl::IpAddress::IsEID(eid)) {
        HCCL_ERROR("[EidStringToIpAddress] invalid eid[%s].", eid.c_str());
        return HCCL_E_PARA;
    }

    auto binEid = Hccl::IpAddress::StrToEID(eid);
    ipAddr = Hccl::IpAddress(binEid);
    return HCCL_SUCCESS;
}

HcclResult CpuUboeEndpoint::GetEidByCommAddr(Hccl::IpAddress &eid) const
{
    if (endpointDesc_.commAddr.type != COMM_ADDR_TYPE_IP_V4 && endpointDesc_.commAddr.type != COMM_ADDR_TYPE_IP_V6) {
        HCCL_ERROR("[CpuUboeEndpoint::%s] commAddr.type[%d] not support.", __func__, endpointDesc_.commAddr.type);
        return HCCL_E_NOT_SUPPORT;
    }

    Hccl::IpAddress ipAddr{};
    CHK_RET(CommAddrToIpAddress(endpointDesc_.commAddr, ipAddr));
    if (Hccl::RdmaHandleManager::GetInstance().GetEidByHostIpAddr(ipAddr, eid) == HCCL_SUCCESS) {
        return HCCL_SUCCESS;
    }

    std::string netDev, eidStr;
    CHK_RET(QueryNetDevNameByCommAddr(netDev));
    CHK_RET(QueryEidByNetDevName(netDev, eidStr));
    CHK_RET(EidStringToIpAddress(eidStr, eid));
    return HCCL_SUCCESS;
}

HcclResult CpuUboeEndpoint::Init()
{
    HCCL_INFO("[CpuUboeEndpoint::%s] localEndpoint protocol[%d].", __func__, endpointDesc_.protocol);

    if (endpointDesc_.loc.locType != ENDPOINT_LOC_TYPE_HOST) {
        HCCL_ERROR("[CpuUboeEndpoint::%s] locType[%d] is not supported.", __func__, endpointDesc_.loc.locType);
        return HCCL_E_NOT_SUPPORT;
    }

    s32 devId = 0;
    CHK_RET(hrtGetDevice(&devId));

    RaSocketSetWhiteListStatus(1);
    EXCEPTION_CATCH(Hccl::HccpPeerManager::GetInstance().Init(devId), return HCCL_E_INTERNAL);

    u32 devPhyId = 0;
    CHK_RET(hrtGetDevicePhyIdByIndex(static_cast<uint32_t>(devId), devPhyId));

    Hccl::IpAddress eid;
    CHK_RET(GetEidByCommAddr(eid));
    auto &rdmaHandleMgr = Hccl::RdmaHandleManager::GetInstance();
    TRY_CATCH_RETURN(ctxHandle_ = static_cast<void *>(rdmaHandleMgr.GetByAddr(
                         devPhyId, Hccl::LinkProtoType::UB, eid, Hccl::PortDeploymentType::HOST_NET)));
    CHK_PTR_NULL(ctxHandle_);
    HCCL_INFO("[CpuUboeEndpoint::%s] devPhyId[%u], eid[%s], ctxHandle[%p].", __func__, devPhyId, eid.Describe().c_str(),
        ctxHandle_);

    std::shared_ptr<UbRegedMemMgr> regedMemMgr = nullptr;
    EXCEPTION_CATCH(regedMemMgr = std::make_shared<UbRegedMemMgr>(ENDPOINT_LOC_TYPE_HOST, COMM_PROTOCOL_UBOE),
                    return HCCL_E_PARA);
    CHK_SMART_PTR_NULL(regedMemMgr);

    regedMemMgr->rdmaHandle_ = ctxHandle_;
    regedMemMgr_ = regedMemMgr;

    return HCCL_SUCCESS;
}

HcclResult CpuUboeEndpoint::ServerSocketListen(const uint32_t port)
{
    Hccl::IpAddress ipAddr{};
    CHK_RET(CommAddrToIpAddress(endpointDesc_.commAddr, ipAddr));
    
    s32 devId = 0;
    u32 devPhyId = 0;
    CHK_RET(hrtGetDevice(&devId));
    CHK_RET(hrtGetDevicePhyIdByIndex(static_cast<uint32_t>(devId), devPhyId));

    Hccl::PortData localPort
        = Hccl::PortData(devPhyId, Hccl::PortDeploymentType::HOST_NET, Hccl::LinkProtoType::UB, 0, ipAddr);
    HCCL_INFO("[CpuUboeEndpoint::%s] devPhyId[%u], port[%u], ipAddress[%s].", __func__, devPhyId, port,
        ipAddr.Describe().c_str());

    uint32_t requestPort = port;
    CHK_RET(ServerSocketManager::GetInstance().ServerSocketStartListen(
        localPort, Hccl::NicType::HOST_NIC_TYPE, devPhyId, &requestPort));

    return HCCL_SUCCESS;
}

HcclResult CpuUboeEndpoint::ServerSocketStopListen(const uint32_t port)
{
    s32 devId = 0;
    CHK_RET(hrtGetDevice(&devId));
    u32 devPhyId = 0;
    CHK_RET(hrtGetDevicePhyIdByIndex(static_cast<uint32_t>(devId), devPhyId));

    Hccl::IpAddress ipAddr{};
    CHK_RET(CommAddrToIpAddress(endpointDesc_.commAddr, ipAddr));
    Hccl::PortData localPort
        = Hccl::PortData(devPhyId, Hccl::PortDeploymentType::HOST_NET, Hccl::LinkProtoType::UB, 0, ipAddr);
    HCCL_INFO("[CpuUboeEndpoint::%s] devPhyId[%u], port[%u], ipAddress[%s].", __func__, devPhyId, port,
        ipAddr.Describe().c_str());

    CHK_RET(ServerSocketManager::GetInstance().ServerSocketStopListen(localPort, Hccl::NicType::HOST_NIC_TYPE, port));
    return HCCL_SUCCESS;
}

HcclResult CpuUboeEndpoint::ServerSocketGetListenPort(uint32_t *port)
{
    std::lock_guard<std::mutex> lock(portMutex_);
    s32 devId = 0;
    CHK_RET(hrtGetDevice(&devId));

    u32 devPhyId = 0;
    CHK_RET(hrtGetDevicePhyIdByIndex(static_cast<uint32_t>(devId), devPhyId));

    // 已有监听端口则直接返回
    if (dynamicPort_ != Hccl::HCCL_INVALID_PORT) {
        *port = dynamicPort_;
        HCCL_INFO("[CpuUboeEndpoint::%s] already listening, return existing port[%u]", __func__, dynamicPort_);
        return HCCL_SUCCESS;
    }

    Hccl::IpAddress ipAddr{};
    CHK_RET(CommAddrToIpAddress(endpointDesc_.commAddr, ipAddr));
    Hccl::PortData localPort
        = Hccl::PortData(devPhyId, Hccl::PortDeploymentType::HOST_NET, Hccl::LinkProtoType::UB, 0, ipAddr);
    HCCL_INFO("[CpuUboeEndpoint::%s] devPhyId[%u], port[%u], ipAddress[%s].", __func__, devPhyId, port,
        ipAddr.Describe().c_str());

    uint32_t requestPort = 0;
    CHK_RET(ServerSocketManager::GetInstance().ServerSocketStartListen(
        localPort, Hccl::NicType::HOST_NIC_TYPE, devPhyId, &requestPort));
    if (requestPort == 0 || requestPort == Hccl::HCCL_INVALID_PORT) {
        HCCL_ERROR("[CpuUboeEndpoint::%s] get listen port failed, port is invalid.", __func__);
        return HCCL_E_NETWORK;
    }
    dynamicPort_ = requestPort;
    *port = dynamicPort_;

    return HCCL_SUCCESS;
}

HcclResult CpuUboeEndpoint::RegisterMemory(HcommMem mem, const char *memTag, void **memHandle)
{
    CHK_SMART_PTR_NULL(regedMemMgr_);
    CHK_RET(regedMemMgr_->RegisterMemory(mem, memTag, memHandle));
    return HCCL_SUCCESS;
}

HcclResult CpuUboeEndpoint::UnregisterMemory(void *memHandle)
{
    CHK_SMART_PTR_NULL(regedMemMgr_);
    CHK_RET(regedMemMgr_->UnregisterMemory(memHandle));
    return HCCL_SUCCESS;
}

HcclResult CpuUboeEndpoint::MemoryExport(void *memHandle, void **memDesc, uint32_t *memDescLen)
{
    CHK_SMART_PTR_NULL(regedMemMgr_);
    CHK_RET(regedMemMgr_->MemoryExport(endpointDesc_, memHandle, memDesc, memDescLen));
    return HCCL_SUCCESS;
}

HcclResult CpuUboeEndpoint::MemoryImport(const void *memDesc, uint32_t descLen, HcommMem *outMem)
{
    CHK_SMART_PTR_NULL(regedMemMgr_);
    CHK_RET(regedMemMgr_->MemoryImport(memDesc, descLen, outMem));
    return HCCL_SUCCESS;
}

HcclResult CpuUboeEndpoint::MemoryUnimport(const void *memDesc, uint32_t descLen)
{
    CHK_SMART_PTR_NULL(regedMemMgr_);
    CHK_RET(regedMemMgr_->MemoryUnimport(memDesc, descLen));
    return HCCL_SUCCESS;
}

HcclResult CpuUboeEndpoint::GetAllMemHandles(void **memHandles, uint32_t *memHandleNum)
{
    CHK_SMART_PTR_NULL(regedMemMgr_);
    CHK_RET(regedMemMgr_->GetAllMemHandles(memHandles, memHandleNum));
    return HCCL_SUCCESS;
}

} // namespace hcomm
