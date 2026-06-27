/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <type_traits>
#include <vector>

#include "gtest/gtest.h"
#include "hcomm_nic_plugin.h"

namespace {

std::string ReadRepoFile(const std::string &relativePath)
{
    const std::string fullPath = std::string(HCOMM_CODE_ROOT) + "/" + relativePath;
    std::ifstream file(fullPath);
    EXPECT_TRUE(file.is_open()) << fullPath;
    return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

void ExpectContains(const std::string &content, const std::string &expected)
{
    EXPECT_NE(content.find(expected), std::string::npos) << expected;
}

void ExpectNotContains(const std::string &content, const std::string &unexpected)
{
    EXPECT_EQ(content.find(unexpected), std::string::npos) << unexpected;
}

void ExpectBefore(const std::string &content, const std::string &first, const std::string &second)
{
    const auto firstPos = content.find(first);
    const auto secondPos = content.find(second);
    EXPECT_NE(firstPos, std::string::npos) << first;
    EXPECT_NE(secondPos, std::string::npos) << second;
    EXPECT_LT(firstPos, secondPos) << first << " should appear before " << second;
}

size_t CountFunctionPhysicalLines(const std::string &content, const std::string &functionName)
{
    const auto signaturePos = content.find("HostCpuRoceChannel::" + functionName + "(");
    EXPECT_NE(signaturePos, std::string::npos) << functionName;
    const auto lineStart = content.rfind('\n', signaturePos);
    const auto functionStart = (lineStart == std::string::npos) ? 0 : lineStart + 1;
    const auto bodyStart = content.find('{', signaturePos);
    EXPECT_NE(bodyStart, std::string::npos) << functionName;

    int depth = 0;
    for (auto pos = bodyStart; pos < content.size(); ++pos) {
        if (content[pos] == '{') {
            ++depth;
        } else if (content[pos] == '}') {
            --depth;
            if (depth == 0) {
                return static_cast<size_t>(std::count(content.begin() + functionStart, content.begin() + pos, '\n')) + 1;
            }
        }
    }

    ADD_FAILURE() << "Could not find end of " << functionName;
    return 0;
}

std::string RetiredHostName(const std::string &suffix)
{
    return std::string("hcomm_") + "host_" + suffix;
}

std::string RetiredHostSharedObject(const std::string &suffix)
{
    return std::string("lib") + RetiredHostName(suffix) + "_plugin.so";
}

TEST(ExperimentalNicPluginContract, ExportedAbiSignaturesRemainStable)
{
    static_assert(std::is_same<decltype(&HcommNicPluginGetInfo), HcommNicPluginGetInfoFunc>::value,
        "HcommNicPluginGetInfo signature must match the public ABI typedef");
    static_assert(std::is_same<decltype(&HcommNicPluginCreateEndpoint), HcommNicPluginCreateEndpointFunc>::value,
        "HcommNicPluginCreateEndpoint signature must match the public ABI typedef");
    static_assert(std::is_same<decltype(&HcommNicPluginCreateChannel), HcommNicPluginCreateChannelFunc>::value,
        "HcommNicPluginCreateChannel signature must match the public ABI typedef");
}

TEST(ExperimentalNicPluginContract, CmakeTargetsAndOutputNamesUseCpuEndpointNaming)
{
    const std::string cmake = ReadRepoFile("experimental/base_comm/nic_plugin/CMakeLists.txt");
    ExpectContains(cmake, "add_library(hcomm_cpu_roce_plugin SHARED");
    ExpectContains(cmake, "hcomm_experimental_plugin_common(hcomm_cpu_roce_plugin hcomm_cpu_roce_plugin)");
    ExpectContains(cmake, "add_library(hcomm_cpu_ub_plugin SHARED");
    ExpectContains(cmake, "hcomm_experimental_plugin_common(hcomm_cpu_ub_plugin hcomm_cpu_ub_plugin)");
    ExpectContains(cmake, "install(TARGETS hcomm_cpu_roce_plugin hcomm_cpu_ub_plugin");
    ExpectNotContains(cmake, RetiredHostName("roce_plugin"));
    ExpectNotContains(cmake, RetiredHostName("ub_plugin"));
}

TEST(ExperimentalNicPluginContract, ExperimentalPackageManifestUsesCpuPluginSharedObjects)
{
    const std::string commLibManifest = ReadRepoFile("scripts/package/module/ascend/CommLib.xml");
    ExpectNotContains(commLibManifest, "libhcomm_cpu_roce_plugin.so");
    ExpectNotContains(commLibManifest, "libhcomm_cpu_ub_plugin.so");

    const std::string experimentalManifest = ReadRepoFile("experimental/base_comm/nic_plugin/package/NicPlugin.xml");
    ExpectContains(experimentalManifest, "libhcomm_cpu_roce_plugin.so");
    ExpectContains(experimentalManifest, "libhcomm_cpu_ub_plugin.so");
    ExpectNotContains(experimentalManifest, RetiredHostSharedObject("roce"));
    ExpectNotContains(experimentalManifest, RetiredHostSharedObject("ub"));
}

TEST(ExperimentalNicPluginContract, PluginInfoUsesCpuNamesAndExpectedProtocols)
{
    const std::string rocePlugin = ReadRepoFile("experimental/base_comm/nic_plugin/host_roce_plugin.cc");
    ExpectContains(rocePlugin, "HCOMM_NIC_PLUGIN_INFO_VERSION");
    ExpectContains(rocePlugin, "HCOMM_NIC_PLUGIN_INFO_MAGIC_WORD");
    ExpectContains(rocePlugin, "\"hcomm_cpu_roce\"");
    ExpectContains(rocePlugin, "1U");
    ExpectContains(rocePlugin,
        "{COMM_PROTOCOL_ROCE, COMM_PROTOCOL_HCCS, COMM_PROTOCOL_HCCS, COMM_PROTOCOL_HCCS}");
    ExpectNotContains(rocePlugin, std::string("\"") + RetiredHostName("roce") + "\"");

    const std::string ubPlugin = ReadRepoFile("experimental/base_comm/nic_plugin/host_ub_plugin.cc");
    ExpectContains(ubPlugin, "HCOMM_NIC_PLUGIN_INFO_VERSION");
    ExpectContains(ubPlugin, "HCOMM_NIC_PLUGIN_INFO_MAGIC_WORD");
    ExpectContains(ubPlugin, "\"hcomm_cpu_ub\"");
    ExpectContains(ubPlugin, "2U");
    ExpectContains(ubPlugin,
        "{COMM_PROTOCOL_UBC_TP, COMM_PROTOCOL_UBC_CTP, COMM_PROTOCOL_RESERVED, COMM_PROTOCOL_RESERVED}");
    ExpectNotContains(ubPlugin, std::string("\"") + RetiredHostName("ub") + "\"");
}

TEST(ExperimentalNicPluginContract, ExportMacroKeepsExpectedSymbolNames)
{
    const std::string ops = ReadRepoFile("experimental/base_comm/nic_plugin/nic_plugin_ops.h");
    ExpectContains(ops, "extern \"C\" const HcommNicPluginInfo *HcommNicPluginGetInfo(void)");
    ExpectContains(ops, "extern \"C\" int32_t HcommNicPluginCreateEndpoint(const EndpointDesc *endpointDesc,");
    ExpectContains(ops, "extern \"C\" int32_t HcommNicPluginCreateChannel(void *epCtx,");
}

TEST(ExperimentalNicPluginContract, RoceRemoteMemTagsKeepOwnedStringStorage)
{
    const std::string roceChannelHeader = ReadRepoFile("experimental/base_comm/channel/host_cpu_roce_channel.h");
    const std::string roceChannel = ReadRepoFile("experimental/base_comm/channel/host_cpu_roce_channel.cc");

    ExpectContains(roceChannelHeader, "std::vector<std::string> rmtTagCopies_");
    ExpectContains(roceChannel, "rmtTagCopies_.emplace_back(rmtRmaBuffer->GetMemInfo())");
    ExpectContains(roceChannel, "memTags[i] = const_cast<char*>(rmtTagCopies_.back().c_str())");
    ExpectNotContains(roceChannel, "memTags[i] = const_cast<char*>(rmtRmaBuffer->GetMemInfo().c_str())");
}

TEST(ExperimentalNicPluginContract, HostRdmaConnectionCleansPartialCreateQpResources)
{
    const std::string rdmaConnectionHeader = ReadRepoFile("experimental/base_comm/comm_engine/host_rdma_connection.h");
    const std::string rdmaConnection = ReadRepoFile("experimental/base_comm/comm_engine/host_rdma_connection.cc");

    ExpectContains(rdmaConnectionHeader, "void CleanupCreateQpFailure(bool qpCreated)");
    ExpectContains(rdmaConnection, "void HostRdmaConnection::CleanupCreateQpFailure(bool qpCreated)");
    ExpectContains(rdmaConnection, "CleanupCreateQpFailure(false)");
    ExpectContains(rdmaConnection, "CleanupCreateQpFailure(true)");
    ExpectContains(rdmaConnection, "HcclResult hcclRet = Hccl::HrtRaCreateQpWithCq");
    ExpectNotContains(rdmaConnection, "CHK_RET(Hccl::HrtRaCreateQpWithCq");
}

TEST(ExperimentalNicPluginContract, DpuNotifyManagerSerializesBitmapAccessWithSingleMutex)
{
    const std::string notifyManagerHeader = ReadRepoFile(
        "experimental/base_comm/channel/dpu_notify/dpu_notify_manager.h");
    const std::string notifyManager = ReadRepoFile("experimental/base_comm/channel/dpu_notify/dpu_notify_manager.cc");

    ExpectContains(notifyManagerHeader, "std::mutex mtx_");
    ExpectNotContains(notifyManagerHeader, "mtxAlloc_");
    ExpectNotContains(notifyManagerHeader, "mtxFree_");
    ExpectContains(notifyManager, "std::lock_guard<std::mutex> lock(mtx_)");
    ExpectContains(notifyManager, "FreeNotifyIdsUnlocked(i, notifyIds)");
    ExpectNotContains(notifyManager, "FreeNotifyIds(i, notifyIds)");
}

TEST(ExperimentalNicPluginContract, HostCpuRoceHybridNotifyUsesTypedAtomicBuiltins)
{
    const std::string roceChannel = ReadRepoFile("experimental/base_comm/channel/host_cpu_roce_channel.cc");

    ExpectContains(roceChannel, "new (std::nothrow) uint32_t(0)");
    ExpectContains(roceChannel, "__atomic_load_n");
    ExpectContains(roceChannel, "__atomic_store_n");
    ExpectNotContains(roceChannel, "new (std::nothrow) int8_t[localNotifySize_]");
    ExpectNotContains(roceChannel, "reinterpret_cast<std::atomic<uint32_t>*>");
    ExpectNotContains(roceChannel, "*reinterpret_cast<uint32_t *>(localMemMsg_");
}

TEST(ExperimentalNicPluginContract, HostCpuRoceRdmaSliceMathKeepsUint64Lengths)
{
    const std::string roceChannel = ReadRepoFile("experimental/base_comm/channel/host_cpu_roce_channel.cc");

    ExpectContains(roceChannel, "CalculateQpSliceInfo");
    ExpectContains(roceChannel, "__builtin_mul_overflow");
    ExpectNotContains(roceChannel, "uint32_t tileLen =");
    ExpectNotContains(roceChannel, "uint32_t tileLenTail =");
    ExpectNotContains(roceChannel, "tailLen - (useQpNum - 1) * tileLen");
    ExpectNotContains(roceChannel, "len - (useQpNum - 1) * tileLen");
}

TEST(ExperimentalNicPluginContract, HostCpuRocePostRecvChecksLocalBufferSize)
{
    const std::string roceChannel = ReadRepoFile("experimental/base_comm/channel/host_cpu_roce_channel.cc");

    ExpectContains(roceChannel, "requiredRecvSize");
    ExpectContains(roceChannel, "MEM_BLOCK_SIZE");
    ExpectContains(roceChannel, "localRmaBuffers_[0]->GetSize()");
    ExpectContains(roceChannel, "recvsgList.addr");
}

TEST(ExperimentalNicPluginContract, HostCpuRoceReviewedFunctionsStayShort)
{
    const std::string roceChannelHeader = ReadRepoFile("experimental/base_comm/channel/host_cpu_roce_channel.h");
    const std::string roceChannel = ReadRepoFile("experimental/base_comm/channel/host_cpu_roce_channel.cc");
    const std::vector<std::string> reviewedFunctions = {
        "ParseInputParam",
        "ExchangeData",
        "GetUserRemoteMem",
        "NotifyWait",
        "WaitForFenceCompletion",
        "ExchangeCapability",
    };

    for (const auto &functionName : reviewedFunctions) {
        EXPECT_LE(CountFunctionPhysicalLines(roceChannel, functionName), 50U) << functionName;
    }

    const std::vector<std::string> helperNames = {
        "ParseEndpointParam",
        "ParseChannelParam",
        "ParseLocalMemHandles",
        "ParseRoceCapabilities",
        "BuildLocalExchangeData",
        "ExchangePackedData",
        "ParseRemoteExchangeData",
        "PopulateUserRemoteMemCache",
        "SetUserRemoteMemOutput",
        "PollNotifyCq",
        "CompleteNotifyWait",
        "WaitForQpFenceCompletion",
        "CheckFenceCompletions",
        "BuildLocalCapability",
        "ExchangeCapabilityData",
        "ParseRemoteCapability",
        "NegotiateHybridMode",
    };

    for (const auto &helperName : helperNames) {
        ExpectContains(roceChannelHeader, helperName);
        ExpectContains(roceChannel, std::string("HostCpuRoceChannel::") + helperName);
    }
}

TEST(ExperimentalNicPluginContract, HostCpuUrmaFenceStateIsSerializedWithDataPlane)
{
    const std::string urmaChannel = ReadRepoFile("experimental/base_comm/channel/host_cpu_urma_channel.cc");

    ExpectContains(urmaChannel, "std::lock_guard<std::mutex> lock(fenceMutex_)");
    ExpectBefore(urmaChannel, "std::lock_guard<std::mutex> lock(fenceMutex_)",
        "urmaWriteWr.flag.bs.place_order = (fenceFlag_ == true ? 2 : 1)");
    ExpectContains(urmaChannel, "wqeNum_++");
    ExpectContains(urmaChannel, "fenceFlag_ = false");
}

TEST(ExperimentalNicPluginContract, HostCpuUrmaMemExportOwnsIndependentDescriptors)
{
    const std::string urmaMemHeader = ReadRepoFile("experimental/base_comm/comm_mem/urma_mem.h");
    const std::string urmaMem = ReadRepoFile("experimental/base_comm/comm_mem/urma_mem.cc");

    ExpectContains(urmaMemHeader, "exportedMemDescs_");
    ExpectContains(urmaMemHeader, "std::shared_ptr<std::vector<char>>");
    ExpectContains(urmaMem, "BuildMemDesc(endpointDesc, localUbRmaBuffer, *exportedMemDesc)");
    ExpectContains(urmaMem, "exportedMemDescs_[localUbRmaBuffer].push_back(exportedMemDesc)");
    ExpectContains(urmaMem, "exportedMemDescs_.erase(buffer)");
    ExpectNotContains(urmaMem, "localUbRmaBuffer->Desc");
}

TEST(ExperimentalNicPluginContract, RegedMemMgrDoesNotExposeRdmaHandleAsPublicState)
{
    const std::string regedMemMgrHeader = ReadRepoFile("experimental/base_comm/comm_mem/reged_mem_mgr.h");
    const std::string cpuUrmaEndpoint = ReadRepoFile("experimental/base_comm/endpoint/cpu_urma_endpoint.cc");
    const std::string cpuRoceEndpoint = ReadRepoFile("experimental/base_comm/endpoint/cpu_roce_endpoint.cc");

    ExpectContains(regedMemMgrHeader, "void SetRdmaHandle(RdmaHandle rdmaHandle)");
    ExpectContains(regedMemMgrHeader, "RdmaHandle GetRdmaHandle() const");
    ExpectContains(regedMemMgrHeader, "protected:");
    ExpectContains(regedMemMgrHeader, "RdmaHandle rdmaHandle_{nullptr}");
    ExpectContains(cpuUrmaEndpoint, "regedMemMgr_->SetRdmaHandle(ctxHandle_)");
    ExpectContains(cpuRoceEndpoint, "regedMemMgr_->SetRdmaHandle(ctxHandle_)");
    ExpectContains(cpuRoceEndpoint, "regedMemMgr_->GetRdmaHandle()");
    ExpectNotContains(cpuUrmaEndpoint, "regedMemMgr_->rdmaHandle_");
    ExpectNotContains(cpuRoceEndpoint, "regedMemMgr_->rdmaHandle_");
}

} // namespace
