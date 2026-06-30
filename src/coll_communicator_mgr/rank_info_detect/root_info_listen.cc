/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "root_info_listen.h"
#include <limits>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>
#include "env_config/env_config.h"
#include "host_socket_handle_manager.h"
#include "port.h"
#ifdef HCOMM_ROOTINFO_USE_SERVER_SOCKET_MANAGER
#include "server_socket_manager.h"
#endif
#include "socket.h"

namespace Hccl {
namespace {
constexpr u32 HOST_CONTROL_BASE_PORT = 60000;

#ifndef HCOMM_ROOTINFO_USE_SERVER_SOCKET_MANAGER
struct RootInfoListenEntry {
    std::unique_ptr<Socket> socket;
    u32 refCount{0};
};

using RootInfoListenMap = std::unordered_map<PortData, std::unordered_map<u32, RootInfoListenEntry>>;

std::mutex &GetRootInfoListenMutex()
{
    static std::mutex listenMutex;
    return listenMutex;
}

RootInfoListenMap &GetRootInfoListenMap()
{
    static RootInfoListenMap listenMap;
    return listenMap;
}
#endif

PortData MakeRootInfoHostPort(u32 devPhyId, const IpAddress &hostIp)
{
    HostNetPortType portType(ConnectProtoType::TCP);
    return PortData(static_cast<RankId>(devPhyId), portType, 0, hostIp);
}

std::vector<SocketPortRange> ResolveRootInfoListenRanges(u32 devPhyId, u32 requestedPort)
{
    if (requestedPort != HCCL_INVALID_PORT) {
        return {{requestedPort, requestedPort}};
    }

    auto portRange = EnvConfig::GetInstance().GetHostNicConfig().GetHostSocketPortRange();
    if (!portRange.empty()) {
        return portRange;
    }

    u32 basePort = EnvConfig::GetInstance().GetHostNicConfig().GetIfBasePort();
    if (basePort != HCCL_INVALID_PORT) {
        u32 listenPort = basePort + devPhyId;
        return {{listenPort, listenPort}};
    }

    return {{HOST_CONTROL_BASE_PORT, HOST_CONTROL_BASE_PORT + 15}};
}

#ifndef HCOMM_ROOTINFO_USE_SERVER_SOCKET_MANAGER
HcclResult TryStartRootInfoListen(const PortData &localPort, u32 devPhyId, u32 requestedPort, u32 &actualPort)
{
    auto &listenMap = GetRootInfoListenMap();
    auto localIt = listenMap.find(localPort);
    if (localIt != listenMap.end()) {
        auto portIt = localIt->second.find(requestedPort);
        if (portIt != localIt->second.end()) {
            CHK_PRT_RET(portIt->second.refCount == std::numeric_limits<u32>::max(),
                HCCL_ERROR("[TryStartRootInfoListen] port[%u] listening count overflow.", requestedPort),
                HCCL_E_INTERNAL);
            portIt->second.refCount++;
            actualPort = requestedPort;
            HCCL_INFO("[TryStartRootInfoListen] reuse rootInfo listen socket, port[%u], refCount[%u].",
                actualPort, portIt->second.refCount);
            return HCCL_SUCCESS;
        }
    }

    SocketHandle socketHandle = nullptr;
    EXCEPTION_CATCH(socketHandle = HostSocketHandleManager::GetInstance().Create(devPhyId, localPort.GetAddr()),
        return HCCL_E_PARA);

    std::unique_ptr<Socket> serverSocket;
    EXCEPTION_CATCH(serverSocket = std::make_unique<Socket>(
        socketHandle, localPort.GetAddr(), requestedPort, localPort.GetAddr(), "root_info_listen",
        SocketRole::SERVER, NicType::HOST_NIC_TYPE), return HCCL_E_PARA);

    u32 listenPort = requestedPort;
    bool listenSuccess = false;
    EXCEPTION_CATCH(listenSuccess = serverSocket->Listen(listenPort), return HCCL_E_INTERNAL);
    CHK_PRT_RET(!listenSuccess, HCCL_INFO("[TryStartRootInfoListen] listen failed, port[%u].", requestedPort),
        HCCL_E_INTERNAL);

    RootInfoListenEntry listenEntry;
    listenEntry.socket = std::move(serverSocket);
    listenEntry.refCount = 1;
    listenMap[localPort][listenPort] = std::move(listenEntry);
    actualPort = listenPort;
    return HCCL_SUCCESS;
}
#endif
} // namespace

HcclResult StartRootInfoListen(u32 devPhyId, const IpAddress &hostIp, u32 requestedPort, u32 &actualPort)
{
    PortData localPort = MakeRootInfoHostPort(devPhyId, hostIp);
    std::vector<SocketPortRange> portRanges = ResolveRootInfoListenRanges(devPhyId, requestedPort);
#ifdef HCOMM_ROOTINFO_USE_SERVER_SOCKET_MANAGER
    for (const auto &range : portRanges) {
        for (u32 port = range.min; port <= range.max; ++port) {
            u32 listenPort = port;
            HcclResult ret = hcomm::ServerSocketManager::GetInstance().ServerSocketStartListen(
                localPort, NicType::HOST_NIC_TYPE, devPhyId, &listenPort);
            if (ret == HCCL_SUCCESS) {
                actualPort = listenPort;
                HCCL_INFO("[StartRootInfoListen] listen success, hostIp[%s], port[%u].",
                    hostIp.Describe().c_str(), actualPort);
                return HCCL_SUCCESS;
            }
            HCCL_INFO("[StartRootInfoListen] listen failed, hostIp[%s], port[%u], ret[0x%016llx].",
                hostIp.Describe().c_str(), port, HCCL_ERROR_CODE(ret));
            if (port == std::numeric_limits<u32>::max()) {
                break;
            }
        }
    }
#else
    std::lock_guard<std::mutex> lock(GetRootInfoListenMutex());
    for (const auto &range : portRanges) {
        for (u32 port = range.min; port <= range.max; ++port) {
            u32 listenPort = port;
            HcclResult ret = TryStartRootInfoListen(localPort, devPhyId, port, listenPort);
            if (ret == HCCL_SUCCESS) {
                actualPort = listenPort;
                HCCL_INFO("[StartRootInfoListen] listen success, hostIp[%s], port[%u].",
                    hostIp.Describe().c_str(), actualPort);
                return HCCL_SUCCESS;
            }
            HCCL_INFO("[StartRootInfoListen] listen failed, hostIp[%s], port[%u], ret[0x%016llx].",
                hostIp.Describe().c_str(), port, HCCL_ERROR_CODE(ret));
            if (port == std::numeric_limits<u32>::max()) {
                break;
            }
        }
    }
#endif

    HCCL_ERROR("[StartRootInfoListen] all rootInfo listen candidate ports failed, hostIp[%s].",
        hostIp.Describe().c_str());
    return HCCL_E_INTERNAL;
}

HcclResult StopRootInfoListen(u32 devPhyId, const IpAddress &hostIp, u32 listenPort)
{
    PortData localPort = MakeRootInfoHostPort(devPhyId, hostIp);
#ifdef HCOMM_ROOTINFO_USE_SERVER_SOCKET_MANAGER
    HcclResult ret = hcomm::ServerSocketManager::GetInstance().ServerSocketStopListen(
        localPort, NicType::HOST_NIC_TYPE, listenPort);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[StopRootInfoListen] stop listen failed, hostIp[%s], port[%u], ret[0x%016llx].",
            hostIp.Describe().c_str(), listenPort, HCCL_ERROR_CODE(ret)), ret);
#else
    std::lock_guard<std::mutex> lock(GetRootInfoListenMutex());
    auto &listenMap = GetRootInfoListenMap();
    auto localIt = listenMap.find(localPort);
    CHK_PRT_RET(localIt == listenMap.end() || localIt->second.find(listenPort) == localIt->second.end(),
        HCCL_ERROR("[StopRootInfoListen] port is not listening, hostIp[%s], port[%u].",
            hostIp.Describe().c_str(), listenPort), HCCL_E_NOT_FOUND);

    auto &listenEntry = localIt->second[listenPort];
    CHK_PRT_RET(listenEntry.refCount == 0,
        HCCL_ERROR("[StopRootInfoListen] port[%u] listening count already zero.", listenPort), HCCL_E_INTERNAL);
    listenEntry.refCount--;
    if (listenEntry.refCount == 0) {
        if (listenEntry.socket != nullptr) {
            listenEntry.socket->Destroy();
            listenEntry.socket.reset();
        }
        localIt->second.erase(listenPort);
    }
    if (localIt->second.empty()) {
        listenMap.erase(localIt);
    }
#endif
    HCCL_INFO("[StopRootInfoListen] stop listen success, hostIp[%s], port[%u].",
        hostIp.Describe().c_str(), listenPort);
    return HCCL_SUCCESS;
}

} // namespace Hccl
