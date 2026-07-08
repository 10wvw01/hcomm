/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <memory>
#include <atomic>
#include <chrono>
#include <thread>
#include <algorithm>
#include <numeric>
#include <unordered_set>
#include <sys/time.h>
#include "externalinput_pub.h"
#include "env_config.h"
#include "p2p_mgmt_pub.h"
#include "opexecounter_pub.h"
#include "config.h"
#include "stream_active_manager.h"
#include "device_capacity.h"
#include "profiling_manager_pub.h"
#include "task_exception_handler_pub.h"
#include "rank_consistentcy_checker.h"
#include "hccl_aiv.h"
#include "task_abort_handler_pub.h"
#include "adapter_rts_common.h"
#include "coll_alg_utils.h"
#include "../common/src/state_guard.h"
#include "detect_connect_anomalies.h"
#include "alg_profiling.h"
#include "preempt_port_manager.h"
#include "mmpa_api.h"
#include "config_log.h"
#include "../nslbdp/hccl_nslbdp.h"
#include "hccl_communicator.h"

using namespace std;

constexpr u32 MODULE_NUM_FOUR = 4;

namespace hccl
{
    HcclCommunicator::HcclCommunicator()
        : dispatcher_(nullptr), vDispatcher_(nullptr), notifyPool_(nullptr),
          initializedFlag_(ATOMIC_FLAG_INIT), userRank_(INVALID_VALUE_RANKID), realUserRank_(INVALID_VALUE_RANKID),
          userRankSize_(INVALID_VALUE_RANKSIZE), drvInit_(false), inlineReduceSwitchOn_(true),
          nicDeployment_(NICDeployment::NIC_DEPLOYMENT_DEVICE), devicePhyId_(INVALID_UINT),
          deviceLogicId_(-1), localRank_(INVALID_VALUE_RANKID), hostSocketHandle_(nullptr),
          isUsedRdmaLevel0_(false), nicInitialized_(0), hcomGroupNicInit_(false),
          profilingMode_(HcomProfilingMode::PROFILING_CLOSE), raResourceInit_(false),
          interServer_(false), isSingleMeshAggregation_(false), cclBufferManager_(CCLBufferManager()),
          isExecuteProfilingInit_(false), deviceType_(DevType::DEV_TYPE_COUNT),
          commHandle_(nullptr),
          commWorkMode_(WorkMode::HCCL_MODE_NORMAL), meshAggregationRankSize_(0), isHaveCpuRank_(false), ranktableCrc_(0),
          multiModuleDiffDeviceNumMode_(false), multiSuperPodDiffServerNumMode_(false),
          isStandardCard_(false), is310PDuoCard_(false), hccsPortNum_(-1),
          loopBackIp_(HcclIpAddress(COMM_LOOPBACK_IP)), profilingInitiated_(false), callbackThreadId_(INVALID_U64),
          role_(SERVER_ROLE_SOCKET),
          isHostUseDevNic_(false),
          isAllRankSamePlane_(false), serverNum_(0), moduleNum_(0)
    {
    }

    HcclCommunicator::HcclCommunicator(const CommConfig &commConfig)
        : dispatcher_(nullptr), vDispatcher_(nullptr), notifyPool_(nullptr),
          initializedFlag_(ATOMIC_FLAG_INIT), userRank_(INVALID_VALUE_RANKID), realUserRank_(INVALID_VALUE_RANKID),
          userRankSize_(INVALID_VALUE_RANKSIZE), drvInit_(false), inlineReduceSwitchOn_(true),
          nicDeployment_(NICDeployment::NIC_DEPLOYMENT_DEVICE), devicePhyId_(INVALID_UINT),
          deviceLogicId_(-1), localRank_(INVALID_VALUE_RANKID), hostSocketHandle_(nullptr),
          isUsedRdmaLevel0_(false), nicInitialized_(0), hcomGroupNicInit_(false),
          profilingMode_(HcomProfilingMode::PROFILING_CLOSE), raResourceInit_(false),
          interServer_(false), isSingleMeshAggregation_(false), cclBufferManager_(CCLBufferManager()),
          isExecuteProfilingInit_(false), deviceType_(DevType::DEV_TYPE_COUNT),
          commHandle_(nullptr),
          commWorkMode_(WorkMode::HCCL_MODE_NORMAL), meshAggregationRankSize_(0), isHaveCpuRank_(false), ranktableCrc_(0),
          multiModuleDiffDeviceNumMode_(false), multiSuperPodDiffServerNumMode_(false),
          isStandardCard_(false), is310PDuoCard_(false), hccsPortNum_(-1),
          loopBackIp_(HcclIpAddress(COMM_LOOPBACK_IP)), profilingInitiated_(false), callbackThreadId_(INVALID_U64),
          role_(SERVER_ROLE_SOCKET),
          isHostUseDevNic_(false),
          isAllRankSamePlane_(false), serverNum_(0), moduleNum_(0)
    {
         commConfig_ = commConfig;
    }

    HcclCommunicator::~HcclCommunicator()
    {
    }

    HcclResult HcclCommunicator::Init(HcclCommParams &params, const RankTable_t &rankTable)
    {
        (void)params;
        (void)rankTable;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::Init(HcclCommParams &params, const std::vector<RankInfo> &rankList,
                                      WorldGroupInfo &groupCommonData)
    {
        (void)params;
        (void)rankList;
        (void)groupCommonData;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::InitOneSidedService(const RankTable_t &rankTable)
    {
        (void)rankTable;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::InitOneSidedServiceNetDevCtx(u32 remoteRankId)
    {
        (void)remoteRankId;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::DeInitOneSidedServiceNetDevCtx()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetOneSidedService(IHcclOneSidedService **service)
    {
        (void)service;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::OneSidedServiceStartListen(NicType nicType, HcclNetDevCtx netDevCtx)
    {
        (void)nicType;
        (void)netDevCtx;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetOneSidedServiceDevIpAndPort(NicType nicType, HcclIpAddress& ipAddress, u32& port)
    {
        (void)nicType;
        (void)ipAddress;
        (void)port;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::DeinitOneSidedService()
    {
        return HCCL_SUCCESS;
    }

    bool HcclCommunicator::IsSupportSymmetricMemory(HcclCMDType opType, OpParam &opParam)
    {
        (void)opType;
        (void)opParam;
        return false;
    }

    bool HcclCommunicator::IsSupportZeroCopy(const OpParam &opParam)
    {
        (void)opParam;
        return false;
    }

    HcclResult HcclCommunicator::PrepareZeroCopy(const std::string &algName, const AlgDesc &algDesc, OpParam &opParam)
    {
        (void)algName;
        (void)algDesc;
        (void)opParam;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::UpdateZeroCopy(const OpParam &opParam, const AlgResourceResponse &algResource)
    {
        (void)opParam;
        (void)algResource;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildZeroCopyParam()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::InitCommParams(HcclCommParams &params)
    {
        (void)params;
        return HCCL_SUCCESS;
    }

    bool HcclCommunicator::Is310PDuoCard()
    {
        return false;
    }

    // 910B A+X 在RDMA未启用情况下，两模块间的device数目需要一致且两模块中使用的卡都在同一平面上
    HcclResult HcclCommunicator::CheckSingleServerComm(const std::vector<RankInfo_t> &rankList) const
    {
        (void)rankList;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CheckDataType(const HcclDataType dataType, bool needReduce)
    {
        (void)dataType;
        (void)needReduce;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::InitZeroCopyMemoryAgent()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::DeinitZeroCopyMemoryAgent(bool inDestructor)
    {
        (void)inDestructor;
        return HCCL_SUCCESS;
    }

    u8 HcclCommunicator::GetConfigAclGraphZeroCopyEnable()
    {
        return 0;
    }

    HcclResult HcclCommunicator::ClearResMap(const std::string &tag, bool &findTag, bool aclGraphDestroyCbk)
    {
        (void)tag;
        (void)findTag;
        (void)aclGraphDestroyCbk;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ClearOpResource(const std::string &tag, bool aclGraphDestroyCbk)
    {
        (void)tag;
        (void)aclGraphDestroyCbk;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CreateOpBasedResources(const HcclCMDType &opType, const std::string &tag,
                                                        const HcomCollOpInfo &opInfo)
    {
        (void)opType;
        (void)tag;
        (void)opInfo;
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::CreateRemoteOpBasedResources(u64 memSize, const std::string &tag)
    {
        (void)memSize;
        (void)tag;
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::DestroyRemoteOpBasedMem(const std::string &tag)
    {
        (void)tag;
        return HCCL_E_NOT_SUPPORT;
    }

    bool HcclCommunicator::IsAtomicInit()
    {
        return false;
    }

    bool HcclCommunicator::IsNeedNicInit()
    {
        return false;
    }

    HcclResult HcclCommunicator::GetBandWidthPerNPU(u32 level, float &bandWidth)
    {
        (void)level;
        (void)bandWidth;
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::GetDeviceNumPerAggregation(u32 &deviceNumPerAggregation)
    {
        (void)deviceNumPerAggregation;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::InitHccpChannel()
    {
        return HCCL_SUCCESS;
    }

    std::vector<RankInfo> HcclCommunicator::GetRankLists()
    {
        return {};
    }

    HcclResult HcclCommunicator::CheckReduceDataType(const HcclDataType dataType, const HcclReduceOp op)
    {
        (void)dataType;
        (void)op;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetAlgType(AlgType &algType, HcclCMDType opType)
    {
        (void)algType;
        (void)opType;
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::GetCommParams(HcclCommParams &params)
    {
        (void)params;
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::GetCommRankTable(RankTable_t &rankTable)
    {
        (void)rankTable;
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::InitPara()
    {
        return HCCL_SUCCESS;
    }

    bool HcclCommunicator::IsStandardCard()
    {
        return false;
    }

    HcclResult HcclCommunicator::InitOpRetry()
    {
        return HCCL_SUCCESS;
    }

    bool HcclCommunicator::CompareWithServerId(const ServerInfo_t &left, const ServerInfo_t &right)
    {
        (void)left;
        (void)right;
        return false;
    }

    bool HcclCommunicator::CompareWithNicName(const NetworkInfo_t &left, const NetworkInfo_t &right)
    {
        (void)left;
        (void)right;
        return false;
    }

    bool HcclCommunicator::CompareWithUserRank(const RankInfo &left, const RankInfo &right)
    {
        (void)left;
        (void)right;
        return false;
    }

    HcclResult HcclCommunicator::InitPreResource(const RankTable_t &rankTable)
    {
        (void)rankTable;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::InitTcpMode(const RankTable_t &rankTable) const
    {
        (void)rankTable;
        return HCCL_SUCCESS;
    }

    bool HcclCommunicator::IsEnableBackupLink()
    {
        return false;
    }

    HcclResult HcclCommunicator::InitRaResource()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::DisablePreResource()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetWorkspaceSubStreamNum(u64 count, HcclDataType dataType, HcclReduceOp op,
        const std::string &algName, u64 &streamNum, u64 dataSize, bool ifAiv, HcclCMDType opType)
    {
        (void)count;
        (void)dataType;
        (void)op;
        (void)algName;
        (void)streamNum;
        (void)dataSize;
        (void)ifAiv;
        (void)opType;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::DestroyNetworkResources()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetWorkspaceResource(const std::string &tag, void *memPtr, u64 &maxSize,
                                                      std::vector<rtStream_t> &stream)
    {
        (void)tag;
        (void)memPtr;
        (void)maxSize;
        (void)stream;
        return HCCL_E_NOT_SUPPORT;
    }

    void HcclCommunicator::DestroyWorkspaceResource(const std::string &tag)
    {
        (void)tag;
    }

    HcclResult HcclCommunicator::AtomicInitSet()
    {
        return HCCL_SUCCESS;
    }

    void HcclCommunicator::AtomicInitClear()
    {
    }

    u32 HcclCommunicator::GetUserRank()
    {
        return 0;
    }

    u32 HcclCommunicator::GetGroupRank()
    {
        return 0;
    }

    u32 HcclCommunicator::GetRankSize()
    {
        return 0;
    }

    bool HcclCommunicator::GetNicInitialized()
    {
        return false;
    }

    /*
        1. 选择算法
        2. 计算resource，存到request内
        3. 创建和分配资源
    */
    HcclResult HcclCommunicator::HcclSelectAlg(HcclCMDType opType, u64 count, void* counts, HcclDataType dataType,
                                               HcclReduceOp op, int32_t aivCoreLimit, bool &ifAiv, std::string &algName)
    {
        (void)opType;
        (void)count;
        (void)counts;
        (void)dataType;
        (void)op;
        (void)aivCoreLimit;
        (void)ifAiv;
        (void)algName;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::HcclCalcNumBlocks(HcclCMDType opType, u64 count, void* counts, HcclDataType dataType, int32_t aivCoreLimit,
                                                  std::string &algName, u32 &numBlocks)
    {
        (void)opType;
        (void)count;
        (void)counts;
        (void)dataType;
        (void)aivCoreLimit;
        (void)algName;
        (void)numBlocks;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::HcclGetAlgExecParam(const std::string &tag, HcclCMDType opType, u64 count, void *inputPtr, void *outputPtr,
                                                     bool clearEnable, HcclDataType dataType, HcclReduceOp op, void *&commContext, u64 &len, u32 aivCoreLimit)
    {
        (void)tag;
        (void)opType;
        (void)count;
        (void)inputPtr;
        (void)outputPtr;
        (void)clearEnable;
        (void)dataType;
        (void)op;
        (void)commContext;
        (void)len;
        (void)aivCoreLimit;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetAivTag(s32 tagNum, bool isCapture, s32 &aivTag)
    {
        (void)tagNum;
        (void)isCapture;
        (void)aivTag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CheckDeviceType(const DevType deviceType) const
    {
        (void)deviceType;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CheckReductionOp(const HcclReduceOp op) const
    {
        (void)op;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CheckUserRank(const u32 userRank) const
    {
        (void)userRank;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CheckCount(const u64 count) const
    {
        (void)count;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetGroupRanksInfo(const std::vector<u32> &groupRanks, std::vector<RankInfo> &ranksInfo)
    {
        (void)groupRanks;
        (void)ranksInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetGroupCommonData(WorldGroupInfo &groupCommonData) const
    {
        (void)groupCommonData;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetWorkspaceMemSize(const std::string &opType, u64 count, HcclDataType dataType,
                                                     u32 &rankSize, u64 &memSize, DevType &deviceType) const
    {
        (void)opType;
        (void)count;
        (void)dataType;
        (void)rankSize;
        (void)memSize;
        (void)deviceType;
        return HCCL_E_NOT_SUPPORT;
    }

    DeviceMem HcclCommunicator::GetWorkspaceScracthMem(const std::string &tag, u64 allocMemSize)
    {
        (void)tag;
        (void)allocMemSize;
        return DeviceMem();
    }

    std::vector<Stream> HcclCommunicator::GetWorkspaceSubStreams(const std::string &tag, u32 num)
    {
        (void)tag;
        (void)num;
        return {};
    }

    HcclResult HcclCommunicator::InitProfiling()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::DeinitProfiling()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::RegistTaskExceptionHandler() const
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::UnRegistTaskExceptionHandler() const
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetInCCLbuffer(void *&buffer, u64 &size)
    {
        (void)buffer;
        (void)size;
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::GetOutCCLbuffer(void *&buffer, u64 &size)
    {
        (void)buffer;
        (void)size;
        return HCCL_E_NOT_SUPPORT;
    }

    void HcclCommunicator::ReleaseCommCCLbuffer()
    {
    }

    HcclResult HcclCommunicator::ReleaseCommInfos()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::InitProfiler()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CreateCommCCLbuffer()
    {
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::InitCCLbuffer(u64 inCCLbufferSize, u64 outCCLbufferSize)
    {
        (void)inCCLbufferSize;
        (void)outCCLbufferSize;
        return HCCL_E_NOT_SUPPORT;
    }

    u32 HcclCommunicator::GetLocalNicPort(NicType nicType)
    {
        (void)nicType;
        return 0;
    }

    HcclResult HcclCommunicator::InitNic(bool isMC2ReInit)
    {
        (void)isMC2ReInit;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::DeinitNic()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::RegisterRanksToDca()
    {
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::RegisterToHeartBeat()
    {
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::AddOpInfoToHeartBeat(const OpInfoDesc &opInfo, const std::string &tag)
    {
        (void)opInfo;
        (void)tag;
        return HCCL_E_NOT_SUPPORT;
    }

    void HcclCommunicator::DeleteOpInfoToHeartBeat()
    {
    }

    HcclResult HcclCommunicator::RegisterToHeartBeat(u32 peerRankId, string &tag)
    {
        (void)peerRankId;
        (void)tag;
        return HCCL_E_NOT_SUPPORT;
    }

    void HcclCommunicator::UnRegisterToHeartBeat()
    {
    }

    void HcclCommunicator::UnRegisterToCommConfiger()
    {
    }

    HcclResult HcclCommunicator::SetGlobalWorkSpace(std::vector<void *> &globalWorkSpaceAddr)
    {
        (void)globalWorkSpaceAddr;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetandClearOverFlowTasks(std::vector<HcclDumpInfo> &hcclDumpInfo)
    {
        (void)hcclDumpInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetDeviceId(s32 &deviceId) const
    {
        (void)deviceId;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetCqeError(HcclResult &result)
    {
        (void)result;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetOpInconsistentError(HcclResult &result)
    {
        (void)result;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SupportDeterministicOptim(bool &isDeterministicOptim)
    {
        (void)isDeterministicOptim;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetHccsLinkNum(u32 &numHccsLink)
    {
        (void)numHccsLink;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllGather(const std::string &tag, void *inputPtr, void *outputPtr, u64 inputCount,
                                           HcclDataType dataType, HcclRtStream stream, HcomCollOpInfo *opInfo)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)inputCount;
        (void)dataType;
        (void)stream;
        (void)opInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllGatherV(const std::string &tag, const void *sendBuf, u64 sendCount, const void *recvBuf,
                                            const void *recvCounts, const void *rdispls, HcclDataType dataType, HcclRtStream stream)
    {
        (void)tag;
        (void)sendBuf;
        (void)sendCount;
        (void)recvBuf;
        (void)recvCounts;
        (void)rdispls;
        (void)dataType;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AicpuUnfold(const std::string &tag, void *inputPtr, void *outputPtr, u64 count,
                                             HcclDataType dataType, HcclReduceOp op, HcclRtStream stream, HcclCMDType cmdType)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)count;
        (void)dataType;
        (void)op;
        (void)stream;
        (void)cmdType;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllGatherOutPlace(const std::string &tag, void *inputPtr, void *outputPtr,
                                                   u64 inputCount, HcclDataType dataType, HcclRtStream stream)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)inputCount;
        (void)dataType;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllGatherVOutPlace(const std::string &tag, void *inputPtr, void *outputPtr,
                                                    u64 inputCount, const void *outputCounts, const void *outputDispls, HcclDataType dataType, HcclRtStream stream)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)inputCount;
        (void)outputCounts;
        (void)outputDispls;
        (void)dataType;
        (void)stream;
        return HCCL_SUCCESS;
    }

    void HcclCommunicator::GetAndSetSyncMode(SyncMode &preSyncMode, SyncMode newSyncMode)
    {
        (void)preSyncMode;
        (void)newSyncMode;
    }

    void HcclCommunicator::RestorePreSyncMode(SyncMode preSyncMode, SyncMode newSyncMode)
    {
        (void)preSyncMode;
        (void)newSyncMode;
    }

    HcclResult HcclCommunicator::AllReduce(const std::string &tag, void *inputPtr, void *outputPtr, u64 count,
                                           HcclDataType dataType, HcclReduceOp op, HcclRtStream stream,
                                           SyncMode syncMode, const HcomCollOpInfo *opInfo)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)count;
        (void)dataType;
        (void)op;
        (void)stream;
        (void)syncMode;
        (void)opInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllReduceAicpuUnfold(const std::string &tag, void *inputPtr, void *outputPtr, u64 count,
                                                      HcclDataType dataType, HcclReduceOp op, HcclRtStream stream)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)count;
        (void)dataType;
        (void)op;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllReduceOutPlace(const std::string &tag, void *inputPtr, void *outputPtr, u64 count,
                                                   HcclDataType dataType, HcclReduceOp op, HcclRtStream stream,
                                                   SyncMode syncMode)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)count;
        (void)dataType;
        (void)op;
        (void)stream;
        (void)syncMode;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AlltoAllV(const void *sendBuf, const void *sendCounts, const void *sdispls,
                                           HcclDataType sendType, const void *recvBuf, const void *recvCounts, const void *rdispls, HcclDataType recvType,
                                           rtStream_t stream, const std::string &tag)
    {
        (void)sendBuf;
        (void)sendCounts;
        (void)sdispls;
        (void)sendType;
        (void)recvBuf;
        (void)recvCounts;
        (void)rdispls;
        (void)recvType;
        (void)stream;
        (void)tag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AlltoAllVOutPlace(const void *sendBuf, const void *sendCounts, const void *sdispls,
                                                   HcclDataType sendType, const void *recvBuf, const void *recvCounts, const void *rdispls, HcclDataType recvType,
                                                   rtStream_t stream, const std::string &tag)
    {
        (void)sendBuf;
        (void)sendCounts;
        (void)sdispls;
        (void)sendType;
        (void)recvBuf;
        (void)recvCounts;
        (void)rdispls;
        (void)recvType;
        (void)stream;
        (void)tag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AlltoAllVC(const void *sendBuf, const void *sendCountMatrix, HcclDataType sendType,
                                            const void *recvBuf, HcclDataType recvType, rtStream_t stream, const std::string &tag)
    {
        (void)sendBuf;
        (void)sendCountMatrix;
        (void)sendType;
        (void)recvBuf;
        (void)recvType;
        (void)stream;
        (void)tag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AlltoAllVCOutPlace(const void *sendBuf, const void *sendCountMatrix, HcclDataType sendType,
                                                    const void *recvBuf, HcclDataType recvType, rtStream_t stream, const std::string &tag)
    {
        (void)sendBuf;
        (void)sendCountMatrix;
        (void)sendType;
        (void)recvBuf;
        (void)recvType;
        (void)stream;
        (void)tag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AlltoAll(const void *sendBuf, u64 sendCount, HcclDataType sendType,
                                          const void *recvBuf, u64 recvCount, HcclDataType recvType, rtStream_t stream, const std::string &tag)
    {
        (void)sendBuf;
        (void)sendCount;
        (void)sendType;
        (void)recvBuf;
        (void)recvCount;
        (void)recvType;
        (void)stream;
        (void)tag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::Broadcast(const std::string &tag, void *ptr, u64 count, HcclDataType dataType, u32 root,
                                           HcclRtStream stream)
    {
        (void)tag;
        (void)ptr;
        (void)count;
        (void)dataType;
        (void)root;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BroadcastOutPlace(const std::string &tag, void *ptr, u64 count, HcclDataType dataType,
                                                   u32 root, HcclRtStream stream)
    {
        (void)tag;
        (void)ptr;
        (void)count;
        (void)dataType;
        (void)root;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::Scatter(const std::string &tag, void *inputPtr, void *outputPtr, u64 recvCount,
                                         HcclDataType dataType, u32 root, HcclRtStream stream)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)recvCount;
        (void)dataType;
        (void)root;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ScatterOutPlace(const std::string &tag, void *inputPtr, void *outputPtr, u64 recvCount,
                                                 HcclDataType dataType, u32 root, HcclRtStream stream)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)recvCount;
        (void)dataType;
        (void)root;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::Reduce(const std::string &tag, void *inputPtr, void *outputPtr, u64 count,
                                        HcclDataType dataType, HcclReduceOp op, u32 root, HcclRtStream stream)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)count;
        (void)dataType;
        (void)op;
        (void)root;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ReduceOutPlace(const std::string &tag, void *inputPtr, void *outputPtr, u64 count,
                                                HcclDataType dataType, HcclReduceOp op, u32 root, HcclRtStream stream)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)count;
        (void)dataType;
        (void)op;
        (void)root;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ReduceScatter(const std::string &tag, void *inputPtr, void *outputPtr, u64 count,
                                               HcclDataType dataType, HcclReduceOp op, HcclRtStream stream, HcomCollOpInfo *opInfo)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)count;
        (void)dataType;
        (void)op;
        (void)stream;
        (void)opInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ReduceScatterOutPlace(const std::string &tag, void *inputPtr, void *outputPtr,
                                                       u64 count, HcclDataType dataType, HcclReduceOp op, HcclRtStream stream)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)count;
        (void)dataType;
        (void)op;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ReduceScatterV(const std::string &tag, void *inputPtr,
                                                const void *inputCounts, const void *inputDispls, void *outputPtr, u64 outputCount,
                                                HcclDataType dataType, HcclReduceOp op, HcclRtStream stream, HcomCollOpInfo *opInfo)
    {
        (void)tag;
        (void)inputPtr;
        (void)inputCounts;
        (void)inputDispls;
        (void)outputPtr;
        (void)outputCount;
        (void)dataType;
        (void)op;
        (void)stream;
        (void)opInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ReduceScatterVOutPlace(const std::string &tag, void *inputPtr, void *outputPtr,
                                                        const void *inputCounts, const void *inputDispls, u64 outputCount,
                                                        HcclDataType dataType, HcclReduceOp op, HcclRtStream stream)
    {
        (void)tag;
        (void)inputPtr;
        (void)outputPtr;
        (void)inputCounts;
        (void)inputDispls;
        (void)outputCount;
        (void)dataType;
        (void)op;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BatchSendRecv(const std::string &tag, HcclSendRecvItem *sendRecvItemsPtr, u32 itemNum,
                                               rtStream_t stream)
    {
        (void)tag;
        (void)sendRecvItemsPtr;
        (void)itemNum;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::Send(const std::string &tag, void *inputPtr, u64 count, HcclDataType dataType,
                                      u32 destRank, rtStream_t stream, u32 srTag, u32 localGroupRank)
    {
        (void)tag;
        (void)inputPtr;
        (void)count;
        (void)dataType;
        (void)destRank;
        (void)stream;
        (void)srTag;
        (void)localGroupRank;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SendOutPlace(const std::string &tag, void *inputPtr, u64 count, HcclDataType dataType,
                                              u32 destRank, rtStream_t stream)
    {
        (void)tag;
        (void)inputPtr;
        (void)count;
        (void)dataType;
        (void)destRank;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::Receive(const std::string &tag, void *outputPtr, u64 count, HcclDataType dataType,
                                         u32 srcRank, rtStream_t stream, u32 srTag, u32 localGroupRank)
    {
        (void)tag;
        (void)outputPtr;
        (void)count;
        (void)dataType;
        (void)srcRank;
        (void)stream;
        (void)srTag;
        (void)localGroupRank;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ReceiveOutPlace(const std::string &tag, void *outputPtr, u64 count,
                                                 HcclDataType dataType, u32 srcRank, rtStream_t stream)
    {
        (void)tag;
        (void)outputPtr;
        (void)count;
        (void)dataType;
        (void)srcRank;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::RegressCalPreOp(AlltoAllOperator *&alltoAllOperator, const OpParam &opParam,
                                                 std::unique_ptr<PreProcessMetaInfo> &preMetaInfo)
    {
        (void)alltoAllOperator;
        (void)opParam;
        (void)preMetaInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::RegressCalPreOp(AlltoAllOperator *&alltoAllOperator, const OpParam &opParam,
                                                 std::unique_ptr<PreProcessMetaInfo> &preMetaInfo, Stream &preProcessStream)
    {
        (void)alltoAllOperator;
        (void)opParam;
        (void)preMetaInfo;
        (void)preProcessStream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ExecOp(HcclCMDType opType, OpParam &opParam, bool isCustom)
    {
        (void)opType;
        (void)opParam;
        (void)isCustom;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::FreeScratchMemOnOpBaseMode(DeviceMem &scratchMem, const OpParam &opParam,
                                                            const HcclCMDType &opType)
    {
        (void)scratchMem;
        (void)opParam;
        (void)opType;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ExecOpAlltoAll(HcclCMDType opType, OpParam &opParam, bool isCustom)
    {
        (void)opType;
        (void)opParam;
        (void)isCustom;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::HandleAclGraphFirstOpAivBuff(rtStream_t mainStream)
    {
        (void)mainStream;
        return HCCL_SUCCESS;
    }

    bool HcclCommunicator::StreamIsCapture(rtStream_t mainStream)
    {
        (void)mainStream;
        bool isCapture = false;
        return isCapture;
    }

    HcclResult HcclCommunicator::CaptureSlaveStreams(rtStream_t mainStream, vector<Stream> &slaveStreams)
    {
        (void)mainStream;
        (void)slaveStreams;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildOpLocalScratchMemResParam(
        const AlgResourceResponse &algResource, const std::string &newTag, LocalResInfoV2 *localResHostPtr)
    {
        (void)algResource;
        (void)newTag;
        (void)localResHostPtr;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CheckSetRetryStateToWaitResume()
    {
        return HCCL_SUCCESS;
    }

    bool HcclCommunicator::HasRoceTransportLinks(OpCommTransport &opTransportReq)
    {
        (void)opTransportReq;
        return false;
    }

    HcclResult HcclCommunicator::AicpuKfcClearOpResLaunch(const std::unordered_set<std::string> &tags)
    {
        (void)tags;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ClearAclgraphHostLinks(const std::unordered_set<std::string> &tags)
    {
        (void)tags;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildOpLocalResParam(const AlgResourceResponse &algResource, const std::string &newTag)
    {
        (void)algResource;
        (void)newTag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::InitAndCheckAicpuOrderNotify(u8 &orderLaunchMode)
    {
        (void)orderLaunchMode;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllocAndGetStreamContextBuff(u32 streamId, u64 &addr, u64 &size)
    {
        (void)streamId;
        (void)addr;
        (void)size;
        return HCCL_SUCCESS;
    }

    u32 HcclCommunicator::UpdateOpIndex(const OpParam &opParam)
    {
        (void)opParam;
        return 0;
    }

    HcclResult HcclCommunicator::BuildAicpuCustomParam()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildAiRmaInfoParam(const std::string &newTag, const std::string &algName, const HcclCMDType opType)
    {
        (void)newTag;
        (void)algName;
        (void)opType;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildAicpuOrderLaunchNotify()
    {
        return HCCL_SUCCESS;
    }

    template <typename T>
    HcclResult HcclCommunicator::CopyVectorToDeviceMem(const u64 len, DeviceMem &dstDeviceMem, const std::vector<T> &srcVec)
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildOpTopoResTlvParam(const std::string &algName,
                                                        const std::vector<std::vector<std::vector<u32>>> &inputVectorInfo, DeviceMem &dstTlvDeviceMem, u64 &tlvLen)
    {
        (void)algName;
        (void)inputVectorInfo;
        (void)dstTlvDeviceMem;
        (void)tlvLen;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildOpTopoResVectorTlvParam(const std::string &algName,
                                                              const std::vector<std::vector<std::vector<std::vector<u32>>>> &inputVectorInfo, DeviceMem &dstTlvDeviceMem, u64 &tlvLen)
    {
        (void)algName;
        (void)inputVectorInfo;
        (void)dstTlvDeviceMem;
        (void)tlvLen;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildPairLinkCounter(const std::string &algName)
    {
        (void)algName;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildIsUsedRdmaRank(const std::string &algName)
    {
        (void)algName;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildNicList(const std::string &algName)
    {
        (void)algName;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildBridgeRank(const std::string &algName)
    {
        (void)algName;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildCommPlanRank(const std::string &algName)
    {
        (void)algName;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildServerAndsuperPodRank(const std::string &algName)
    {
        (void)algName;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildOpRetryParam(const AlgResourceResponse &algResource, const std::string &newTag)
    {
        (void)algResource;
        (void)newTag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildCommPlaneSubGroupRank(const std::string &algName)
    {
        (void)algName;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildHierarchicalAlgOption(u32 *ahcConfInfo)
    {
        (void)ahcConfInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildOpTopoResParam(const std::string &algName, const AlgResourceResponse &algResource)
    {
        (void)algName;
        (void)algResource;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildOpRemoteLinkP2pResParam(const LINK &link, HccltagRemoteResV3 &tagRemoteRes,
                                                              TransportLinkType linkType)
    {
        (void)link;
        (void)tagRemoteRes;
        (void)linkType;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildOpRemoteLinkRoceResParam(const LINK &link, HccltagRemoteResV3 &tagRemoteRes,
                                                               bool isBackup, bool isRetry, bool isSecondBuild)
    {
        (void)link;
        (void)tagRemoteRes;
        (void)isBackup;
        (void)isRetry;
        (void)isSecondBuild;
        return HCCL_SUCCESS;
    }

    template <typename T>
    HcclResult HcclCommunicator::CreateListNode(T **resHostPtr, T **resDevicePtr)
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildRemoteResByTag(const std::string &newTag, const u32 &usrRankId,
                                                     HcclRankRelationResV2 *&rankRelationResHostPtr, HcclRankRelationResV2 *&rankRelationResDevicePtr, bool isBackup,
                                                     bool isRetry)
    {
        (void)newTag;
        (void)usrRankId;
        (void)rankRelationResHostPtr;
        (void)rankRelationResDevicePtr;
        (void)isBackup;
        (void)isRetry;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildRelationResByRemoteRankId(const TransportRequest &transportRequest, const LINK &link,
                                                                HcclRankRelationResV2 *&rankRelationResHostPtr, HcclRankRelationResV2 *&rankRelationResDevicePtr)
    {
        (void)transportRequest;
        (void)link;
        (void)rankRelationResHostPtr;
        (void)rankRelationResDevicePtr;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ParseRemoteDataToMem(const OpCommTransport &opTransportResponse, const std::string &newTag,
                                                      const HcclCMDType opType, bool isBackup, bool isRetry)
    {
        (void)opTransportResponse;
        (void)newTag;
        (void)opType;
        (void)isBackup;
        (void)isRetry;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildOpRemoteResParam(const AlgResourceResponse &algResource, const std::string &newTag,
                                                       const HcclCMDType opType, bool isRetry)
    {
        (void)algResource;
        (void)newTag;
        (void)opType;
        (void)isRetry;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CopyHostListResToDeviceParam(const std::string &newTag, const ListCommon *headHostList, const u64 size)
    {
        (void)newTag;
        (void)headHostList;
        (void)size;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CopyHostAirmaInfoToDeviceParam(const std::string &newTag, const HcclCMDType opType, const rtStream_t aiCpuStream)
    {
        (void)newTag;
        (void)opType;
        (void)aiCpuStream;
        return HCCL_SUCCESS;
    }
 
    HcclResult HcclCommunicator::CopyHostOpResToDeviceParam(const std::string &newTag)
    {
        (void)newTag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildOpResParam(
        const std::string &algName, const AlgResourceResponse &algResource, const std::string &newTag,
        const HcclCMDType opType, const rtStream_t aicpuStream)
    {
        (void)algName;
        (void)algResource;
        (void)newTag;
        (void)opType;
        (void)aicpuStream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::BuildCustomOpResParam()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::RegisterDfxInfo(const OpParam &param, AlgType algType,
        const std::vector<Stream> &slaveStreams, bool isAiv, const std::string &newTag)
    {
        (void)param;
        (void)algType;
        (void)slaveStreams;
        (void)isAiv;
        (void)newTag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetReportHcclMC2Info(const Stream &kfcStream, const std::vector<Stream> &aicpuStreams)
    {
        (void)kfcStream;
        (void)aicpuStreams;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::OrchestrateAicpu(const HcclCMDType &opType, const std::string &algName,
                                                  const OpParam &param, const AlgResourceResponse &algResource, const std::string &newTag, AlgType algType,
                                                  bool isCustom, bool needIncreLink, bool needRecreateAlltoallComm)
    {
        (void)opType;
        (void)algName;
        (void)param;
        (void)algResource;
        (void)newTag;
        (void)algType;
        (void)isCustom;
        (void)needIncreLink;
        (void)needRecreateAlltoallComm;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CalcTinySendRecvMem(const OpParam &opParam, AlgResourceResponse &algResResponse,
                                                     DeviceMem &tinySendRecvMem)
    {
        (void)opParam;
        (void)algResResponse;
        (void)tinySendRecvMem;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllocAlgNotifys(const std::string &tag, const NotifyLoadType notifyLoadType, const u32 notifyNum,
                                                 std::vector<std::shared_ptr<LocalNotify>> &notifiesMain, std::vector<std::shared_ptr<LocalNotify>> &notifiesAux)
    {
        (void)tag;
        (void)notifyLoadType;
        (void)notifyNum;
        (void)notifiesMain;
        (void)notifiesAux;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllocAlgResource(const std::string &newTag, HcclCMDType opType, const OpParam &opParam,
        AlgResourceRequest &resRequest, AlgResourceResponse &algResResponse, bool selectAivAlg)
    {
        (void)newTag;
        (void)opType;
        (void)opParam;
        (void)resRequest;
        (void)selectAivAlg;
        SaveLinkRes(algResResponse.opTransportResponse);
        SaveLinkRes(algResResponse.opTransportResponseBackUp);

        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::IncreAllocLink(const std::string &newTag, const OpParam &opParam,
                                                AlgResourceRequest &resRequest, AlgResourceResponse &algResResponse)
    {
        (void)newTag;
        (void)opParam;
        (void)resRequest;
        SaveLinkRes(algResResponse.opTransportResponse);
        SaveLinkRes(algResResponse.opTransportResponseBackUp);
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetDevicePid(s32 devicePid)
    {
        (void)devicePid;
        return HCCL_SUCCESS;
    }

    void HcclCommunicator::ReleaseWorkSpacebuffer()
    {
    }

    HcclResult HcclCommunicator::AllocAndClearDeviceMem(u64 size, std::shared_ptr<DeviceMem> &bufferPtr) const
    {
        (void)size;
        (void)bufferPtr;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllocAndClearHostMem(u64 size, std::shared_ptr<HostMem> &bufferPtr) const
    {
        (void)size;
        (void)bufferPtr;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CreateWorkSpace(u64 size, DeviceMem &buffer) const
    {
        (void)size;
        (void)buffer;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetWorkSpace(u64 *workSpaceSize, u64 *workSpace) const
    {
        (void)workSpaceSize;
        (void)workSpace;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::InitWorkSpace()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::FillOpParam(const HcclCMDType commType, OpParam &opParam,
                                             const uint64_t count, void *pCount, void *pDispls)
    {
        (void)commType;
        (void)opParam;
        (void)count;
        (void)pCount;
        (void)pDispls;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllocComResource(const string &newTag, const string &algName,
        const HcclCMDType commType, const OpParam &opParam, rtStream_t stream, bool isNeedHostSlaveStream)
    {
        (void)newTag;
        (void)algName;
        (void)commType;
        (void)opParam;
        (void)stream;
        (void)isNeedHostSlaveStream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AllocComResourceByTiling(const std::string &algConfig, void *param)
    {
        (void)algConfig;
        (void)param;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CreateCommResource(const std::string &tag, rtStream_t aiCpuStream, bool isOpbaseMode,
                                                    void **commContext, const std::string &algConfig)
    {
        (void)tag;
        (void)aiCpuStream;
        (void)isOpbaseMode;
        (void)commContext;
        (void)algConfig;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::Mc2CreateAndLaunchContext(rtStream_t aiCpuStream, bool isOpbaseMode, void **commContext, const string &tag)
    {
        (void)aiCpuStream;
        (void)isOpbaseMode;
        (void)commContext;
        (void)tag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetAiCpuNotifyData(const std::shared_ptr<LocalNotify> &localNotify,
                                                    HcclSignalInfo &notifyInfo)
    {
        (void)localNotify;
        (void)notifyInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CreateAndGetAiCpuNotify(std::shared_ptr<LocalNotify> &localNotify,
                                                         HcclSignalInfo &notifyInfo)
    {
        (void)localNotify;
        (void)notifyInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::Mc2AiCpuStreamAllocAndGet(u32 streamMode, rtStream_t &aiCpuStream)
    {
        (void)streamMode;
        (void)aiCpuStream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::Mc2AiCpuInitStreamAllocAndGet(u32 streamMode, rtStream_t &aiCpuStream)
    {
        (void)streamMode;
        (void)aiCpuStream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AicpuResourceInit(const std::string &algName,
        const AlgResourceResponse &algResource, const std::string &newTag, const rtStream_t &aicpuStream,
        const HcclCMDType opType, bool isCustom)
    {
        (void)algName;
        (void)algResource;
        (void)newTag;
        (void)aicpuStream;
        (void)opType;
        (void)isCustom;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AiCpuKernelLaunch(const rtStream_t stm, u64 addr, const std::string &kernelName)
    {
        (void)stm;
        (void)addr;
        (void)kernelName;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::LoadAICPUKernel(void)
    {
        return HCCL_SUCCESS;
    }

    void HcclCommunicator::UnloadAICPUKernel(void)
    {
        return;
    }

    HcclResult HcclCommunicator::LoadCustomKernel(void)
    {
        return HCCL_SUCCESS;
    }

    void HcclCommunicator::UnloadCustomKernel(void)
    {
        return;
    }

    HcclResult HcclCommunicator::AicpuKfcTilingDataLaunch(const OpParam &opParam, const HcclCMDType &opType,
                                                          const DeviceMem &deviceContext, const std::string &kernelName, const AicpuOpTiling opTilingInfo)
    {
        (void)opParam;
        (void)opType;
        (void)deviceContext;
        (void)kernelName;
        (void)opTilingInfo;
        return HCCL_SUCCESS;
    }

    HcclResult AicpuInitOpTilingDataAicpuCache(const OpParam &opParam, const HcclCMDType &opType, struct OpTilingData *opTilingData)
    {
        (void)opParam;
        (void)opType;
        (void)opTilingData;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AicpuInitOpTilingDataBuf(const OpParam &opParam, const HcclCMDType &opType,
                                                          const std::string &kernelName, const AicpuOpTiling opTilingInfo, u64 dynamicDataSize)
    {
        (void)opParam;
        (void)opType;
        (void)kernelName;
        (void)opTilingInfo;
        (void)dynamicDataSize;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AicpuKfcTilingDataLaunchIn(const OpParam &opParam, const DeviceMem &deviceContext,
                                                            const std::string &kernelName, const AicpuOpTiling opTilingInfo, u64 opTilingDataSize, bool isCustom)
    {
        (void)opParam;
        (void)deviceContext;
        (void)kernelName;
        (void)opTilingInfo;
        (void)opTilingDataSize;
        (void)isCustom;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AicpuKfcTilingDataLaunchExt(const OpParam &opParam, const HcclCMDType &opType,
                                                             const DeviceMem &deviceContext, const std::string &kernelName, const AicpuOpTiling opTilingInfo,
                                                             bool isCustom)
    {
        (void)opParam;
        (void)opType;
        (void)deviceContext;
        (void)kernelName;
        (void)opTilingInfo;
        (void)isCustom;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AicpuUnfoldKernelLaunch(void *inputPtr, void *outputPtr, const rtStream_t stm, u64 addr,
                                                         void *tilingDataPtr, u32 tilingDataSize, const std::string &kernelName, HcclWorkflowMode mode, const std::string &tag)
    {
        (void)inputPtr;
        (void)outputPtr;
        (void)stm;
        (void)addr;
        (void)tilingDataPtr;
        (void)tilingDataSize;
        (void)kernelName;
        (void)mode;
        (void)tag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::AicpuUnfoldKernelLaunchV2(void *inputPtr, void *outputPtr, const rtStream_t stm,
        u64 addr, void *tilingDataPtr, u32 tilingDataSize, const std::string &kernelName, HcclWorkflowMode mode,
        const std::string &tag, bool isCustom)
    {
        (void)inputPtr;
        (void)outputPtr;
        (void)stm;
        (void)addr;
        (void)tilingDataPtr;
        (void)tilingDataSize;
        (void)kernelName;
        (void)mode;
        (void)tag;
        (void)isCustom;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::InitCombinOpara()
    {
        return HCCL_SUCCESS;
    }

    bool HcclCommunicator::GetCommResource(const std::string &tag, void **commContext)
    {
        (void)tag;
        (void)commContext;
        return false;
    }

    bool HcclCommunicator::GetCommResource(void *&commContext)
    {
        (void)commContext;
        return false;
    }

    HcclResult HcclCommunicator::GetAicpuOpStreamNotify(HcclRtStream *opStream, u8 aicpuNotifyNum, void **aicpuNotify)
    {
        (void)opStream;
        (void)aicpuNotifyNum;
        (void)aicpuNotify;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetAicpuOpStreamAndNotify(HcclRtStream *opStream, u8 aicpuNotifyNum, void **aicpuNotify)
    {
        (void)opStream;
        (void)aicpuNotifyNum;
        (void)aicpuNotify;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetAicpuNotifyInvalid()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ReplaceCommInfoByTag(const std::string &tag, std::unique_ptr<CommInfo> &commInfo)
    {
        (void)tag;
        (void)commInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CreateMutiStreamResFor310P(const std::string &tag, level1StreamInfo_t &streamInfo)
    {
        (void)tag;
        (void)streamInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CreateCommAndStreamRes(const std::string &tag, Stream &stream)
    {
        (void)tag;
        (void)stream;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetComm(const std::string &tag, CommBase **comm)
    {
        (void)tag;
        (void)comm;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetCommResource(u64 commBufferSize, void *commInPtr, void *commOutPtr, void *commExpPtr,
                                                 CommBase *comm, level1StreamInfo_t &streamInfo, Stream &stream)
    {
        (void)commBufferSize;
        (void)commInPtr;
        (void)commOutPtr;
        (void)commExpPtr;
        (void)comm;
        (void)streamInfo;
        (void)stream;
        return HCCL_SUCCESS;
    }

    void HcclCommunicator::ReleaseCommContextbuffer()
    {
    }

    HcclResult HcclCommunicator::CreateDeviceCommContext(u64 size, DeviceMem &buffer) const
    {
        (void)size;
        (void)buffer;
        return HCCL_SUCCESS;
    }

    void HcclCommunicator::Break()
    {
        return;
    }

    HcclResult HcclCommunicator::GetAlltoAllStagedWorkSpaceMemSize(u64 *sendCounts, u64 *sdispls, HcclDataType sendType,
                                                                   u64 *recvCounts, u64 *rdispls, HcclDataType recvType, u64 &memSize)
    {
        (void)sendCounts;
        (void)sdispls;
        (void)sendType;
        (void)recvCounts;
        (void)rdispls;
        (void)recvType;
        (void)memSize;
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::GetAlltoAllStagedWorkSpaceMemSize(
        std::vector<SendRecvInfo> &allMeshAggregationSendRecvInfo, u64 &memSize)
    {
        (void)allMeshAggregationSendRecvInfo;
        (void)memSize;
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::GetAllReduceScratchSize(
        const u64 count, const HcclDataType dataType, u64 &scratchSize) const
    {
        (void)count;
        (void)dataType;
        (void)scratchSize;
        return HCCL_E_NOT_SUPPORT;
    }

    HcclResult HcclCommunicator::SetWorldGroupInfo(
        std::unordered_map<std::string, std::map<u32, HcclIpAddress>> phyIdNicInfoMap,
        vector<RankInfo> worldRankInfoList, vector<u32> &nicRanksPort, vector<u32> &vnicRanksPort)
    {
        (void)phyIdNicInfoMap;
        (void)worldRankInfoList;
        (void)nicRanksPort;
        (void)vnicRanksPort;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetTopoDesc(HcclTopoDescs *topoDescs, uint32_t topoSize)
    {
        (void)topoDescs;
        (void)topoSize;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetAivModeConfig(const bool aivMode)
    {
        (void)aivMode;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetOnlyAivModeConfig(const bool isOnlyAiv)
    {
        (void)isOnlyAiv;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetAicpuUnfoldConfig(const bool aicpuUnfold)
    {
        (void)aicpuUnfold;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetExecTimeOutConfig(const s32 execTimeOut)
    {
        (void)execTimeOut;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetAlgoConfig(const std::map<HcclCMDType, std::vector<HcclAlgoType>>& algoMap)
    {
        (void)algoMap;
        return HCCL_SUCCESS;
    }

    bool HcclCommunicator::GetAivModeConfig()
    {
        return false;
    }

    bool HcclCommunicator::GetConfigIsOnlyAivMode()
    {
        return false;
    }

    bool HcclCommunicator::GetAicpuUnfoldConfig()
    {
        return false;
    }

    void HcclCommunicator::SetQpQosAttr(u32 trafficClass, u32 serviceLevel)
    {
        transportManager_->SetQpQosAttr(trafficClass, serviceLevel);
        indptOpTransportManager_->SetQpQosAttr(trafficClass, serviceLevel);
    }

    HcclResult HcclCommunicator::CheckExitWaitResumeState(bool &isChangedLink)
    {
        (void)isChangedLink;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetMemoryRange(void *baseVirPtr, size_t size, size_t alignment, uint64_t flags)
    {
        (void)baseVirPtr;
        (void)size;
        (void)alignment;
        (void)flags;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::UnsetMemoryRange(void *baseVirPtr)
    {
        (void)baseVirPtr;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ActivateCommMemory(void *virPtr, size_t size, size_t offset, void *handle, uint64_t flags)
    {
        (void)virPtr;
        (void)size;
        (void)offset;
        (void)handle;
        (void)flags;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::DeactivateCommMemory(void *virPtr)
    {
        (void)virPtr;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetSingleLinkInfo(std::unordered_map<u32, bool> &switchRanks, u32 remoteRankId,
                                                   ChangeLinkInfo &changeLinkInfo)
    {
        (void)switchRanks;
        (void)remoteRankId;
        (void)changeLinkInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SetAttachedStream(u32 graphId, const std::vector<rtStream_t> &streams)
    {
        (void)graphId;
        (void)streams;
        return HCCL_SUCCESS;
    }
    
    u8 HcclCommunicator::GetOrderLaunchMode (bool isCapture) 
    {
        (void)isCapture;
        return 0;
    }

    HcclResult HcclCommunicator::SetRemoteRankLinkInfo(std::unordered_map<u32, bool> &switchRanks,
                                                       ChangeLinkInfo &changeLinkInfo)
    {
        (void)switchRanks;
        (void)changeLinkInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ActiveStoppedLink(std::map<u32, bool> &remoteRankPortMap,
        OpCommTransport &opTransportResponse, bool isBackup)
    {
        (void)remoteRankPortMap;
        (void)opTransportResponse;
        (void)isBackup;
        return HCCL_SUCCESS;
    }
    
    HcclResult HcclCommunicator::PrepareLinkForSwitchNic(std::unordered_map<u32, bool> &switchRanks,
        ChangeLinkInfo &changeLinkInfo)
    {
        (void)switchRanks;
        (void)changeLinkInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ParseSwitchRanks(uint32_t nRanks, uint32_t *ranks, bool *useBackup,
                                                  std::unordered_map<u32, bool> &switchRanks)
    {
        (void)nRanks;
        (void)ranks;
        (void)useBackup;
        (void)switchRanks;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SwitchNic(uint32_t nRanks, uint32_t *ranks, bool *useBackup,
                                           std::shared_ptr<HDCommunicate> &controlH2D, std::shared_ptr<HDCommunicate> &statusD2H)
    {
        (void)nRanks;
        (void)ranks;
        (void)useBackup;
        (void)controlH2D;
        (void)statusD2H;
        HcclResult ret = HCCL_SUCCESS;
        return ret;
    }

    HcclResult HcclCommunicator::GetSwitchRanks(u32 *distSwitchRankList, bool *distSwitchUseBackup, u32 &distSwitchRankNum,
                                                u8 *distRemoteRankNicStatus, u32 &distNicStatusNum, bool &needCheckDefaultNic, bool &needCheckBackupNic)
    {
        (void)distSwitchRankList;
        (void)distSwitchUseBackup;
        (void)distSwitchRankNum;
        (void)distRemoteRankNicStatus;
        (void)distNicStatusNum;
        (void)needCheckDefaultNic;
        (void)needCheckBackupNic;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::LoadCustomFile(const char *binPath, aclrtBinaryLoadOptionType optionType, uint32_t cpuKernelMode,
        aclrtBinHandle& binHandle)
    {
        (void)binPath;
        (void)optionType;
        (void)cpuKernelMode;
        (void)binHandle;
        return HCCL_SUCCESS;
    }

    void HcclCommunicator::UnloadBinary(aclrtBinHandle &binHandle)
    {
        (void)binHandle;
        return;
    }

    HcclResult HcclCommunicator::GetCacheMap(std::unique_ptr<CollAlgOperator>& algOperator , OpParam& opParam, 
        AlgType& algType, bool selectAivAlg, std::string& newTag)
    {
        (void)algOperator;
        (void)opParam;
        (void)algType;
        (void)selectAivAlg;
        (void)newTag;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::ExecOpCache(HcclCMDType opType, OpParam &opParam, HcclCacheInfo& cacheInfo)
    {
        (void)opType;
        (void)opParam;
        (void)cacheInfo;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetLocalCCLBuf(void **addr, uint64_t *size)
    {
        (void)addr;
        (void)size;
        return HCCL_SUCCESS;
    }
 
    HcclResult HcclCommunicator::GetRemoteCCLBuf(uint32_t remoteRank, void **addr, uint64_t *size)
    {
        (void)remoteRank;
        (void)addr;
        (void)size;
        return HCCL_SUCCESS;
    }
    HcclResult HcclCommunicator::GetKFCWorkSpace(void **addr, uint64_t *size)
    {
        (void)addr;
        (void)size;
        return HCCL_SUCCESS;
    }
    HcclResult IndOpTransportAlloc(const std::string &tag, OpCommTransport &opCommTransport, 
        TransportIOMem& transMem, bool isAicpuModeEn)
    {
        (void)tag;
        (void)opCommTransport;
        (void)transMem;
        (void)isAicpuModeEn;
        return HCCL_SUCCESS;
    }
    HcclTopoAttr HcclCommunicator::GetTopoAttr() 
    {
        return {};
    }
    aclrtBinHandle HcclCommunicator::GetBinHandle()
    {
        return nullptr;
    }
    HcclResult HcclCommunicator::GetHDCommunicate(HDCommunicateParams &kfcControlTransferH2DParams,
        HDCommunicateParams &kfcStatusTransferD2HParams)
    {
        (void)kfcControlTransferH2DParams;
        (void)kfcStatusTransferD2HParams;
        return HCCL_SUCCESS;
    }
    HcclResult HcclCommunicator::SetGetAicpuCommState(std::function<bool()> getAicpuCommState)
    {
        (void)getAicpuCommState;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CommGetNetLayers(uint32_t **netLayers, uint32_t *netLayerNum)
    {
        (void)netLayers;
        (void)netLayerNum;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::CommGetInstSizeByNetLayer(uint32_t netLayer, uint32_t *rankNum)
    {
        (void)netLayer;
        (void)rankNum;
        return HCCL_SUCCESS;
    }
    HcclResult HcclCommunicator::CommGetInstTopoTypeByNetLayer(uint32_t netLayer, u32 *topoType)
    {
        (void)netLayer;
        (void)topoType;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetNetLayers(uint32_t **netLayers, uint32_t *netLayerNum)
    {
        (void)netLayers;
        (void)netLayerNum;
        return HCCL_SUCCESS;
    }
    
    HcclResult HcclCommunicator::GetInstSizeByNetLayer(uint32_t netLayer, uint32_t *rankNum)
    {
        (void)netLayer;
        (void)rankNum;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetInstTopoTypeByNetLayer(uint32_t netLayer, CommTopo *topoType)
    {
        (void)netLayer;
        (void)topoType;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetInstRanksByNetLayer(uint32_t netLayer, uint32_t **rankList, uint32_t *rankNum)
    {
        (void)netLayer;
        (void)rankList;
        (void)rankNum;
        return HCCL_SUCCESS;
    }
    
    HcclResult HcclCommunicator::GetInstSizeListByNetLayer(uint32_t netLayer, uint32_t **instSizeList, uint32_t *listSize)
    {
        (void)netLayer;
        (void)instSizeList;
        (void)listSize;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetRankGraph(GraphType type, void **graph, uint32_t *len)
    {
        (void)type;
        (void)graph;
        (void)len;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetLinks(uint32_t netLayer, uint32_t srcRank, uint32_t dstRank,
        CommLink **linkList, uint32_t *listSize)
    {
        (void)netLayer;
        (void)srcRank;
        (void)dstRank;
        (void)linkList;
        (void)listSize;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetTopoInstsByLayer(uint32_t netLayer, uint32_t **topoInsts, uint32_t *topoInstNum)
    {
        (void)netLayer;
        (void)topoInsts;
        (void)topoInstNum;
        return HCCL_SUCCESS;
    }
    HcclResult HcclCommunicator::GetTopoType(uint32_t netLayer, uint32_t topoInstId, CommTopo *topoType)
    {
        (void)netLayer;
        (void)topoInstId;
        (void)topoType;
        return HCCL_SUCCESS;
    }
    HcclResult HcclCommunicator::GetRanksByTopoInst(uint32_t netLayer, uint32_t topoInstId, uint32_t **ranks, uint32_t *rankNum)
    {
        (void)netLayer;
        (void)topoInstId;
        (void)ranks;
        (void)rankNum;
        return HCCL_SUCCESS;
    }
    HcclResult HcclCommunicator::GetEndpointNum(uint32_t netLayer, uint32_t topoInstId, uint32_t *num)
    {
        (void)netLayer;
        (void)topoInstId;
        (void)num;
        return HCCL_SUCCESS;
    }
    HcclResult HcclCommunicator::GetEndpointDesc(uint32_t netLayer, uint32_t topoInstId, uint32_t *descNum, EndpointDesc *endpointDesc)
    {
        (void)netLayer;
        (void)topoInstId;
        (void)descNum;
        (void)endpointDesc;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetHeterogMode(HcclHeterogMode *mode)
    {
        (void)mode;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SnapshotCheckPreProcess()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::SnapshotCheckPostProcess()
    {
        return HCCL_SUCCESS;
    }

    void HcclCommunicator::SetReleaseChannel(std::function<HcclResult()> releaseChannel)
    {
        (void)releaseChannel;
        return;
    }

    CCLBufferManager& HcclCommunicator::GetCCLbufferManager()
    {
        return cclBufferManager_;
    }

    void HcclCommunicator::SetHcclQos(u32 hcclQos)
 	{
        HCCL_INFO("[HcclCommunicator][device][SetHcclQos] hcclQos[%u]", hcclQos);
 	    hcclQos_ = hcclQos;
 	}
 	 
 	u32 HcclCommunicator::GetHcclQos()
 	{
        HCCL_INFO("[HcclCommunicator][device][GetHcclQos] hcclQos[%u]", hcclQos_);
 	    return hcclQos_;
 	}

    HcclResult HcclCommunicator::InitSymmetricMemory()
    {
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::RegisterWindow(void* ptr, size_t size, HcclCommSymWindow *winHandle)
    {
        (void)ptr;
        (void)size;
        (void)winHandle;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::DeregisterWindow(HcclCommSymWindow winHandle)
    {
        (void)winHandle;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::GetCommSymWin(void* ptr, size_t size, HcclCommSymWindow *winHandle, size_t *offset)
    {
        (void)ptr;
        (void)size;
        (void)winHandle;
        (void)offset;
        return HCCL_SUCCESS;
    }

    bool HcclCommunicator::EnableAicpuUnfold(bool isCapture)
    {
        (void)isCapture;
        return false;
    }

    HcclResult ReAllocScratchMemForAlltoall(HcclCMDType opType, const OpParam &opParam,
        AlgResourceRequest &resRequest, AlgResourceResponse &algResResponse)
    {
        (void)opType;
        (void)opParam;
        (void)resRequest;
        (void)algResResponse;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::HandleExistAlgResource(const std::string& newTag, const std::string& algName,
        HcclCMDType opType, const OpParam& opParam, std::unique_ptr<CollAlgOperator>& algOperator,
        bool selectAivAlg, bool aicpuUnfoldModeFor910B, bool needRecreateAlltoallComm)
    {
        (void)newTag;
        (void)algName;
        (void)opType;
        (void)opParam;
        (void)algOperator;
        (void)selectAivAlg;
        (void)aicpuUnfoldModeFor910B;
        (void)needRecreateAlltoallComm;
        return HCCL_SUCCESS;
    }

    HcclResult HcclCommunicator::InitMyRankConnectMode(HcclCommParams &params, const RankTable_t &rankTable)
    {
        (void)params;
        (void)rankTable;
        return HCCL_SUCCESS;
    }
    uint32_t HcclCommunicator::GetConnectMode()
    {
        return HCCL_SUCCESS;
    }
}
