/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "my_rank.h"
#include "hcomm_c_adpt.h"
#include "hcomm_res.h"
#include "channel.h"
#include "endpoint_pair.h"
#include "hccl_res.h"
#include "../common/loggers/channel_logger.h"  // 日志记录器
#include "hcclCommDfx.h"
#include "env_config/env_config.h"
#include "config/env_config.h"
#include "channel_process.h"
#include "dlprof_function.h"
#include "config_log.h"
#include "comm_config_pub.h"
#include "create_channels_sink_desc.h"
#include "rdma_handle_manager.h"
#include "adapter_rts.h"
#include <thread>
#include <algorithm>

using namespace hcomm;

namespace MyRankUtils {

static uint32_t ResolveUbCommDomainQos(const hccl::CommConfig &commConfig)
{
    if (commConfig.GetConfigHcclQos() == HCCL_COMM_QOS_CONFIG_NOT_SET) {
        return EnvConfig::UB_QOS_DEFAULT;
    }
    return commConfig.GetConfigHcclQos();
}

HcommChannelDesc ChannelDescHccl2Hcomm(const HcclChannelDesc &hcclDesc, const hccl::CommConfig &commConfig)
{
    HcommChannelDesc hcommDesc{};
    (void)HcommChannelDescInit(&hcommDesc, 1);
    hcommDesc.remoteEndpoint = hcclDesc.remoteEndpoint;
    hcommDesc.notifyNum = hcclDesc.notifyNum;
    hcommDesc.memHandles = reinterpret_cast<HcommMemHandle *>(hcclDesc.memHandles);
    hcommDesc.memHandleNum = hcclDesc.memHandleNum;
    (void)memcpy_s(hcommDesc.raws, sizeof(hcommDesc.raws), hcclDesc.raws, sizeof(hcclDesc.raws));
    
    if (hcclDesc.channelProtocol == COMM_PROTOCOL_ROCE) {
        hcommDesc.roceAttr.retryCnt = hcclDesc.roceAttr.retryCnt;
        hcommDesc.roceAttr.retryInterval = hcclDesc.roceAttr.retryInterval;
        hcommDesc.roceAttr.sl = hcclDesc.roceAttr.sl;
        hcommDesc.roceAttr.tc = hcclDesc.roceAttr.tc;
        return hcommDesc;
    }
    if (hcclDesc.channelProtocol == COMM_PROTOCOL_UBC_CTP ||
        hcclDesc.channelProtocol == COMM_PROTOCOL_UBC_TP ||
        hcclDesc.channelProtocol == COMM_PROTOCOL_UBOE) {
        hcommDesc.qos = ResolveUbCommDomainQos(commConfig);
    }
    return hcommDesc;
}

/* 公共模块函数返回值定义，跟业务层同步 */
const std::unordered_map<CommProtocol, std::string> HCOM_COMM_PROTOCOL_STR_MAP = {
    {COMM_PROTOCOL_RESERVED, "RESERVED"},
    {COMM_PROTOCOL_HCCS, "HCCS"},
    {COMM_PROTOCOL_ROCE, "ROCE"},
    {COMM_PROTOCOL_PCIE, "PCIE"},
    {COMM_PROTOCOL_SIO, "SIO"},
    {COMM_PROTOCOL_UBC_CTP, "UBC_CTP"},
    {COMM_PROTOCOL_UBC_TP, "UBC_TP"},
    {COMM_PROTOCOL_UB_MEM, "UB_MEM"},
    {COMM_PROTOCOL_UBOE, "UBOE"}
};

inline std::string GetCommProtocolEnumStr(CommProtocol protocol)
{
    auto iter = HCOM_COMM_PROTOCOL_STR_MAP.find(protocol);
    if (iter == HCOM_COMM_PROTOCOL_STR_MAP.end()) {
        return "CommProtocol(" + std::to_string(protocol) + ")";
    } else {
        return iter->second;
    }
}

const std::unordered_map<CommEngine, std::string> HCOM_COMM_ENGINE_STR_MAP = {
    {COMM_ENGINE_RESERVED, "RESERVED"},
    {COMM_ENGINE_CPU, "CPU"},
    {COMM_ENGINE_CPU_TS, "CPU_TS"},
    {COMM_ENGINE_AICPU, "AICPU"},
    {COMM_ENGINE_AICPU_TS, "AICPU_TS"},
    {COMM_ENGINE_AIV, "AIV"},
    {COMM_ENGINE_CCU, "CCU"}
};

inline std::string GetCommEngineEnumStr(CommEngine engine)
{
    auto iter = HCOM_COMM_ENGINE_STR_MAP.find(engine);
    if (iter == HCOM_COMM_ENGINE_STR_MAP.end()) {
        return "CommEngine(" + std::to_string(engine) + ")";
    } else {
        return iter->second;
    }
}

} // namespace MyRankUtils

namespace hccl {

constexpr uint32_t UNREUSE_CHANNEL_IDX = 0xFFFFFFFF;

MyRank::MyRank(aclrtBinHandle binHandle, uint32_t rankId, const CommConfig &config, const ManagerCallbacks &callbacks,
    RankGraph *rankGraph,
    const Hccl::RankIpPortMapPtr& rankIpPortMap)
    : binHandle_(binHandle),
      rankId_(rankId),
      config_(config),
      callbacks_(callbacks),
      rankGraph_(rankGraph),
      rankIpPortMap_(rankIpPortMap)
{
}

MyRank::~MyRank()
{
    HCCL_INFO("[MyRank][~MyRank] MyRank deinit");
    // 析构有时序要求
    rankPairMgr_ = nullptr; // 内部会销毁channel，可能需要返还endpoint与ccu资源
    endpointMgr_ = nullptr; // 内部会销毁endpoint，可能需要返回ccu资源
    ccuResContainer_ = nullptr;  // 内部清理CCU资源，关闭CCU通道
    commMems_ = nullptr;
    nsRecoveryProcessor_ = nullptr;
}

HcclResult MyRank::GetLocalTlsStatus(Hccl::TlsStatus &tlsStatus) const
{
    tlsStatus = Hccl::TlsStatus::UNKNOWN;
    s32 deviceLogicId = -1;
    u32 devicePhyId = INVALID_UINT;
    CHK_RET(hrtGetDevice(&deviceLogicId));
    CHK_RET(hrtGetDevicePhyIdByIndex(static_cast<u32>(deviceLogicId), devicePhyId));

    RaInfo info{};
    info.mode = NetworkMode::NETWORK_OFFLINE;
    info.phyId = devicePhyId;
    return Hccl::HrtRaGetTlsStatus(&info, tlsStatus);
}

constexpr uint32_t DEFAULT_MODE = 0;
constexpr uint32_t AICPU_TS_MODE = 2;
constexpr uint32_t CCU_MS_MODE = 5;
constexpr uint32_t CCU_SCHED_MODE = 6;
HcclResult MyRank::TryInitCcuInstance()
{
    auto ccuInitRet = ccuResContainer_->ChangeMode(opExpansionMode_);
    // ccu驱动拉起失败，直接回退至aicpu ts
    if (ccuInitRet == HcclResult::HCCL_E_AGAIN) {
        opExpansionMode_ = AICPU_TS_MODE;
        ccuResContainer_ = nullptr;
        HCCL_RUN_WARNING("[MyRank][%s] failed to init ccu driver, "
            "fallback to aicpu, rankId[%u].", __func__, rankId_);
        return HcclResult::HCCL_SUCCESS;
    }

    // ccu通信域数量过多，导致资源不足
    if (ccuInitRet == HcclResult::HCCL_E_UNAVAIL) {
        // 如果是ccu ms模式，回退至ccu调度模式重试
        // 复用原有的ccuResContainer，回退到ccu sched时不需要重复拉起ccu驱动
        if (opExpansionMode_ == CCU_MS_MODE) {
            opExpansionMode_ = CCU_SCHED_MODE;
            CHK_RET(TryInitCcuInstance()); // 至多递归一次
            return HcclResult::HCCL_SUCCESS;
        }

        // 其余模式资源不足回退至aicpu ts
        opExpansionMode_ = AICPU_TS_MODE;
        ccuResContainer_ = nullptr;
        HCCL_RUN_WARNING("[MyRank][%s] ccu resouces are unavailable, "
            "fallback to aicpu, rankId[%u].", __func__, rankId_);
        return HcclResult::HCCL_SUCCESS;
    }

    // 预期外返回值属于错误
    if (ccuInitRet != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[%s] failed, ret[%d] is not expected.",
            __func__, ccuInitRet);
        ccuResContainer_ = nullptr;
        return ccuInitRet;
    }

    // ccu资源申请成功
    return HcclResult::HCCL_SUCCESS;
}

HcclResult MyRank::GetDevicePortInternal(uint32_t rank, uint32_t *devPort, EndpointLocType locType)
{
    CHK_PTR_NULL(devPort);
    CHK_PTR_NULL(rankGraph_);

    DevType devType;
    CHK_RET(hrtGetDeviceType(devType));
    // v1 模式 (mode_ == 0): 强制转换为 RankGraphV1 调用 GetDevicePort
    // v2 模式 (mode_ != 0): 使用 rankGraph_->GetDevicePort()
    if (devType == DevType::DEV_TYPE_910B) {
        RankGraphV1* rankGraphV1 = static_cast<RankGraphV1*>(rankGraph_);
        CHK_RET(rankGraphV1->GetDevicePort(rank, devPort));
    } else {
        CHK_RET(rankGraph_->GetListenPort(rank, devPort, locType));
    }
    return HCCL_SUCCESS;
}

HcclResult MyRank::Init(HcclMem cclBuffer, const uint32_t opExpansionMode, uint32_t rankNum)
{
    // EXCEPTION_HANDLE_BEGIN
     // ns recovery processor初始化
    EXECEPTION_CATCH(nsRecoveryProcessor_ = std::make_unique<NsRecoveryProcessor>(), return HCCL_E_PTR);
    
    // 创建通信内存管理器
    EXECEPTION_CATCH(commMems_ = std::make_unique<CommMems>(config_.GetConfigBufferSize()), return HCCL_E_PTR);

    // 初始化通信内存
    CHK_RET(commMems_->Init(cclBuffer));

    EXECEPTION_CATCH(engineCtxs_ = std::make_unique<EngineCtxs>(), return HCCL_E_PTR);

    // 通信域配置config优先级更高，当配置默认展开模式时，读取环境变量配置
    opExpansionMode_ = opExpansionMode;
    if (opExpansionMode_ == DEFAULT_MODE) {
        // 环境变量模块已处理，当用户未配置时，输出ccu sched模式
        auto accelerator = Hccl::EnvConfig::GetInstance().GetAlgoConfig().GetHcclAccelerator();
        HCCL_RUN_INFO("[MyRank][%s] set op expansion mode by env[%s].",
            __func__, accelerator.Describe().c_str());
        opExpansionMode_ = static_cast<uint32_t>(accelerator);
    }

    // 仅自定义算子ccu流程初始化资源
    const char *opModeEnv = getenv("HCCL_CCU_CUSTOM_OP_MODE");
    if ((opModeEnv != nullptr && strcmp(opModeEnv, "1") == 0) && !ccuResContainer_ && rankNum != 1 &&
        (opExpansionMode_ == CCU_MS_MODE || opExpansionMode_ == CCU_SCHED_MODE)) {
        const uint32_t originOpExpansionMode = opExpansionMode_; // 记录原始加速模式，避免中间执行修改后丢失
        ccuResContainer_.reset(new (std::nothrow)CcuResContainer());
        CHK_PTR_NULL(ccuResContainer_);
        auto ret = TryInitCcuInstance();
        if (ret != HcclResult::HCCL_SUCCESS) { // 申请成功与回退成功都属于成功，其他均非预期
            HCCL_ERROR("[MyRank][%s] failed to init ccu instance, op expansion mode[%u].",
                __func__, originOpExpansionMode);
            return ret;
        }
    }

    // 创建端点管理器
    EXECEPTION_CATCH(endpointMgr_ = std::make_unique<hcomm::EndpointMgr>(), return HCCL_E_PTR);

    // rankPairMgr_初始化
    EXECEPTION_CATCH(rankPairMgr_ = std::make_unique<RankPairMgr>(rankIpPortMap_), return HCCL_E_PTR);

    DlProfFunction::GetInstance().DlProfFunctionInit();
    // EXCEPTION_HANDLE_END
    return HCCL_SUCCESS;
}

HcclResult MyRank::QueryListenPort(uint32_t localRank, uint32_t remoteRank, const EndpointDesc &localEndpointDesc,
        const EndpointDesc &remoteEndpointDesc, uint32_t &listenPort, HcommChannelDesc &hcommDesc)
{
    // 查询rmtRankId对应的devPort
    uint32_t rmtPort = 0;
    CHK_RET(GetDevicePortInternal(remoteRank, &rmtPort, remoteEndpointDesc.loc.locType));
    if (rmtPort > Hccl::MAX_VALUE_TCPPORT) {
        HCCL_ERROR("[%s] Invalid port[%u] of Rank[%u]", __func__, rmtPort, remoteRank);
        return HCCL_E_PARA;
    }
    // 查询该socket链接的server端监听的端口（监听方的选择策略需要跟SocketConfig中保持一致）
    Hccl::IpAddress localIpAddr{};
    Hccl::IpAddress remoteIpAddr{};
    CHK_RET(CommAddrToIpAddress(localEndpointDesc.commAddr, localIpAddr));
    CHK_RET(CommAddrToIpAddress(remoteEndpointDesc.commAddr, remoteIpAddr));
    if (localIpAddr < remoteIpAddr) {
        // 查询localRankId对应的devPort
        CHK_RET(GetDevicePortInternal(localRank, &listenPort, localEndpointDesc.loc.locType));
        hcommDesc.role = HcommSocketRole::HCOMM_SOCKET_ROLE_SERVER;
        if (listenPort > Hccl::MAX_VALUE_TCPPORT) {
            HCCL_ERROR("[%s] Invalid port[%u] of Rank[%u]", __func__, listenPort, localRank);
            return HCCL_E_PARA;
        }
        hcommDesc.port = (uint16_t)listenPort; // HcommChannelDesc.port中填监听端口号
    } else {
        listenPort = rmtPort;
        hcommDesc.role = HcommSocketRole::HCOMM_SOCKET_ROLE_CLIENT;
        hcommDesc.port = (uint16_t)rmtPort; // HcommChannelDesc.port中填对端端口号(此场景下对端端口号也就是监听端口号)
    }

    return HCCL_SUCCESS;
}

HcclResult MyRank::GetEndpointPairFromChannel(const HcclChannelDesc &channelDesc, uint32_t channelIndex, uint32_t channelNum,
    uint32_t &remoteRank, hcomm::EndpointPair* &endpointPair, RankPair* &rankPair)
{
    remoteRank = channelDesc.remoteRank;
    HCCL_INFO("[%s][%u/%u] remoteRank[%u] localProtocol[%d] remoteProtocol[%d]",
        __func__, channelIndex + 1, channelNum, remoteRank, channelDesc.localEndpoint.protocol, channelDesc.remoteEndpoint.protocol);

    const RankIdPair rankIdPair = std::make_pair(rankId_, remoteRank);
    const EndpointDescPair endpointDescPair = std::make_pair(channelDesc.localEndpoint, channelDesc.remoteEndpoint);
    CHK_RET(rankPairMgr_->Get(rankIdPair, rankPair));
    CHK_PTR_NULL(rankPair);
    CHK_RET(rankPair->GetEndpointPair(endpointDescPair, endpointPair));
    CHK_PTR_NULL(endpointPair);
    return HCCL_SUCCESS;
}

inline std::string AddProtocolToSocketTag(const std::string &socketTag, const HcclChannelDesc* channelDescs)
{
    std::string newSocketTag = socketTag + "_protocol_" + std::to_string(channelDescs->channelProtocol);
 	return newSocketTag;
}

HcclResult MyRank::BatchServerInitForChannels(const HcclChannelDesc* channelDescs, uint32_t channelNum,
    const std::string &socketTag, ReuseSocketIdxMap &reuseSocketIdxMap)
{
    // 批量获取socket，与server监听隔离开
    for (uint32_t i = 0; i < channelNum; ++i) {
        hcomm::EndpointPair* endpointPair = nullptr;
        RankPair* rankPair = nullptr;
        uint32_t remoteRank = 0;

        CHK_RET(GetEndpointPairFromChannel(channelDescs[i], i, channelNum, remoteRank, endpointPair, rankPair));

        if (reuseSocketIdxMap.find(rankPair) == reuseSocketIdxMap.end()) {
            std::unordered_map<hcomm::EndpointPair*, u32> endpointPair2Idx{};
            endpointPair2Idx.emplace(endpointPair, 0);
            reuseSocketIdxMap.emplace(rankPair, endpointPair2Idx);
        } else if (reuseSocketIdxMap[rankPair].find(endpointPair) == reuseSocketIdxMap[rankPair].end()) {
            reuseSocketIdxMap[rankPair].emplace(endpointPair, 0);
        }
        u32& reuseIdx = reuseSocketIdxMap[rankPair][endpointPair];

        uint32_t devicePhyId;
        uint32_t remoteDevicePhyId;
        rankGraph_->GetDeviceId(rankId_, &devicePhyId);
        rankGraph_->GetDeviceId(remoteRank, &remoteDevicePhyId);

        const std::string socketTagAddProto = AddProtocolToSocketTag(socketTag, &channelDescs[i]);
 	    auto ret = endpointPair->ServerInit(rankId_, remoteRank, socketTagAddProto, reuseIdx, devicePhyId, remoteDevicePhyId);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s] ServerInitFailed, channelIndex[%u], remoteRank[%u], protocol[%d] reuseIdx[%u]",
                __func__, i, remoteRank, channelDescs[i].localEndpoint.protocol, reuseIdx),
            ret);

        HCCL_INFO("[%s][%u/%u] server listen successfully, remoteRank[%u], reuseIdx[%u]",
            __func__, i + 1, channelNum, remoteRank, reuseIdx);
    }
    return HCCL_SUCCESS;
}

HcclResult MyRank::BatchGetSocketsForChannels(const HcclChannelDesc* channelDescs, uint32_t channelNum,
    const std::string &socketTag, std::vector<HcommChannelDesc> &hcommDescs,
    ReuseSocketIdxMap &reuseSocketIdxMap)
{
    for (uint32_t i = 0; i < channelNum; ++i) {
        hcomm::EndpointPair* endpointPair = nullptr;
        RankPair* rankPair = nullptr;
        uint32_t remoteRank = 0;

        CHK_RET(GetEndpointPairFromChannel(channelDescs[i], i, channelNum, remoteRank, endpointPair, rankPair));

        uint32_t listenPort = 0;
        CHK_RET(QueryListenPort(rankId_, remoteRank, channelDescs[i].localEndpoint, channelDescs[i].remoteEndpoint, listenPort, hcommDescs[i]));

        u32& reuseIdx = reuseSocketIdxMap[rankPair][endpointPair];
        uint32_t devicePhyId;
        uint32_t remoteDevicePhyId;
        rankGraph_->GetDeviceId(rankId_, &devicePhyId);
        rankGraph_->GetDeviceId(remoteRank, &remoteDevicePhyId);
        HCCL_INFO("[MyRank][BatchCreateSockets] rankId_[%u] devicePhyId[%u]", rankId_, devicePhyId);
        HCCL_INFO("[MyRank][BatchCreateSockets] rankId_[%u] devicePhyId[%u]", remoteRank, remoteDevicePhyId);
        Hccl::Socket* socket = nullptr;
        const std::string socketTagAddProto = AddProtocolToSocketTag(socketTag, &channelDescs[i]);
        auto ret = endpointPair->GetConnectedSocket(rankId_, remoteRank, socketTagAddProto, reuseIdx, listenPort, socket, devicePhyId, remoteDevicePhyId);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s] failed to get socket, channelIndex[%u], remoteRank[%u], protocol[%d], reuseIdx[%u], tag[%s]",
                __func__, i, remoteRank, channelDescs[i].localEndpoint.protocol, reuseIdx, socketTagAddProto.c_str()),
            ret);
        CHK_PTR_NULL(socket);

        hcommDescs[i].socket = reinterpret_cast<HcommSocket>(socket);

        HCCL_INFO("[%s][%u/%u] socket created successfully, remoteRank[%u], socket[%p] reuseIdx[%u]",
            __func__, i + 1, channelNum, remoteRank, socket, reuseIdx);
        reuseIdx++;
    }
    return HCCL_SUCCESS;
}

HcclResult MyRank::BatchCreateSockets(const HcclChannelDesc* channelDescs, uint32_t channelNum,
        const std::string &socketTag, std::vector<HcommChannelDesc> &hcommDescs)
{
    CHK_PTR_NULL(channelDescs);
    CHK_PRT_RET(channelNum == 0,
        HCCL_ERROR("[%s] invalid param: channelNum is zero", __func__), HCCL_E_PARA);

    ReuseSocketIdxMap reuseSocketIdxMap{};
    // socket服务器首先监听
    CHK_RET(BatchServerInitForChannels(channelDescs, channelNum, socketTag, reuseSocketIdxMap));
    // socket添加白名单以及进行连接，获取最后的socket
    CHK_RET(BatchGetSocketsForChannels(channelDescs, channelNum, socketTag, hcommDescs, reuseSocketIdxMap));
    return HCCL_SUCCESS;
}

constexpr uint32_t MEM_HANDLE_NUM_MAX = 256;  // memHandleNum的默认限制最大为256
constexpr uint32_t NOTIFY_NUM_MAX = 64; // notifynum 的默认限制最大为64

HcclResult MyRank::CheckChannelParam(CommEngine engine, const HcclChannelDesc* channelDesc,
    uint32_t channelNum) const
{
    for (u32 index = 0; index < channelNum; ++index) {
        if (engine == COMM_ENGINE_AIV) {
            CHK_PRT_RET(
                (channelDesc->memHandleNum > MEM_HANDLE_NUM_MAX),
                HCCL_ERROR("[%s]Channeldesc[%u] invalid memHandleNum, memHandleNum[%u], max channel num[%u]",
                __func__, index, channelDesc->memHandleNum, MEM_HANDLE_NUM_MAX), HCCL_E_PARA
            );
            CHK_PRT_RET(
                (channelDesc->memHandleNum != 0 && channelDesc->memHandles == nullptr),
                HCCL_ERROR("[%s]Channeldesc[%u] invalid memHandles, memHandles is null",
                __func__, index), HCCL_E_PARA
            );
        } else {
            if (channelDesc->memHandleNum != 0) {
                HCCL_WARNING("[%s]Channeldesc[%u] memHandleNum[%u] is non-zero, memHandle exchange is not supported.",
                    __func__, index, channelDesc->memHandleNum);
            }
        }
        CHK_PRT_RET(channelDesc->notifyNum > NOTIFY_NUM_MAX,
            HCCL_ERROR("[%s]Channeldesc[%u] invalid notifyNum [%u], max notify num[%u]",
            __func__, index, channelDesc->notifyNum, NOTIFY_NUM_MAX), HCCL_E_PARA);
    }

    return HCCL_SUCCESS;
}

// 批量创建channels，如果CCU资源不足（如Xn, Cke, channel ctx, jetty ctx, wqebb）会失败，返回HCCL_E_UNAVAIL
HcclResult MyRank::BatchCreateChannels(CommEngine engine, const HcclChannelDesc* channelDescs, uint32_t channelNum,
        std::vector<HcommChannelDesc> &hcommDescs, ChannelHandle *channelHandles)
{
    CHK_PTR_NULL(channelDescs);
    CHK_PTR_NULL(channelHandles);
    CHK_PRT_RET(channelNum == 0,
        HCCL_ERROR("[%s] invalid param: channelNum is zero", __func__), HCCL_E_PARA);

    uint32_t localRank = rankId_;
    std::vector<HcclMem> memVec;
    CHK_SMART_PTR_NULL(commMems_);
    CHK_RET(commMems_->GetMemoryHandles(memVec));
    std::unordered_map<RankPair*, std::unordered_map<CommEngine,
        std::unordered_map<hcomm::EndpointPair*, u32>>> reuseChannelIdxMap{};
    
    // 记录本轮新申请的channel
    newChannels_.clear();
    bool isAllSuccess = true;

    for (uint32_t i = 0; i < channelNum; ++i) {
        const EndpointDesc &localEndpointDesc = channelDescs[i].localEndpoint;
        const EndpointDesc &remoteEndpointDesc = channelDescs[i].remoteEndpoint;
        uint32_t remoteRank = channelDescs[i].remoteRank;

        HCCL_INFO("[%s][%u/%u] remoteRank[%u] localProtocol[%d] remoteProtocol[%d] engine[%d]",
            __func__, i + 1, channelNum, remoteRank, localEndpointDesc.protocol, remoteEndpointDesc.protocol, engine
        );

        EndpointHandle epHandle = nullptr;
        CHK_PTR_NULL(endpointMgr_);
        auto ret = endpointMgr_->Get(localEndpointDesc, epHandle);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s] failed to get endpoint, channelIndex[%u], remoteRank[%u], protocol[%d]",
                __func__, i, remoteRank, localEndpointDesc.protocol),
            ret);
        CHK_PTR_NULL(epHandle);

        // 启动监听
        uint32_t listenPort = 0;
        CHK_RET(GetDevicePortInternal(localRank, &listenPort, localEndpointDesc.loc.locType));
        CHK_RET(static_cast<HcclResult>(HcommEndpointStartListen(epHandle, listenPort, nullptr)));

        HCCL_INFO("[%s][%u/%u] remoteRank[%u] epHandle[%p] protocol[%d]",
            __func__, i + 1, channelNum, remoteRank,
            epHandle, localEndpointDesc.protocol);

        // 注册内存
        std::vector<MemHandle> memHandleVec;
        std::vector<std::string> memTag;
        memVec.clear();
        CHK_RET(commMems_->GetTagMemoryHandles(channelDescs[i].memHandles, channelDescs[i].memHandleNum, memVec, memTag));
        HCCL_INFO("[%s][%u/%u] remoteRank[%u] got %zu user memory handles",
            __func__, i + 1, channelNum, remoteRank, memVec.size());
        ret = endpointMgr_->RegisterMemory(epHandle, memTag, memVec, memHandleVec);
        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s] failed to register memory, channelIndex[%u], remoteRank[%u], memTagNum[%zu]",
                __func__, i, remoteRank, memTag.size()),
            ret);

        hcommDescs[i].exchangeAllMems = false;
        hcommDescs[i].memHandles = memHandleVec.data();
        hcommDescs[i].memHandleNum = memHandleVec.size();

        std::vector<MemHandle> commMemHandleVec{};
        if (engine != COMM_ENGINE_CPU) {
            CHK_RET(commMems_->SetMemHandles(channelDescs[i].memHandles, memHandleVec, commMemHandleVec));
            hcommDescs[i].memHandles = commMemHandleVec.data();
        }

        hcomm::EndpointPair* endpointPair = nullptr;
        RankIdPair rankIdPair = std::make_pair(localRank, remoteRank);
        EndpointDescPair endpointDescPair = std::make_pair(localEndpointDesc, remoteEndpointDesc);
        RankPair* rankPair = nullptr;
        CHK_RET(rankPairMgr_->Get(rankIdPair, rankPair));
        CHK_PTR_NULL(rankPair);
        CHK_RET(rankPair->GetEndpointPair(endpointDescPair, endpointPair));
        CHK_PTR_NULL(endpointPair);

        if (reuseChannelIdxMap.find(rankPair) == reuseChannelIdxMap.end()) {
            std::unordered_map<CommEngine, std::unordered_map<hcomm::EndpointPair*, u32>> engine2EndpointPairMap{};
            std::unordered_map<hcomm::EndpointPair*, u32> endpointPair2Idx{};
            endpointPair2Idx.emplace(endpointPair, 0);
            engine2EndpointPairMap.emplace(engine, endpointPair2Idx);
            reuseChannelIdxMap.emplace(rankPair, engine2EndpointPairMap);
        } else if (reuseChannelIdxMap[rankPair].find(engine) == reuseChannelIdxMap[rankPair].end()) {
            std::unordered_map<hcomm::EndpointPair*, u32> endpointPair2Idx{};
            endpointPair2Idx.emplace(endpointPair, 0);
            reuseChannelIdxMap[rankPair].emplace(engine, endpointPair2Idx);
        } else if (reuseChannelIdxMap[rankPair][engine].find(endpointPair) == reuseChannelIdxMap[rankPair][engine].end()) {
            reuseChannelIdxMap[rankPair][engine].emplace(endpointPair, 0);
        }

        u32& reuseIdx = reuseChannelIdxMap[rankPair][engine][endpointPair];
        bool isNewChannel = endpointPair->IsChannelNotExist(engine, reuseIdx);

        u32 idx = reuseIdx;
        /* hostNIC -- DeviceNic（transport不复用link/Channel） */
        if (localEndpointDesc.loc.locType != remoteEndpointDesc.loc.locType) {
            idx = UNREUSE_CHANNEL_IDX;
        }

        // CreateChannel 返回 HCCL_E_UNAVAIL 表示资源不足创建失败
        ret = endpointPair->CreateChannel(epHandle, engine, idx, &hcommDescs[i], channelHandles + i);
        if (ret == HCCL_E_TIMEOUT || ret == HCCL_E_INTERNAL) {
            Hccl::TlsStatus tlsStatus = Hccl::TlsStatus::UNKNOWN;
            CHK_PRT_CONT(GetLocalTlsStatus(tlsStatus),
                HCCL_WARNING("[GetLocalTlsStatus] Can not get TlsStatus"));
        }
        if (ret == HCCL_E_UNAVAIL) {
            // 申请channel因资源不足失败，清理已申请的channel
            HCCL_RUN_WARNING("[%s] create channel failed, channelIndex[%u], remoteRank[%u], engine[%d], reuseIdx[%u], need clean new channels",
                __func__, i + 1, remoteRank, engine, reuseIdx);
            isAllSuccess = false;
            break;
        }
        // 记录新申请的channel信息，用于清理临时资源
        if (isNewChannel) {
            newChannels_.emplace_back(std::make_pair(i, reuseIdx));
        }

        CHK_PRT_RET(ret != HCCL_SUCCESS,
            HCCL_ERROR("[%s] failed to create channel, channelIndex[%u], remoteRank[%u], engine[%d], reuseIndex[%u]",
                __func__, i + 1, remoteRank, engine, reuseIdx),
            ret);
        if (idx != UNREUSE_CHANNEL_IDX) {
            reuseIdx++;
        }

        HCCL_INFO("[%s][%u/%u] channel created successfully, remoteRank[%u], channelHandle[%p]",
            __func__, i + 1, channelNum, remoteRank, channelHandles[i]);
    }

    // 如果申请失败，清理endpoint pair中记录的channel handle
    if (!isAllSuccess) {
        HCCL_RUN_WARNING("[%s] create channel failed, destroy new channels num[%u], engine[%d]", __func__, newChannels_.size(), engine);
        CHK_RET(DestroyNewChannels(engine, channelDescs));
        return HCCL_E_UNAVAIL;
    }

    return HCCL_SUCCESS;
}

HcclResult MyRank::DestroyNewChannels(CommEngine engine, const HcclChannelDesc* channelDescs)
{
    uint32_t localRank = rankId_;
    for (auto idxPairIter = std::rbegin(newChannels_); idxPairIter != std::rend(newChannels_); ++idxPairIter) { // 由于新申请的在申请过的后面，所以要从后往前找reuseIdx销毁
        auto idxPair = *idxPairIter;
        const EndpointDesc &localEndpointDesc = channelDescs[idxPair.first].localEndpoint;
        const EndpointDesc &remoteEndpointDesc = channelDescs[idxPair.first].remoteEndpoint;
        uint32_t remoteRank = channelDescs[idxPair.first].remoteRank;
        hcomm::EndpointPair* endpointPair = nullptr;
        RankIdPair rankIdPair = std::make_pair(localRank, remoteRank);
        EndpointDescPair endpointDescPair = std::make_pair(localEndpointDesc, remoteEndpointDesc);
        RankPair* rankPair = nullptr;
        CHK_RET(rankPairMgr_->Get(rankIdPair, rankPair));
        CHK_PTR_NULL(rankPair);
        CHK_RET(rankPair->GetEndpointPair(endpointDescPair, endpointPair));
        CHK_PTR_NULL(endpointPair);
        CHK_RET(endpointPair->DestroyChannel(engine, idxPair.second));
    }
    newChannels_.clear();
    return HCCL_SUCCESS;
}

HcclResult MyRank::BatchConnectChannels(const HcclChannelDesc* channelDescs, ChannelHandle *channelHandles, uint32_t channelNum)
{
    auto timeout = std::chrono::seconds(Hccl::EnvConfig::GetInstance().GetSocketConfig().GetLinkTimeOut());
    auto startTime = std::chrono::steady_clock::now();

    HCCL_INFO("[%s] start connecting channels, channelNum[%u], timeout[%lld]sec",
        __func__, channelNum, timeout);

    std::vector<int32_t> statusVec(channelNum, 0);
    int32_t* statusList = statusVec.data();
    uint32_t retryCount = 0;
    while (true) {
        HcclResult ret =  hcomm::ChannelProcess::ChannelGetStatus(channelHandles, channelNum, statusList);

        // 卫语句：先处理异常情况

        // 1. 检查超时
        if ((std::chrono::steady_clock::now() - startTime) >= timeout) {
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - startTime).count();
            HCCL_ERROR("[%s] channel connect timeout after %lld sec, channelNum[%u], elapsed[%lld]ms, retryCount[%u]",
                __func__, timeout, channelNum, elapsed, retryCount);
            RPT_INPUT_ERR(true, "EI0006", std::vector<std::string>({"reason"}), \
                std::vector<std::string>({GET_SOCKET_TIMEOUT_REASON_CLOSE_DETECT}));
            Hccl::TlsStatus tlsStatus = Hccl::TlsStatus::UNKNOWN;
            CHK_PRT_CONT(GetLocalTlsStatus(tlsStatus),
                HCCL_WARNING("[GetLocalTlsStatus] Can not get TlsStatus"));
            logger::ChannelLogger::PrintChannelErrorDetails(
                rankId_, channelNum, channelDescs, channelHandles, statusList, elapsed, tlsStatus);
            return HCCL_E_TIMEOUT;
        }

        // 2. 处理重试（去除频繁的重试日志，一秒可能重试上千次）
        if (ret == HCCL_E_AGAIN) {
            retryCount++;
            continue;
        }

        // 3. 处理失败
        if (ret != HCCL_SUCCESS) {
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - startTime).count();
            HCCL_ERROR("[%s] channel connect failed, channelNum[%u], ret[%d], elapsed[%lld]ms, retryCount[%u]",
                __func__, channelNum, ret, elapsed, retryCount);
            Hccl::TlsStatus tlsStatus = Hccl::TlsStatus::UNKNOWN;
            CHK_PRT_CONT(GetLocalTlsStatus(tlsStatus),
                HCCL_WARNING("[GetLocalTlsStatus] Can not get TlsStatus"));
            logger::ChannelLogger::PrintChannelErrorDetails(
                rankId_, channelNum, channelDescs, channelHandles, statusList, elapsed, tlsStatus);
            return ret;
        }

        // 4. 正常情况：所有通道连接成功
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - startTime).count();
        HCCL_INFO("[%s] all channels connected successfully, channelNum[%u], elapsed[%lld]ms, retryCount[%u]",
            __func__, channelNum, elapsed, retryCount);
        break;
    }
    return HCCL_SUCCESS;
}

constexpr u32 CCU_MS_SQDEPTH = 128;    // CCU_MS的sqDepth
constexpr u32 CCU_SCHED_SQDEPTH = 16;  // CCU_SCHED的sqDepth
HcclResult MyRank::ConfigSqDepthByExpansionMode(CommEngine engine, HcommChannelDesc& hcommDesc) const
{
    if (engine == COMM_ENGINE_CCU) {
        if (opExpansionMode_ == CCU_MS_MODE) {
            hcommDesc.ubAttr.sqDepth = CCU_MS_SQDEPTH;
        } else if (opExpansionMode_ == CCU_SCHED_MODE) {
            hcommDesc.ubAttr.sqDepth = CCU_SCHED_SQDEPTH;
        } else {
            HCCL_ERROR("[%s] unexpected op expansion mode[%u] for ccu,", __func__, opExpansionMode_);
            return HCCL_E_INTERNAL;
        }
    }
    return HCCL_SUCCESS;
}

HcclResult MyRank::CreateChannelsSink(CommEngine engine, const std::string &commTag,
    const HcclChannelDesc* channelDescs, uint32_t channelNum,
    const std::vector<HcommChannelDesc> &hcommDescs, bool realMode)
{
    uint32_t devicePhyId = 0;
    CHK_RET(rankGraph_->GetDeviceId(rankId_, &devicePhyId));

    // 1) 组装 host 描述符(task 级 + per-channel + exchange 载荷), 布局与 device 镜像一致。
    uint32_t chanDescOff = sizeof(RaCreateChannelsTaskDescHost);
    uint32_t exchangeLen = collCommConfigConsistency_.GetExchangeInfoLen();
    uint32_t exchangeOff = chanDescOff + sizeof(RaCreateChannelsChanDescHost) * channelNum;
    exchangeOff = (exchangeOff + 3U) & ~3U;   // 4 字节对齐
    uint32_t totalLen = exchangeOff + exchangeLen;
    std::vector<uint8_t> hostBuf(totalLen, 0);

    auto *desc = reinterpret_cast<RaCreateChannelsTaskDescHost *>(hostBuf.data());
    desc->magic = RA_CC_TASK_MAGIC_HOST;
    desc->version = RA_CC_TASK_VERSION_HOST;
    desc->phyId = devicePhyId;
    // 从 endpoint ctx 句柄取 ctxHandle(device VA), device 侧 deref RaCtxHandle 取 devIndex 用于 tp/jetty 原语。
    // 取 channel[0] 所在 endpoint 的 ctx 句柄(同一通信域通常共享 endpoint)。
    {
        EndpointHandle epHandle = nullptr;
        HcclResult epRet = endpointMgr_->Get(channelDescs[0].localEndpoint, epHandle);
        if (epRet == HCCL_SUCCESS && epHandle != nullptr) {
            auto *ep = static_cast<hcomm::Endpoint *>(epHandle);
            desc->ctxHandle = reinterpret_cast<uint64_t>(ep->GetRdmaHandle());
        } else {
            HCCL_WARNING("[CreateChannelsSink] get endpoint failed ret[%d], ctxHandle=0 (tp/jetty real mode disabled)",
                epRet);
            desc->ctxHandle = 0;
        }
    }
    desc->localRank = rankId_;
    desc->engine = static_cast<uint32_t>(engine);
    desc->channelNum = channelNum;
    desc->linkTimeoutSec = static_cast<uint32_t>(Hccl::EnvConfig::GetInstance().GetSocketConfig().GetLinkTimeOut());
    desc->opExpansionMode = opExpansionMode_;
    desc->rdmaMultiQpThreshold = Hccl::EnvConfig::GetInstance().GetRdmaConfig().GetRdmaMultiQpThreshold();
    // per-endpoint jetty 资源: jfc 句柄 + token 句柄/值(复用 endpoint 的 rdmaHandle = desc->ctxHandle)。
    // device 侧 deref RaCqHandle/RaTokenIdHandle.addr 取 index, 供 ctxQpCreate 使用。
    {
        Hccl::RdmaHandle rdmaHandle = reinterpret_cast<Hccl::RdmaHandle>(desc->ctxHandle);
        if (rdmaHandle != nullptr) {
            Hccl::CqCreateInfo cqInfo{0};
            // aicpu/UB device 路径默认 STARS_POLL(对齐 DevUbConnection 默认 jfcMode)
            desc->jfcHandle = static_cast<uint64_t>(
                Hccl::RdmaHandleManager::GetInstance().GetJfcHandle(rdmaHandle, cqInfo, Hccl::HrtUbJfcMode::STARS_POLL));
            auto tokenInfo = Hccl::RdmaHandleManager::GetInstance().GetTokenIdInfo(rdmaHandle);
            desc->tokenIdHandle = static_cast<uint64_t>(tokenInfo.first);
            desc->tokenValue = tokenInfo.second;
        } else {
            desc->jfcHandle = 0;
            desc->tokenIdHandle = 0;
            desc->tokenValue = 0;
        }
    }
    std::string socketTag = commTag + "_engine_" + std::to_string(static_cast<uint32_t>(engine));
    uint32_t tagCopyLen = std::min(socketTag.size(), sizeof(desc->socketTag) - 1);
    CHK_SAFETY_FUNC_RET(memcpy_s(desc->socketTag, sizeof(desc->socketTag), socketTag.c_str(), tagCopyLen));
    desc->localExchangeInfoLen = exchangeLen;
    desc->localExchangeInfoOffset = exchangeOff;
    desc->chanDescOffset = chanDescOff;
    desc->realMode = realMode ? 1 : 0;

    auto *chans = reinterpret_cast<RaCreateChannelsChanDescHost *>(hostBuf.data() + chanDescOff);
    for (uint32_t i = 0; i < channelNum; i++) {
        const EndpointDesc &localEp = channelDescs[i].localEndpoint;
        const EndpointDesc &remoteEp = channelDescs[i].remoteEndpoint;
        chans[i].remoteRank = channelDescs[i].remoteRank;
        chans[i].role = static_cast<uint32_t>(hcommDescs[i].role);
        chans[i].protocol = static_cast<uint32_t>(channelDescs[i].channelProtocol);
        chans[i].locType = static_cast<uint32_t>(localEp.loc.locType);
        // 本端/对端位置信息(仅 DEVICE 时 device union 有效)
        if (localEp.loc.locType == ENDPOINT_LOC_TYPE_DEVICE) {
            chans[i].localDevPhyId = localEp.loc.device.devPhyId;
            chans[i].localSuperDevId = localEp.loc.device.superDevId;
            chans[i].localServerIdx = localEp.loc.device.serverIdx;
            chans[i].localSuperPodIdx = localEp.loc.device.superPodIdx;
        }
        if (remoteEp.loc.locType == ENDPOINT_LOC_TYPE_DEVICE) {
            chans[i].remoteDevPhyId = remoteEp.loc.device.devPhyId;
            chans[i].remoteDevicePhyId = remoteEp.loc.device.devPhyId;
            chans[i].remoteSuperDevId = remoteEp.loc.device.superDevId;
            chans[i].remoteServerIdx = remoteEp.loc.device.serverIdx;
            chans[i].remoteSuperPodIdx = remoteEp.loc.device.superPodIdx;
        }
        // 本端/对端通信地址(raws 36B 整块拷贝; IPv4 额外提取 s_addr)
        chans[i].localAddrType = static_cast<uint32_t>(localEp.commAddr.type);
        CHK_SAFETY_FUNC_RET(memcpy_s(chans[i].localAddrRaw, sizeof(chans[i].localAddrRaw),
            localEp.commAddr.raws, sizeof(localEp.commAddr.raws)));
        chans[i].remoteAddrType = static_cast<uint32_t>(remoteEp.commAddr.type);
        CHK_SAFETY_FUNC_RET(memcpy_s(chans[i].remoteAddrRaw, sizeof(chans[i].remoteAddrRaw),
            remoteEp.commAddr.raws, sizeof(remoteEp.commAddr.raws)));
        if (localEp.commAddr.type == COMM_ADDR_TYPE_IP_V4) {
            chans[i].localIpv4Addr = localEp.commAddr.addr.s_addr;
        }
        if (remoteEp.commAddr.type == COMM_ADDR_TYPE_IP_V4) {
            chans[i].remoteIpv4Addr = remoteEp.commAddr.addr.s_addr;
        }
        // channel 属性
        chans[i].notifyNum = channelDescs[i].notifyNum;
        chans[i].memHandleNum = channelDescs[i].memHandleNum;
        chans[i].memHandles = 0;   // TODO: device VA of memHandles(shadow 不用)
        chans[i].exchangeAllMems = hcommDescs[i].exchangeAllMems ? 1 : 0;
        chans[i].listenPort = hcommDescs[i].port;
        chans[i].reuseIdx = 0;     // shadow 不跟踪复用
        chans[i].isNewChannel = 1;
        // 协议属性(按协议取 union)
        chans[i].ubAttrSqDepth = hcommDescs[i].ubAttr.sqDepth;
        chans[i].roceQueueNum = hcommDescs[i].roceAttr.queueNum;
        chans[i].roceRetryCnt = hcommDescs[i].roceAttr.retryCnt;
        chans[i].roceRetryInterval = hcommDescs[i].roceAttr.retryInterval;
        chans[i].roceTc = hcommDescs[i].roceAttr.tc;
        chans[i].roceSl = hcommDescs[i].roceAttr.sl;
        chans[i].roceQpThreshold = hcommDescs[i].roceAttr.qpThreshold;
        chans[i].qos = hcommDescs[i].qos;
        // GetTpInfo/GetTpAttr 入参: CommProtocol → TpProtocol(CTP=0/TP=1/UBOE=2)映射。
        // sink 的 tp/jetty 路径仅针对 UBC_TP/UBC_CTP/UBOE(AICPU jetty, 由 DevUbTp/Ctp/UboeConnection 定);
        // UB_MEM(6) 走 AIV 的 AivUbMemTransport(纯 socket+mem-info, 无 jetty/tp), 不经此 tp/jetty 路径, 此处兜底 UBOE。
        auto tpProtoOf = [](uint32_t proto) -> uint32_t {
            switch (proto) {
                case 4:  return 0;  // UBC_CTP → CTP
                case 5:  return 1;  // UBC_TP  → TP
                case 7:  return 2;  // UBOE    → UBOE
                case 6:  return 2;  // UB_MEM  → 兜底 UBOE(实际不走 jetty 路径)
                default: return 0;
            }
        };
        chans[i].tpProtocol = tpProtoOf(static_cast<uint32_t>(channelDescs[i].channelProtocol));
        chans[i].tpQos = hcommDescs[i].qos;
        chans[i].tpAttrBitmap = 0;
        chans[i].needSetTpAttr = 0;
    }
    if (exchangeLen > 0) {
        std::vector<u8> exBuf;
        CHK_RET(collCommConfigConsistency_.GetExchangeInfoBuf(exBuf));
        CHK_SAFETY_FUNC_RET(memcpy_s(hostBuf.data() + exchangeOff, exchangeLen, exBuf.data(), exBuf.size()));
    }

    // 2) 申请 device 内存并 H2D 拷贝描述符; 另申请结果 buffer。
    void *devDesc = nullptr;
    CHK_RET(hrtMalloc(&devDesc, totalLen));
    void *devResult = nullptr;
    uint32_t resultLen = sizeof(RaCreateChannelsTaskResultHost) +
        sizeof(RaCreateChannelsChanResultHost) * channelNum +
        exchangeLen * channelNum;   /* 各链 remoteExchangeInfo 数据区 */
    CHK_RET(hrtMalloc(&devResult, resultLen));
    HcclResult finalRet = HCCL_SUCCESS;
    do {
        HcclResult mRet = hrtMemcpy(devDesc, totalLen, hostBuf.data(), totalLen,
            HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE);
        if (mRet != HCCL_SUCCESS) {
            HCCL_ERROR("[CreateChannelsSink] hrtMemcpy H2D desc failed, ret[%d].", mRet);
            finalRet = HCCL_E_INTERNAL;
            break;
        }

        // 3) 下发 task(HrtRaCreateChannelsTaskAsync 失败时抛异常, 捕获后不中断原建链路径)。
        Hccl::HrtRaCreateChannelsTaskParam param;
        param.phyId = devicePhyId;
        param.channelNum = channelNum;
        param.descBufHandle = reinterpret_cast<uint64_t>(devDesc);
        param.descLen = totalLen;
        param.resultBufHandle = reinterpret_cast<uint64_t>(devResult);
        param.resultLen = resultLen;

        try {
            Hccl::RequestHandle reqHandle = Hccl::HrtRaCreateChannelsTaskAsync(param);
            // 4) 轮询完成(复用 HrtRaGetAsyncReqResult; COMPLETED 时其内部释放 reqHandle)。
            auto deadline = std::chrono::steady_clock::now() +
                std::chrono::seconds(static_cast<long long>(desc->linkTimeoutSec));
            Hccl::ReqHandleResult rst = Hccl::ReqHandleResult::NOT_COMPLETED;
            while (std::chrono::steady_clock::now() < deadline) {
                rst = Hccl::HrtRaGetAsyncReqResult(reqHandle);
                if (rst != Hccl::ReqHandleResult::NOT_COMPLETED) {
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            // 5) D2H 取结果(header + per-channel)。
            std::vector<uint8_t> resBuf(resultLen, 0);
            mRet = hrtMemcpy(resBuf.data(), resultLen, devResult, resultLen,
                HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_DEVICE_TO_HOST);
            if (mRet != HCCL_SUCCESS) {
                HCCL_WARNING("[CreateChannelsSink] hrtMemcpy D2H result failed, ret[%d].", mRet);
            } else {
                auto *resultHost = reinterpret_cast<RaCreateChannelsTaskResultHost *>(resBuf.data());
                if (resultHost->magic != RA_CC_TASK_MAGIC_HOST) {
                    HCCL_WARNING("[CreateChannelsSink] result magic mismatch[0x%x], device did not write back.",
                        resultHost->magic);
                } else {
                    auto *chanRes = reinterpret_cast<RaCreateChannelsChanResultHost *>(resBuf.data() +
                        sizeof(RaCreateChannelsTaskResultHost));
                    uint32_t readyCnt = 0;
                    for (uint32_t i = 0; i < channelNum; i++) {
                        if (chanRes[i].retStatus == 0) {
                            readyCnt++;
                        }
                        /* ApplyTaskResult: 把 device 收到的 remoteExchangeInfo 存回 collCommConfigConsistency_。 */
                        if (chanRes[i].remoteExchangeInfoLen > 0 && chanRes[i].remoteExchangeInfoOffset > 0 &&
                            chanRes[i].remoteExchangeInfoOffset + chanRes[i].remoteExchangeInfoLen <= resultLen) {
                            std::vector<u8> remoteData(
                                resBuf.data() + chanRes[i].remoteExchangeInfoOffset,
                                resBuf.data() + chanRes[i].remoteExchangeInfoOffset + chanRes[i].remoteExchangeInfoLen);
                            HcclResult sRet = collCommConfigConsistency_.StoreRemoteExchangeInfo(
                                channelDescs[i].remoteRank, remoteData);
                            if (sRet != HCCL_SUCCESS) {
                                HCCL_WARNING("[CreateChannelsSink] StoreRemoteExchangeInfo chan[%u] rank[%u] failed ret[%d].",
                                    i, channelDescs[i].remoteRank, sRet);
                            }
                        }
                    }
                    HCCL_RUN_INFO("[CreateChannelsSink] sink task done: taskRet[%u] channelNum[%u] ready[%u] "
                        "rst[%d] phaseUs[sockets=%llu channels=%llu connect=%llu exchange=%llu].",
                        resultHost->taskRet, resultHost->channelNum, readyCnt, static_cast<int>(rst),
                        static_cast<unsigned long long>(resultHost->phaseTimingUs[0]),
                        static_cast<unsigned long long>(resultHost->phaseTimingUs[1]),
                        static_cast<unsigned long long>(resultHost->phaseTimingUs[2]),
                        static_cast<unsigned long long>(resultHost->phaseTimingUs[3]));
                }
            }
            if (rst != Hccl::ReqHandleResult::COMPLETED) {
                HCCL_WARNING("[CreateChannelsSink] async not completed, rst[%d].", static_cast<int>(rst));
            }
        } catch (const std::exception &e) {
            HCCL_WARNING("[CreateChannelsSink] sink task exception: %s.", e.what());
            finalRet = HCCL_E_INTERNAL;
        }
    } while (false);

    // 6) 释放 device 内存。
    (void)hrtFree(devDesc);
    (void)hrtFree(devResult);
    return finalRet;
}

HcclResult MyRank::CreateChannels(CommEngine engine, const std::string &commTag,
        const HcclChannelDesc* channelDescs, uint32_t channelNum, ChannelHandle *channelHandles)
{
    CHK_PTR_NULL(channelDescs);
    CHK_PTR_NULL(channelHandles);
    CHK_PRT_RET(channelNum == 0, HCCL_ERROR("[%s] invalid param: channelNum is zero", __func__), HCCL_E_PARA);

    HCCL_INFO("[CreateChannels][Enter] engine[%d] commTag[%s] channelNum[%u] rankId[%u]", engine, commTag.c_str(), channelNum, rankId_);

    // 参数检查
    CHK_RET(CheckChannelParam(engine, channelDescs, channelNum));

    std::vector<ChannelHandle> hostChannelHandles(channelNum);
    ChannelHandle *hostChannelHandleList = hostChannelHandles.data();

    auto& rdmaConfig = Hccl::EnvConfig::GetInstance().GetRdmaConfig();
    std::vector<HcommChannelDesc> hcommDescs(channelNum);
    for (u32 i = 0; i < channelNum; ++i) {
        hcommDescs[i] = MyRankUtils::ChannelDescHccl2Hcomm(channelDescs[i], config_);
        hcommDescs[i].roceAttr.qpThreshold = rdmaConfig.GetRdmaMultiQpThreshold();
        CHK_RET(ConfigSqDepthByExpansionMode(engine, hcommDescs[i]));
    }

    // CreateChannels 整体下沉:
    //   HCCL_CREATE_CHANNELS_SINK_ENABLE : shadow 模式, device 桩 + round-trip 联调, 不替代原路径。
    //   HCCL_CREATE_CHANNELS_SINK_REAL   : real 模式, device 跑真实 rs 原语, 跳过原 host 建链路径
    //                                       (上机测试用; device 当前 socket 阶段真实, tp/jetty 仍桩, 需上机迭代)。
    // 见设计文档 notebook/CreateChannels_下沉方案.md。
    const char *realEnv = getenv("HCCL_CREATE_CHANNELS_SINK_REAL");
    bool sinkReal = (realEnv != nullptr) && (std::string(realEnv) != "0");
    const char *shadowEnv = getenv("HCCL_CREATE_CHANNELS_SINK_ENABLE");
    bool sinkShadow = (shadowEnv != nullptr) && (std::string(shadowEnv) != "0");
    if (sinkReal || sinkShadow) {
        CHK_RET(CreateChannelsSink(engine, commTag, channelDescs, channelNum, hcommDescs, sinkReal));
        if (sinkReal) {
            // real 模式: device 完成建链(socket/tp/jetty/exchange 真实原语), 但 host ApplyTaskResult 的
            // channelHandle 构造(device jetty → host Channel 对象)未实现, 下游 channelHandle 未填充。
            // 仅供 device 建链联调/per-phase 计时, 预期下游使用 channelHandle 会失败。上机补 channelHandle 构造后可用。
            HCCL_WARNING("[CreateChannels] SINK_REAL: device 建链完成, host channelHandle 构造 TODO, "
                "下游 channelHandle 未填充(仅供 device 建链联调)。");
            return HCCL_SUCCESS;   // real 模式: device 接管, 跳过原 host 建链
        }
    }

    auto start = std::chrono::steady_clock::now();
    std::string socketTag = commTag + "_engine_" + std::to_string(engine);
    CHK_RET(BatchCreateSockets(channelDescs, channelNum, socketTag, hcommDescs));
    CHK_RET_UNAVAIL(BatchCreateChannels(engine, channelDescs, channelNum, hcommDescs, hostChannelHandleList));

    if (!newChannels_.empty()) {
        CHK_RET(BatchConnectChannels(channelDescs, hostChannelHandleList, channelNum));
        auto end = std::chrono::steady_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        HCCL_RUN_INFO("[MyRank][CreateChannels] CreateChannels Time Elapsed [%llu]us, channelNum [%u]", duration, channelNum);
    }

    // 借用hcommDescs.socket，完成一致性校验必要的数据交换
    CHK_RET(exchangeInfoMgr_.BatchExchangeAndCheckConsistency(channelDescs, hcommDescs, channelNum, collCommConfigConsistency_, commTag));
    // 添加初始化时进行填表
    for (u32 i = 0; i < channelNum; ++i) {
        u32 remoteRank = channelDescs[i].remoteRank;
        HcclCommDfx::AddChannelRemoteRankId(commTag, hostChannelHandleList[i], remoteRank);
        // 打印UB通道建链信息
        if (channelDescs[i].localEndpoint.loc.locType == ENDPOINT_LOC_TYPE_DEVICE &&
            channelDescs[i].remoteEndpoint.loc.locType == ENDPOINT_LOC_TYPE_DEVICE) {
            HCCL_CONFIG_DEBUG(HCCL_RES, "create channel info:channel handle[%s] comm tag[%s] protocol[%s]"
                " local rank[%u] local dev phyid[%u] remote rank[%u] remote dev phyid[%u] engine[%s]",
                std::to_string(reinterpret_cast<uint64_t>(hostChannelHandleList[i])).c_str(), commTag.c_str(),
                MyRankUtils::GetCommProtocolEnumStr(channelDescs[i].localEndpoint.protocol).c_str(), rankId_,
                channelDescs[i].localEndpoint.loc.device.devPhyId, remoteRank,
                channelDescs[i].remoteEndpoint.loc.device.devPhyId, MyRankUtils::GetCommEngineEnumStr(engine).c_str());
        } else {
            HCCL_CONFIG_DEBUG(HCCL_RES, "create channel info:channel handle[%s] comm tag[%s] protocol[%s]"
                " local rank[%u]  remote rank[%u]  engine[%s]",
                std::to_string(reinterpret_cast<uint64_t>(hostChannelHandleList[i])).c_str(), commTag.c_str(),
                MyRankUtils::GetCommProtocolEnumStr(channelDescs[i].localEndpoint.protocol).c_str(), rankId_,
                remoteRank, MyRankUtils::GetCommEngineEnumStr(engine).c_str());
        }
    }

    if (engine == COMM_ENGINE_AICPU || engine == COMM_ENGINE_AICPU_TS) {
        // 新增：添加 kernelLaunchAicpuCommInit 调用
        if (!callbacks_.getAicpuCommState()) {
            HCCL_INFO("MyRank::%s kernelLaunchAicpuCommInit start.", __func__);
            HcclResult ret = callbacks_.kernelLaunchAicpuCommInit();
            CHK_PRT_RET(ret != HCCL_SUCCESS, HCCL_ERROR("[%s] kernelLaunchAicpuCommInit failed, return [%d].", __func__, ret), ret);
            callbacks_.setAicpuCommState(true);
        }
        HcommChannelDesc *hcommDesc = hcommDescs.data();
        CHK_RET(ChannelProcess::ChannelKernelLaunchForComm(
            channelHandles, hostChannelHandleList, hcommDesc, channelNum, commTag, binHandle_));

        // ns recovery
        nsRecoveryProcessor_->AddNsRecoveryData(engine, channelHandles, hostChannelHandleList, channelNum, commTag);

        return HCCL_SUCCESS;
    }

    if (engine == COMM_ENGINE_CPU || engine == COMM_ENGINE_CCU || engine == COMM_ENGINE_AIV) {
        // TODO: Host侧 Channel 赋值到 channelHandles
        CHK_SAFETY_FUNC_RET(memcpy_s(channelHandles, channelNum * sizeof(ChannelHandle), hostChannelHandleList,
            channelNum * sizeof(ChannelHandle)));
        return HCCL_SUCCESS;
    }

    HCCL_ERROR("[MyRank][%s] unsupported comm engine[%d].", __func__, engine);
    return HCCL_E_NOT_SUPPORT;
}

constexpr u32 TEMP_VECTOR_SIZE = 500;
HcclResult MyRank::ChannelGetHcclBuffer(ChannelHandle channel, void **buffer, uint64_t *size)
{
    CHK_PTR_NULL(buffer);
    CHK_PTR_NULL(size);

    u32 memNum = 0;  // 接收内存块数量
    /* 实现获取buffer Num的接口，此处Size为500的vector暂存 */
    // 临时方案，暂时写死大小，后续需定下正式修改方案整改
    std::vector<CommMem *> remoteMemList(TEMP_VECTOR_SIZE);
    std::vector<char *> memTags(TEMP_VECTOR_SIZE);
    CHK_RET(static_cast<HcclResult>(HcommChannelGetRemoteMem(channel, remoteMemList.data(), &memNum, memTags.data())));

    for (u32 i = 0; i < memNum; i++) {
        HCCL_INFO("%s memNum[%u] memTags[%s] size[%llu]", __func__, memNum, memTags[i], *size);
        if (strcmp(memTags[i], "HcclBuffer") == 0) {
            *buffer = remoteMemList[i]->addr;
            *size = remoteMemList[i]->size;
            HCCL_INFO("[%s] Found Hccl buffer memNum is %u at index %u: addr=%p, size=%llu",
                __func__,
                memNum,
                i,
                remoteMemList[i]->addr,
                remoteMemList[i]->size);
            break;  // 找到后立即退出循环
        }
    }
    return HCCL_SUCCESS;
}

HcclResult MyRank::ChannelGetRemoteMem(ChannelHandle channel, CommMem **remoteMem, char ***memTag, uint32_t *memNum)
{
    CHK_PTR_NULL(remoteMem);
    CHK_PTR_NULL(memTag);
    CHK_PTR_NULL(memNum);

    CHK_RET(ChannelProcess::ChannelGetUserRemoteMem(channel, remoteMem, memTag, memNum));
    // 添加空指针检查，防止返回的指针为空
    if (*memNum > 0) {
        CHK_PTR_NULL(*remoteMem);
        CHK_PTR_NULL(*memTag);
    }
    return HCCL_SUCCESS;
}

std::vector<ChannelHandle> MyRank::GetAllChannelList()
{
    ChannelTable channelTable = rankPairMgr_->GetChannelTable();
    std::vector<ChannelHandle> channelList;
    for (const auto& rankPair : channelTable) {
        for (const auto& endPointPair : rankPair.second) {
            for (const auto& comEngines : endPointPair.second) {
                channelList.insert(channelList.end(), comEngines.second.begin(), comEngines.second.end());
            }
        }
    }

    return channelList;
}

void MyRank::SetKfcControlTransfer(std::shared_ptr<HDCommunicate> kfcControlTransferH2D, 
        std::shared_ptr<HDCommunicate> kfcStatusTransferD2H)
{
    if (nsRecoveryProcessor_ == nullptr) {
        HCCL_ERROR("[MyRank][SetKfcControlTransfer] nsRecoveryProcessor_ is null, cannot set KFC control transfer.");
        return;
    }
    nsRecoveryProcessor_->SetKfcControlTransfer(kfcControlTransferH2D, kfcStatusTransferD2H);
}

HcclResult MyRank::StopLaunch()
{
    HCCL_INFO("[NsRecovery][StopLaunch] MyRank::StopLaunch start!");
    auto ret = nsRecoveryProcessor_->StopLaunch();
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[NsRecovery][StopLaunch] MyRank::StopLaunch failed, ret = 0x%016llx", HCCL_ERROR_CODE(ret));
    }
    HCCL_INFO("[NsRecovery][StopLaunch] MyRank::StopLaunch success!");
    return ret;
}

HcclResult MyRank::Clean()
{
    HCCL_INFO("[NsRecovery][Clean] MyRank::Clean start!");
    auto channelList = GetAllChannelList();
    if (channelList.empty()) {
        HCCL_INFO("[NsRecovery][Clean] Channel list empty, No need to clean!");
        return HcclResult::HCCL_SUCCESS;
    }
    auto ret = ChannelProcess::ChannelClean(channelList.data(), channelList.size());
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[NsRecovery][Clean] MyRank::Clean failed, ret = 0x%016llx", HCCL_ERROR_CODE(ret));
        return ret;
    }

    ret = nsRecoveryProcessor_->Clean();
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[NsRecovery][Clean] MyRank::Clean failed, ret = 0x%016llx", HCCL_ERROR_CODE(ret));
        return ret;
    }

    HCCL_INFO("[NsRecovery][Clean] MyRank::Clean success!");
    return HcclResult::HCCL_SUCCESS;
}

HcclResult MyRank::Resume()
{
    HCCL_INFO("[NsRecovery][Resume] MyRank::Resume start!");
    auto channelList = GetAllChannelList();
    if (channelList.empty()) {
        HCCL_INFO("[NsRecovery][Resume] Resume list empty, No need to resume!");
        return HcclResult::HCCL_SUCCESS;
    }

    auto ret = ChannelProcess::ChannelResume(channelList.data(), channelList.size());
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[NsRecovery][Resume] MyRank::Resume failed, ret = 0x%016llx", HCCL_ERROR_CODE(ret));
        return ret;
    }

    ret = nsRecoveryProcessor_->Resume(binHandle_);
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[NsRecovery][Resume] MyRank::Resume failed, ret = 0x%016llx", HCCL_ERROR_CODE(ret));
        return ret;
    }

    HCCL_INFO("[NsRecovery][Resume] MyRank::Resume success!");
    return HCCL_SUCCESS;
}

CollCommConfigConsistency &MyRank::GetCollCommConfigConsistency()
{
    return collCommConfigConsistency_;
}
} // namespace hccl

