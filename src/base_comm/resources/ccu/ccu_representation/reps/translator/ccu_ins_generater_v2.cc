/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: ccu representation implementation file
 * Author: zhangxin
 * Create: 2026-03-18
 */
#include "ccu_ins_generater_v2.h"
#include "hcomm_c_adpt.h"
#include "ccu_rep_base_v1.h"
#include "../../../../endpoint_pairs/channels/ccu/ccu_urma_channel.h"
#include "hcomm_c_adpt.h"
#include "ccu_api_exception.h"
#include "ccu_assist_v1.h"
#include "hcom_common.h"

#include <iostream>

namespace hcomm {

namespace CcuRep {
#define UNUSED(x) (void)(x)

uint32_t CcuInsGeneraterV2::GetInstrCount(CcuRepType repType)
{
    if (repTypeInstrCount.find(repType) == repTypeInstrCount.end()) {
        Hccl::THROW<Hccl::CcuApiException>("[%s] Unsupported repType[%d]", __func__, repType);
    }
    return repTypeInstrCount[repType];
}

HcclResult CcuInsGeneraterV2::CcuRepBufLocReadTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepBufLocRead* repBufLocRead, const TransDep &dep)
{
    CHK_PTR_NULL(repBufLocRead);
    CcuV2::CacheConfig config = {0};

    TransLocMemToLocMS(instr++, repBufLocRead->GetDst().Id(), repBufLocRead->GetSrc().addr.Id(), repBufLocRead->GetSrc().token.Id(), repBufLocRead->GetLen().Id(), dep.reserveXnId,
                       repBufLocRead->GetSem().Id(), repBufLocRead->GetMask(), config);

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepBufLocWriteTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepBufLocWrite* repBufLocWrite, const TransDep &dep)
{
    CHK_PTR_NULL(repBufLocWrite);
    CcuV2::CacheConfig config = {0};

    TransLocMSToLocMem(instr++, repBufLocWrite->GetDst().addr.Id(), repBufLocWrite->GetDst().token.Id(), repBufLocWrite->GetSrc().Id(), repBufLocWrite->GetLen().Id(), dep.reserveXnId,
                       repBufLocWrite->GetSem().Id(), repBufLocWrite->GetMask(), config);

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepBufReadTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepBufRead* repBufRead, const TransDep &dep)
{
    CHK_PTR_NULL(repBufRead);
    CHK_PTR_NULL(ccuKernel);
    void *channelPtr{nullptr};
    auto ret = static_cast<HcclResult>(HcommChannelGet(repBufRead->GetChannel(), &channelPtr));
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("failed to get ccu channel, type[%d]", repBufRead->Type());
        return HCCL_E_INTERNAL;
    }

    auto *channelImpl = dynamic_cast<CcuUrmaChannel *>(static_cast<Channel *>(channelPtr));
    if (channelImpl == nullptr) {
        HCCL_ERROR("[%s] failed to cast channel[0x%llx] to CcuUrmaChannel",
            __func__, repBufRead->GetChannel());
        return HCCL_E_PTR;
    }

    CcuV2::TransMemNotifyInfo notify = {};
    CcuV2::TransMemReduceInfo reduce = {};
    CcuV2::TransMemConfig     config = {};
    config.dmaOpCode          = 0x6; // UB URMA WQEBB opcode: read
    config.src_mode = 1;  
    config.dst_mode = 0;
    config.msIdMode = 1;
    uint32_t channelId = channelImpl->GetChannelId();
    auto constValue2VarMap = ccuKernel->GetConstValue2VarMap();
    TransMem(instr++, repBufRead->GetDst().Id(), constValue2VarMap[dep.ccuResSpaceTokenInfo].Id(),
             repBufRead->GetSrc().addr.Id(), repBufRead->GetSrc().token.Id(),
             repBufRead->GetLen().Id(), constValue2VarMap[channelId].Id(), notify, reduce, config,
             repBufRead->GetSem().Id(), repBufRead->GetMask());

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepWriteTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepWrite* repWrite)
{
    CHK_PTR_NULL(repWrite);
    CHK_PTR_NULL(ccuKernel);
    void *channelPtr{nullptr};
    if (static_cast<HcclResult>(HcommChannelGet(repWrite->GetChannel(), &channelPtr) != HcclResult::HCCL_SUCCESS)) {
        HCCL_ERROR("failed to get ccu channel, type[%d]", repWrite->Type());
        return HCCL_E_INTERNAL;
    }
    CcuV2::TransMemNotifyInfo notify = {};
    CcuV2::TransMemReduceInfo reduce = {};
    CcuV2::TransMemConfig     config = {};
    config.dmaOpCode          = 0x3; // UB URMA WQEBB opcode: write
    config.src_mode = 0;
    config.dst_mode = 1;

    if (repWrite->GetReduceFlag() == 1) {
        config.udfEnable = 1;
        reduce.udfType = 0;
        reduce.reduceDataType = repWrite->GetDataType();
        reduce.reduceOpCode = repWrite->GetOpType();
    }
    auto *channelImpl = dynamic_cast<CcuUrmaChannel *>(static_cast<Channel *>(channelPtr));
    if (channelImpl == nullptr) {
        HCCL_ERROR("[%s] failed to cast channel[0x%llx] to CcuUrmaChannel",
            __func__, repWrite->GetChannel());
        return HCCL_E_PTR;
    }
    uint32_t channelId = channelImpl->GetChannelId();
    auto constValue2VarMap = ccuKernel->GetConstValue2VarMap();
    
    uint32_t rmtTokenId{0};
    uint32_t rmtTokenValue{0};
    channelImpl->GetRmtCcuBufferTokenInfo(rmtTokenId, rmtTokenValue);
    uint64_t rmtCcuResToken = CcuRep::GetToken(rmtTokenId, rmtTokenValue, 1);
    notify.xntId = constValue2VarMap[rmtCcuResToken].Id();
    TransMem(instr++, repWrite->GetRem().addr.Id(), repWrite->GetRem().token.Id(), repWrite->GetLoc().addr.Id(), repWrite->GetLoc().token.Id(), repWrite->GetLen().Id(),
             constValue2VarMap[channelId].Id(), notify, reduce, config, repWrite->GetSem().Id(), repWrite->GetMask());

    return HcclResult::HCCL_SUCCESS;
}


HcclResult CcuInsGeneraterV2::CcuRepReadTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRead* repRead)
{
    CHK_PTR_NULL(repRead);
    CHK_PTR_NULL(ccuKernel);
    void *channelPtr{nullptr};
    auto ret = static_cast<HcclResult>(HcommChannelGet(repRead->GetChannel(), &channelPtr));
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("failed to get ccu channel, type[%d]", repRead->Type());
        return HCCL_E_INTERNAL;
    }

    auto *channelImpl = dynamic_cast<CcuUrmaChannel *>(static_cast<Channel *>(channelPtr));
    if (channelImpl == nullptr) {
        HCCL_ERROR("[%s] failed to cast channel[0x%llx] to CcuUrmaChannel",
            __func__, repRead->GetChannel());
        return HCCL_E_PTR;
    }

    CcuV2::TransMemNotifyInfo notify = {};
    CcuV2::TransMemReduceInfo reduce = {};
    CcuV2::TransMemConfig     config = {};
    config.dmaOpCode          = 0x6; // UB URMA WQEBB opcode: read

    if (repRead->GetReduceFlag() == 1) {
        config.udfEnable = 1;
        reduce.udfType = 0;
        reduce.reduceDataType = repRead->GetDataType();
        reduce.reduceOpCode = repRead->GetOpType();
    }
    uint32_t channelId = channelImpl->GetChannelId();
    auto constValue2VarMap = ccuKernel->GetConstValue2VarMap();
    TransMem(instr++, repRead->GetLoc().addr.Id(), repRead->GetLoc().token.Id(), repRead->GetRem().addr.Id(), repRead->GetRem().token.Id(), repRead->GetLen().Id(),
             constValue2VarMap[channelId].Id(), notify, reduce, config, repRead->GetSem().Id(), repRead->GetMask());

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepRemMemTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRemMem* repRemMem)
{
    CHK_PTR_NULL(repRemMem);
    void *channelPtr{nullptr};
    auto ret = static_cast<HcclResult>(HcommChannelGet(repRemMem->GetChannel(), &channelPtr));
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("failed to get ccu channel, type[%d]", repRemMem->Type());
        return HCCL_E_INTERNAL;
    }

    uint64_t addr{0};
    uint32_t size{0}, tokenId{0}, tokenValue{0};
    auto *channelImpl = dynamic_cast<CcuUrmaChannel *>(static_cast<Channel *>(channelPtr));
    if (channelImpl == nullptr) {
        HCCL_ERROR("[%s] failed to cast channel[0x%llx] to CcuUrmaChannel",
            __func__, repRemMem->GetChannel());
        return HCCL_E_PTR;
    }
    if (channelImpl->GetRmtBuffer(addr, size, tokenId, tokenValue) != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[CcuRepRemMem][%s] failed to get remote buffer, channelHandle[0x%llx].",
            __func__, repRemMem->GetChannel());
        return HCCL_E_UNAVAIL;
    }// 当前认为channel只持有一个buffer

    auto tokenInfo = GetToken(tokenId, tokenValue, 1);

    CcuV2::LoadImdToXn(instr++, repRemMem->GetRem().addr.Id(), addr);
    CcuV2::LoadImdToXn(instr++, repRemMem->GetRem().token.Id(), tokenInfo);

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepLocCpyTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepLocCpy* repLocCpy, const TransDep &dep)
{
    CHK_PTR_NULL(repLocCpy);
    if (repLocCpy->GetReduceFlag() == 0 && repLocCpy->GetUseCcuBuffer() == true) {
        CcuV2::CacheConfig cacheConfig{0x0, 0x0};
        CcuV2::TransLocMemToLocMem(instr++, repLocCpy->GetDstAddrId(), repLocCpy->GetDstTokenId(), 
                                   repLocCpy->GetSrcAddrId(), repLocCpy->GetSrcTokenId(), repLocCpy->GetLenId(),
                                   repLocCpy->GetFirstBufId(), repLocCpy->GetUsedBufNum(),
                                   repLocCpy->GetSemId(), repLocCpy->GetMask(), cacheConfig, cacheConfig);
    } else {
        // 使用旧接口或带规约场景，都走环回
        CcuV2::TransMemNotifyInfo notify = {};
        CcuV2::TransMemReduceInfo reduce = {};
        CcuV2::TransMemConfig     config = {};
        config.dmaOpCode          = 0x3; // UB URMA WQEBB opcode: write
        config.udfEnable = 1;
        reduce.udfType = 0;
        reduce.reduceDataType = repLocCpy->GetDataType();
        reduce.reduceOpCode = repLocCpy->GetOpType();

        CcuV2::TransMem(instr++, repLocCpy->GetDstAddrId(), repLocCpy->GetDstTokenId(),
                        repLocCpy->GetSrcAddrId(), repLocCpy->GetSrcTokenId(), repLocCpy->GetLenId(),
                        dep.reserveChannalId[0], notify, reduce, config, repLocCpy->GetSemId(), repLocCpy->GetMask());
    }

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepBufWriteTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepBufWrite* ccuRepBufWrite, const TransDep &dep)
{
    CHK_PTR_NULL(ccuRepBufWrite);
    CHK_PTR_NULL(ccuKernel);
    CcuV2::TransMemNotifyInfo notify = {};
    CcuV2::TransMemReduceInfo reduce = {};
    CcuV2::TransMemConfig     config = {};
    config.dmaOpCode          = 0x3; // UB URMA WQEBB opcode: write
    config.src_mode = 0;  // 不偏移
    config.dst_mode = 1;  // 偏移 256K
    config.msIdMode = 1;  // 使用msId模式
    void *channelPtr{nullptr};
    auto ret = static_cast<HcclResult>(HcommChannelGet(ccuRepBufWrite->GetChannel(), &channelPtr));
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("failed to get ccu channel, type[%d]", ccuRepBufWrite->Type());
        return HCCL_E_INTERNAL;
    }
    auto *channelImpl = dynamic_cast<CcuUrmaChannel *>(static_cast<Channel *>(channelPtr));
    if (channelImpl == nullptr) {
        HCCL_ERROR("[%s] failed to cast channel[0x%llx] to CcuUrmaChannel",
            __func__, ccuRepBufWrite->GetChannel());
        return HCCL_E_PTR;
    }
    uint32_t channelId = channelImpl->GetChannelId();
    auto constValue2VarMap = ccuKernel->GetConstValue2VarMap();

    uint32_t rmtTokenId{0};
    uint32_t rmtTokenValue{0};
    channelImpl->GetRmtCcuBufferTokenInfo(rmtTokenId, rmtTokenValue);
    uint64_t rmtCcuResToken = CcuRep::GetToken(rmtTokenId, rmtTokenValue, 1);
    notify.xntId = constValue2VarMap[rmtCcuResToken].Id();
    HCCL_INFO("DstTokenXnId[%u], NotifyTokenXnId[%u]", constValue2VarMap[dep.ccuResSpaceTokenInfo].Id(), notify.xntId);
    TransMem(instr++, ccuRepBufWrite->GetDst().addr.Id(), ccuRepBufWrite->GetDst().token.Id(),
            ccuRepBufWrite->GetSrc().Id(), constValue2VarMap[dep.ccuResSpaceTokenInfo].Id(),
            ccuRepBufWrite->GetLen().Id(), constValue2VarMap[channelId].Id(), notify, reduce, config,
            ccuRepBufWrite->GetSem().Id(), ccuRepBufWrite->GetMask());

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepBufReduceTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepBufReduce* ccuRepBufReduce)
{
    UNUSED(ccuKernel);
    CHK_PTR_NULL(ccuRepBufReduce);
    if (ccuRepBufReduce->GetCount() > CCU_REDUCE_MAX_MS || ccuRepBufReduce->GetMem().size() > CCU_REDUCE_MAX_MS) {
        HCCL_ERROR("count and mem size must less than %u", CCU_REDUCE_MAX_MS);
        return HCCL_E_PARA;
    }
    if (ccuRepBufReduce->GetCount() < CCU_REDUCE_MIN_MS) {
        HCCL_ERROR("count must be at least %u", CCU_REDUCE_MIN_MS);
        return HCCL_E_PARA;
    }

    uint16_t msId[CCU_REDUCE_MAX_MS] = {0};
    auto mem = ccuRepBufReduce->GetMem();
    for (uint16_t i = 0; i < mem.size(); i++) {
        msId[i] = mem[i].Id();
    }

    if (ccuRepBufReduce->GetOpType() == CCU_REDUCE_SUM) {
        if (ccuRepBufReduce->GetOutputDataType() == 1) { // 1是fp16
            CcuV2::ReduceAdd(instr++, msId, ccuRepBufReduce->GetCount(), ccuRepBufReduce->GetOutputDataType(),
                ccuRepBufReduce->GetDataType(), ccuRepBufReduce->GetSem().Id(), ccuRepBufReduce->GetMask(),
                ccuRepBufReduce->GetXnIdLength().Id());
        } else if (ccuRepBufReduce->GetOutputDataType() == 2) { // 2是bf16
            CcuV2::ReduceAdd(instr++, msId, ccuRepBufReduce->GetCount(), ccuRepBufReduce->GetOutputDataType(),
                ccuRepBufReduce->GetDataType(), ccuRepBufReduce->GetSem().Id(), ccuRepBufReduce->GetMask(),
                ccuRepBufReduce->GetXnIdLength().Id());
        } else {
            CcuV2::ReduceAdd(instr++, msId, ccuRepBufReduce->GetCount(), 0, ccuRepBufReduce->GetDataType(),
                ccuRepBufReduce->GetSem().Id(), ccuRepBufReduce->GetMask(), ccuRepBufReduce->GetXnIdLength().Id());
        }
    } else if (ccuRepBufReduce->GetOpType() == CCU_REDUCE_MAX) {
        CcuV2::ReduceMax(instr++, msId, ccuRepBufReduce->GetCount(), ccuRepBufReduce->GetDataType(),
            ccuRepBufReduce->GetSem().Id(), ccuRepBufReduce->GetMask(), ccuRepBufReduce->GetXnIdLength().Id());
    } else if (ccuRepBufReduce->GetOpType() == CCU_REDUCE_MIN) {
        CcuV2::ReduceMin(instr++, msId, ccuRepBufReduce->GetCount(), ccuRepBufReduce->GetDataType(),
            ccuRepBufReduce->GetSem().Id(), ccuRepBufReduce->GetMask(), ccuRepBufReduce->GetXnIdLength().Id());
    }

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepLocRecordEventTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepLocRecordEvent* ccuRepLocRecordEvent)
{
    CHK_PTR_NULL(ccuRepLocRecordEvent);
    CcuV2::SetCKE(instr++, ccuRepLocRecordEvent->GetEvent().Id(), ccuRepLocRecordEvent->GetMask(), 0, 0, 1);

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepLocWaitEventTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepLocWaitEvent* ccuRepLocWaitEvent)
{
    CHK_PTR_NULL(ccuRepLocWaitEvent);
    // 需要profiling的使用SetCKEInstr, 否则使用ClearCKEInstr
    if (ccuRepLocWaitEvent->GetIsProfiling()) {
        CcuV2::SetCKE(instr++, 0, 0, ccuRepLocWaitEvent->GetEvent().Id(), ccuRepLocWaitEvent->GetMask(), 1);
    } else {
        CcuV2::ClearCKE(instr++, 0, 0, ccuRepLocWaitEvent->GetEvent().Id(), ccuRepLocWaitEvent->GetMask(), 1);
    }

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepLocWaitNotifyTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepLocWaitNotify* ccuRepLocWaitNotify)
{
    CHK_PTR_NULL(ccuRepLocWaitNotify);
    if (ccuRepLocWaitNotify->GetIsProfiling()) {
        CcuV2::SetCKE(instr++, 0, 0,  ccuRepLocWaitNotify->GetNotify().Id(), ccuRepLocWaitNotify->GetMask(), 1);
    } else {
        CcuV2::ClearCKE(instr++, 0, 0, ccuRepLocWaitNotify->GetNotify().Id(), ccuRepLocWaitNotify->GetMask(), 1);
    }

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepRemWaitSemTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRemWaitSem* ccuRepRemWaitSem)
{
    CHK_PTR_NULL(ccuRepRemWaitSem);
    void *channelPtr{nullptr};
    auto ret = static_cast<HcclResult>(HcommChannelGet(ccuRepRemWaitSem->GetChannel(), &channelPtr));
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("failed to get ccu channel, type[%d]", ccuRepRemWaitSem->Type());
        return HCCL_E_INTERNAL;
    }

    auto *channelImpl = dynamic_cast<CcuUrmaChannel *>(static_cast<Channel *>(channelPtr));
    if (channelImpl == nullptr) {
        HCCL_ERROR("[%s] failed to cast channel[0x%llx] to CcuUrmaChannel",
            __func__, ccuRepRemWaitSem->GetChannel());
        return HCCL_E_PTR;
    }
    uint32_t locCkeId{0};
    if (channelImpl->GetLocCkeByIndex(ccuRepRemWaitSem->GetSemIndex(), locCkeId) != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[CcuRepRemWaitSem][%s] failed to get to loc cke id.", __func__);
        return HCCL_E_UNAVAIL;
    }

    // 需要profiling的使用SetCKEInstr, 否则使用ClearCKEInstr
    if (ccuRepRemWaitSem->GetIsProfiling()) {
        CcuV2::SetCKE(instr++, 0, 0, locCkeId, ccuRepRemWaitSem->GetMask(), 1);
    } else {
        CcuV2::ClearCKE(instr++, 0, 0, locCkeId, ccuRepRemWaitSem->GetMask(), 1);
    }

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepRemPostVarTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRemPostVar* ccuRepRemPostVar)
{
    CHK_PTR_NULL(ccuRepRemPostVar);
    CHK_PTR_NULL(ccuKernel);
    void *channelPtr{nullptr};
    auto ret = static_cast<HcclResult>(HcommChannelGet(ccuRepRemPostVar->GetChannel(), &channelPtr));
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("failed to get ccu channel, type[%d]", ccuRepRemPostVar->Type());
        return HCCL_E_INTERNAL;
    }

    auto *channelImpl = dynamic_cast<CcuUrmaChannel *>(static_cast<Channel *>(channelPtr));
    if (channelImpl == nullptr) {
        HCCL_ERROR("[%s] failed to cast channel[0x%llx] to CcuUrmaChannel",
            __func__, ccuRepRemPostVar->GetChannel());
        return HCCL_E_PTR;
    }

    uint32_t channelId = channelImpl->GetChannelId();
    uint64_t rmtSignalAddr{0};
    uint32_t rmtTokenId{0};
    uint32_t rmtTokenValue{0};
    uint64_t rmtVarAddr{0};
    if (channelImpl->GetRmtSignalAddrByIndex(ccuRepRemPostVar->GetSemIndex(), rmtSignalAddr) != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[CcuInsGeneraterV2][%s] failed to get remote signal addr, channelHandle[0x%llx].",
            __func__, ccuRepRemPostVar->GetChannel());
        return HCCL_E_UNAVAIL;
    }
    if (channelImpl->GetRmtVarAddrByIndex(ccuRepRemPostVar->GetParamIndex(), rmtVarAddr) != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[CcuInsGeneraterV2][%s] failed to get remote var addr, channelHandle[0x%llx].",
            __func__, ccuRepRemPostVar->GetChannel());
        return HCCL_E_UNAVAIL;
    }
    channelImpl->GetRmtCcuBufferTokenInfo(rmtTokenId, rmtTokenValue);
    uint64_t rmtToken = CcuRep::GetToken(rmtTokenId, rmtTokenValue, 1);

    auto constValue2VarMap = ccuKernel->GetConstValue2VarMap();
    CcuV2::TransMemNotifyInfo notify = {0};
    notify.xnId = constValue2VarMap[rmtSignalAddr].Id();
    notify.xntId = constValue2VarMap[rmtToken].Id();
    notify.value = ccuRepRemPostVar->GetMask();

    SyncWtX(instr++, constValue2VarMap[rmtVarAddr].Id(), constValue2VarMap[rmtToken].Id(), 
            ccuRepRemPostVar->GetParam().Id(), constValue2VarMap[channelId].Id(), notify, 0, 0);

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepRemPostSemTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRemPostSem* ccuRepRemPostSem, const TransDep &dep)
{
    CHK_PTR_NULL(ccuRepRemPostSem);
    CHK_PTR_NULL(ccuKernel);
    void *channelPtr{nullptr};
    auto ret = static_cast<HcclResult>(HcommChannelGet(ccuRepRemPostSem->GetChannel(), &channelPtr));
    if (ret != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("failed to get ccu channel, type[%d]", ccuRepRemPostSem->Type());
        return HCCL_E_INTERNAL;
    }

    auto *channelImpl = dynamic_cast<CcuUrmaChannel *>(static_cast<Channel *>(channelPtr));
    if (channelImpl == nullptr) {
        HCCL_ERROR("[%s] failed to cast channel[0x%llx] to CcuUrmaChannel",
            __func__, ccuRepRemPostSem->GetChannel());
        return HCCL_E_PTR;
    }

    uint64_t rmtSignalAddr{0};
    uint32_t rmtTokenId{0};
    uint32_t rmtTokenValue{0};
    uint32_t channelId = channelImpl->GetChannelId();
    if (channelImpl->GetRmtSignalAddrByIndex(ccuRepRemPostSem->GetSemIndex(), rmtSignalAddr) != HcclResult::HCCL_SUCCESS) {
        HCCL_ERROR("[CcuInsGeneraterV2][%s] failed to get remote signal addr, channelHandle[0x%llx].",
            __func__, ccuRepRemPostSem->GetChannel());
        return HCCL_E_UNAVAIL;
    }
    channelImpl->GetRmtCcuBufferTokenInfo(rmtTokenId, rmtTokenValue);
    uint64_t rmtToken = CcuRep::GetToken(rmtTokenId, rmtTokenValue, 1);

    auto constValue2VarMap = ccuKernel->GetConstValue2VarMap();
    CcuV2::TransMemNotifyInfo notify = {0};
    notify.xnId = constValue2VarMap[rmtSignalAddr].Id();
    notify.xntId = constValue2VarMap[rmtToken].Id();
    notify.value = ccuRepRemPostSem->GetMask();

    CcuV2::SyncWtX(instr++, notify, constValue2VarMap[channelId].Id(), 0, 0);

    return HcclResult::HCCL_SUCCESS;
}

constexpr uint16_t CCU_RESOURCE_CKE_MASK_LENGTH = 2;
HcclResult CcuInsGeneraterV2::CcuRepRecordSharedNotifyTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepRecordSharedNotify* ccuRepRecordSharedNotify, const TransDep &dep)
{
    UNUSED(ccuKernel);
    CHK_PTR_NULL(ccuRepRecordSharedNotify);
    CHK_PTR_NULL(ccuKernel);
    if (ccuRepRecordSharedNotify->GetNotify().DieId() != dep.dieId) {
        // 计算对端cke地址，对端Xn基地址 + 256K + (ccuRepRecordSharedNotify->GetNotify().Id() * 8)
        uint64_t ckeAddr = dep.xnBaseAddr[ccuRepRecordSharedNotify->GetNotify().DieId()] +
            CCU_RESOURCE_XN_V2_RESERVE_SIZE + (ccuRepRecordSharedNotify->GetNotify().Id() * CCU_RESOURCE_CKE_PER_SIZE);
        auto constValue2VarMap = ccuKernel->GetConstValue2VarMap();
        CcuV2::CacheConfig cacheConfig{0x0, 0x0};
        CcuV2::StoreXToMem(instr++,
            constValue2VarMap[ckeAddr].Id(),  // 对端cke xn
            constValue2VarMap[dep.memTokenInfo].Id(),  // 对端cke xn token
            constValue2VarMap[ccuRepRecordSharedNotify->GetMask()].Id(),  // cke mask
            constValue2VarMap[CCU_RESOURCE_CKE_MASK_LENGTH].Id(),  // cke mask，2字节
            cacheConfig,
            dep.commSignal, // store完成后同步的cke
            1); // store完成后同步的cke mask
        CcuV2::SetCKE(instr++, 0, 0, dep.commSignal, 1, 1);
    } else {
        CcuV2::SetCKE(instr++, ccuRepRecordSharedNotify->GetNotify().Id(),
            ccuRepRecordSharedNotify->GetMask(), 0, 0, 1);
    }

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepAddTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepAdd* ccuRepAdd, const TransDep &dep)
{
    UNUSED(dep);
    CHK_PTR_NULL(ccuRepAdd);
    switch (ccuRepAdd->GetSubType()) {
        case AddSubType::VAR_PLUS_VAR_TO_VAR: {
            CcuV2::Add(instr++, ccuRepAdd->GetVarC().Id(), ccuRepAdd->GetVarA().Id(), ccuRepAdd->GetVarB().Id(), 0, 0);
            break;
        }
        case AddSubType::VAR_PLUS_IMMED_TO_VAR: {
            CcuV2::AddI(instr++, ccuRepAdd->GetVarC().Id(), ccuRepAdd->GetVarA().Id(), ccuRepAdd->GetImmedB(), 0, 0);
            break;
        }
        case AddSubType::SELF_ADD_VARIABLE: {
            CcuV2::Add(instr++, ccuRepAdd->GetVarA().Id(), ccuRepAdd->GetVarA().Id(), ccuRepAdd->GetVarB().Id(), 0, 0);
            break;
        }
        case AddSubType::SELF_ADD_IMMED_VARIABLE: {
            CcuV2::AddI(instr++, ccuRepAdd->GetVarA().Id(), ccuRepAdd->GetVarA().Id(), ccuRepAdd->GetImmedB(), 0, 0);
            break;
        }
        case AddSubType::ADDR_PLUS_VAR_TO_ADDR: {
            CcuV2::Add(instr++, ccuRepAdd->GetAddrC().Id(), ccuRepAdd->GetAddrA().Id(), ccuRepAdd->GetVarB().Id(), 0, 0);
            break;
        }
        case AddSubType::ADDR_PLUS_ADDR_TO_ADDR: {
            CcuV2::Add(instr++, ccuRepAdd->GetAddrC().Id(), ccuRepAdd->GetAddrA().Id(), ccuRepAdd->GetAddrB().Id(), 0, 0);
            break;
        }
        case AddSubType::SELF_ADD_ADDRESS: {
            CcuV2::Add(instr++, ccuRepAdd->GetAddrA().Id(), ccuRepAdd->GetAddrA().Id(), ccuRepAdd->GetVarB().Id(), 0, 0);
            break;
        }
        case AddSubType::ADDR_PLUS_IMMED_TO_ADDR: {
            CcuV2::AddI(instr++, ccuRepAdd->GetAddrC().Id(), ccuRepAdd->GetAddrA().Id(), ccuRepAdd->GetImmedB(), 0, 0);
            break;
        }
        case AddSubType::VAR_PLUS_VAR_TO_ADDR: {
            CcuV2::Add(instr++, ccuRepAdd->GetAddrC().Id(), ccuRepAdd->GetVarA().Id(), ccuRepAdd->GetVarB().Id(), 0, 0);
            break;
        }
        case AddSubType::SELF_ADD_IMMED_ADDRESS: {
            CcuV2::AddI(instr++, ccuRepAdd->GetAddrA().Id(), ccuRepAdd->GetAddrA().Id(), ccuRepAdd->GetImmedB(), 0, 0);
            break;
        }
        case AddSubType::VAR_PLUS_IMMED_TO_ADDR: {
            CcuV2::AddI(instr++, ccuRepAdd->GetAddrC().Id(), ccuRepAdd->GetVarA().Id(), ccuRepAdd->GetImmedB(), 0, 0);
            break;
        }
        case AddSubType::ADDR_PLUS_ADDR_TO_VAR: {
            CcuV2::Add(instr++, ccuRepAdd->GetVarC().Id(), ccuRepAdd->GetAddrA().Id(), ccuRepAdd->GetAddrB().Id(), 0, 0);
            break;
        }
        case AddSubType::ADDR_PLUS_IMMED_TO_VAR: {
            CcuV2::AddI(instr++, ccuRepAdd->GetVarC().Id(), ccuRepAdd->GetAddrA().Id(), ccuRepAdd->GetImmedB(), 0, 0);
            break;
        }
        default: {
            HCCL_ERROR("Invalid Add");
            return HCCL_E_PARA;
        }
    }

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepAssignTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepAssign* ccuRepAssign, const TransDep &dep)
{
    UNUSED(dep);
    CHK_PTR_NULL(ccuRepAssign);
    switch (ccuRepAssign->GetSubType()) {
        case AssignSubType::IMD_TO_VARIABLE: {
            CcuV2::AssignI(instr++, ccuRepAssign->GetVarA().Id(), ccuRepAssign->GetImmed());
            break;
        }
        case AssignSubType::IMD_TO_ADDR: {
            CcuV2::AssignI(instr++, ccuRepAssign->GetAddrA().Id(), ccuRepAssign->GetImmed());
            break;
        }
        case AssignSubType::VAR_TO_ADDR: {
            CcuV2::Assign(instr++, ccuRepAssign->GetAddrA().Id(), ccuRepAssign->GetVarA().Id());
            break;
        }
        case AssignSubType::ADDR_TO_ADDR: {
            CcuV2::Assign(instr++, ccuRepAssign->GetAddrB().Id(), ccuRepAssign->GetAddrA().Id());
            break;
        }
        case AssignSubType::VAR_TO_VAR: {
            CcuV2::Assign(instr++, ccuRepAssign->GetVarB().Id(), ccuRepAssign->GetVarA().Id());
            break;
        }
        default: {
            HCCL_ERROR("Invalid Assign");
            return HCCL_E_PARA;
        }
    }

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepMulTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepMul* ccuRepMul)
{
    CHK_PTR_NULL(ccuRepMul);
    switch (ccuRepMul->GetSubType()) {
        case MulSubType::VAR_MUL_VAR_TO_VAR: {
            CcuV2::Mul(instr++, ccuRepMul->GetVarC().Id(), ccuRepMul->GetVarA().Id(), ccuRepMul->GetVarB().Id(), 0, 0);
            break;
        }
        case MulSubType::VAR_MUL_IMMED_TO_VAR: {
            CcuV2::MulI(instr++, ccuRepMul->GetVarC().Id(), ccuRepMul->GetVarA().Id(), ccuRepMul->GetImmedB(), 0, 0);
            break;
        }
        case MulSubType::SELF_MUL_VAR_VARIABLE: {
            CcuV2::Mul(instr++, ccuRepMul->GetVarA().Id(), ccuRepMul->GetVarA().Id(), ccuRepMul->GetVarB().Id(), 0, 0);
            break;
        }
        case MulSubType::SELF_MUL_IMMED_VARIABLE: {
            CcuV2::MulI(instr++, ccuRepMul->GetVarA().Id(), ccuRepMul->GetVarA().Id(), ccuRepMul->GetImmedB(), 0, 0);
            break;
        }
        case MulSubType::VAR_MUL_VAR_TO_ADDR: {
            CcuV2::Mul(instr++, ccuRepMul->GetAddrC().Id(), ccuRepMul->GetVarA().Id(), ccuRepMul->GetVarB().Id(), 0, 0);
            break;
        }
        case MulSubType::VAR_MUL_ADDR_TO_ADDR: {
            CcuV2::Mul(instr++, ccuRepMul->GetAddrC().Id(), ccuRepMul->GetVarA().Id(), ccuRepMul->GetAddrB().Id(), 0, 0);
            break;
        }
        case MulSubType::VAR_MUL_IMMED_TO_ADDR: {
            CcuV2::MulI(instr++, ccuRepMul->GetAddrC().Id(), ccuRepMul->GetVarA().Id(), ccuRepMul->GetImmedB(), 0, 0);
            break;
        }
        case MulSubType::ADDR_MUL_IMMED_TO_ADDR: {
            CcuV2::MulI(instr++, ccuRepMul->GetAddrC().Id(), ccuRepMul->GetAddrA().Id(), ccuRepMul->GetImmedB(), 0, 0);
            break;
        }
        case MulSubType::SELF_MUL_VAR_ADDRESS: {
            CcuV2::Mul(instr++, ccuRepMul->GetAddrA().Id(), ccuRepMul->GetAddrA().Id(), ccuRepMul->GetVarB().Id(), 0, 0);
            break;
        }
        case MulSubType::SELF_MUL_IMMED_ADDRESS: {
            CcuV2::MulI(instr++, ccuRepMul->GetAddrA().Id(), ccuRepMul->GetAddrA().Id(), ccuRepMul->GetImmedB(), 0, 0);
            break;
        }
        case MulSubType::ADDR_MUL_IMMED_TO_VAR: {
            CcuV2::MulI(instr++, ccuRepMul->GetVarC().Id(), ccuRepMul->GetAddrA().Id(), ccuRepMul->GetImmedB(), 0, 0);
            break;
        }
        default: {
            HCCL_ERROR("Invalid Mul");
            return HCCL_E_PARA;
        }
    }

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepSubTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepSub* ccuRepSub)
{
    CHK_PTR_NULL(ccuRepSub);
    switch (ccuRepSub->GetSubType()) {
        case MinusSubType::VAR_MINUS_VAR_TO_VAR: {
            CcuV2::Sub(instr++, ccuRepSub->GetVarC().Id(), ccuRepSub->GetVarA().Id(), ccuRepSub->GetVarB().Id(), 0, 0);
            break;
        }
        case MinusSubType::VAR_MINUS_IMMED_TO_VAR: {
            CcuV2::SubI(instr++, ccuRepSub->GetVarC().Id(), ccuRepSub->GetVarA().Id(), ccuRepSub->GetImmedB(), 0, 0);
            break;
        }
        case MinusSubType::SELF_SUB_VAR_VARIABLE: {
            CcuV2::Sub(instr++, ccuRepSub->GetVarA().Id(), ccuRepSub->GetVarA().Id(), ccuRepSub->GetVarB().Id(), 0, 0);
            break;
        }
        case MinusSubType::SELF_SUB_IMMED_VARIABLE: {
            CcuV2::SubI(instr++, ccuRepSub->GetVarA().Id(), ccuRepSub->GetVarA().Id(), ccuRepSub->GetImmedB(), 0, 0);
            break;
        }
        case MinusSubType::ADDR_MINUS_VAR_TO_ADDR: {
            CcuV2::Sub(instr++, ccuRepSub->GetAddrC().Id(), ccuRepSub->GetAddrA().Id(), ccuRepSub->GetVarB().Id(), 0, 0);
            break;
        }
        case MinusSubType::ADDR_MINUS_IMMED_TO_ADDR: {
            CcuV2::SubI(instr++, ccuRepSub->GetAddrC().Id(), ccuRepSub->GetAddrA().Id(), ccuRepSub->GetImmedB(), 0, 0);
            break;
        }
        case MinusSubType::SELF_SUB_VAR_ADDRESS: {
            CcuV2::Sub(instr++, ccuRepSub->GetAddrA().Id(), ccuRepSub->GetAddrA().Id(), ccuRepSub->GetVarB().Id(), 0, 0);
            break;
        }
        case MinusSubType::SELF_SUB_IMMED_ADDRESS: {
            CcuV2::SubI(instr++, ccuRepSub->GetAddrA().Id(), ccuRepSub->GetAddrA().Id(), ccuRepSub->GetImmedB(), 0, 0);
            break;
        }
        case MinusSubType::VAR_MINUS_IMMED_TO_ADDR: {
            CcuV2::SubI(instr++, ccuRepSub->GetAddrC().Id(), ccuRepSub->GetVarA().Id(), ccuRepSub->GetImmedB(), 0, 0);
            break;
        }
        case MinusSubType::ADDR_MINUS_IMMED_TO_VAR: {
            CcuV2::SubI(instr++, ccuRepSub->GetVarC().Id(), ccuRepSub->GetAddrA().Id(), ccuRepSub->GetImmedB(), 0, 0);
            break;
        }
        default: {
            HCCL_ERROR("Invalid Sub");
            return HCCL_E_PARA;
        }
    }

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepAndTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepAnd* ccuRepAnd, const TransDep &dep)
{
   CHK_PTR_NULL(ccuRepAnd);
   switch (ccuRepAnd->GetSubType()) {
        case AndSubType::VAR_AND_VAR_TO_VAR: {
            CcuV2::And(instr++, ccuRepAnd->GetVarC().Id(), ccuRepAnd->GetVarA().Id(), ccuRepAnd->GetVarB().Id(), 0, 0);
            break;
        }
        case AndSubType::SELF_AND_VAR_VARIABLE: {
            CcuV2::And(instr++, ccuRepAnd->GetVarC().Id(), ccuRepAnd->GetVarC().Id(), ccuRepAnd->GetVarB().Id(), 0, 0);
            break;
        }  
        default: {
            HCCL_ERROR("Invalid And");
            return HCCL_E_PARA;
        }
    }
    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepNotTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepNot* ccuRepNot, const TransDep &dep)
{
    CHK_PTR_NULL(ccuRepNot);
    switch (ccuRepNot->GetSubType()) {
        case NotSubType::VAR_EQUALS_NOT_VAR: {
            CcuV2::Not(instr++, ccuRepNot->GetVarC().Id(), ccuRepNot->GetVarB().Id(), 0, 0);
            break;
        }
        default: {
            HCCL_ERROR("Invalid Not");
            return HCCL_E_PARA;
        }
    }
    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepOrTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepOr* ccuRepOr, const TransDep &dep)
{
   CHK_PTR_NULL(ccuRepOr);
   switch (ccuRepOr->GetSubType()) {
        case OrSubType::VAR_OR_VAR_TO_VAR: {
            CcuV2::Or(instr++, ccuRepOr->GetVarC().Id(), ccuRepOr->GetVarA().Id(), ccuRepOr->GetVarB().Id(), 0, 0);
            break;
        }
        case OrSubType::SELF_OR_VAR_VARIABLE: {
            CcuV2::Or(instr++, ccuRepOr->GetVarC().Id(), ccuRepOr->GetVarC().Id(), ccuRepOr->GetVarB().Id(), 0, 0);
            break;
        }
        default: {
             HCCL_ERROR("Invalid Or");
             return HCCL_E_PARA;
        }
    }
    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepXorTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepXor* ccuRepXor, const TransDep &dep)
{
    CHK_PTR_NULL(ccuRepXor);
    switch (ccuRepXor->GetSubType()) {
        case XorSubType::VAR_XOR_VAR_TO_VAR: {
            CcuV2::Xor(instr++, ccuRepXor->GetVarC().Id(), ccuRepXor->GetVarA().Id(), ccuRepXor->GetVarB().Id(), 0, 0);
            break;
        }
        case XorSubType::SELF_XOR_VAR_VARIABLE: {
            CcuV2::Xor(instr++, ccuRepXor->GetVarC().Id(), ccuRepXor->GetVarC().Id(), ccuRepXor->GetVarB().Id(), 0, 0);
            break;
        }
        default: {
             HCCL_ERROR("Invalid Xor");
             return HCCL_E_PARA;
        }
    }
    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepShLTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepShL* ccuRepShL, const TransDep &dep)
{
    CHK_PTR_NULL(ccuRepShL);
    if (ccuRepShL->GetShiftType() == ShiftType::LOGICAL_SHIFT) {
        switch (ccuRepShL->GetShiftSubType()) {
            case ShiftSubType::VAR_EQUALS_VAR_SHIFT_VAR: {
                CcuV2::SLL(instr++, ccuRepShL->GetVarD().Id(), ccuRepShL->GetVarN().Id(), ccuRepShL->GetVarM().Id(), 0, 0);
                break;
            }
            case ShiftSubType::VAR_SHIFT_ASSIGN_VAR: {
                CcuV2::SLL(instr++, ccuRepShL->GetVarD().Id(), ccuRepShL->GetVarD().Id(), ccuRepShL->GetVarM().Id(), 0, 0);
                break;
            }
            case ShiftSubType::ADDR_EQUALS_VAR_SHIFT_VAR: {
                CcuV2::SLL(instr++, ccuRepShL->GetAddressD().Id(), ccuRepShL->GetVarN().Id(), ccuRepShL->GetVarM().Id(), 0, 0);
                break;
            }
            case ShiftSubType::ADDR_SHIFT_ASSIGN_VAR: {
                CcuV2::SLL(instr++, ccuRepShL->GetAddressD().Id(), ccuRepShL->GetAddressD().Id(), ccuRepShL->GetVarM().Id(), 0, 0);
                break;
            }
            default: {
                HCCL_ERROR("Invalid Shift left");
                return HCCL_E_PARA;
            }
        }
    } else {
        HCCL_ERROR("Invalid Shift");
        return HCCL_E_PARA;
    }
    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepShRTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, CcuRepShR* ccuRepShR, const TransDep &dep)
{
    CHK_PTR_NULL(ccuRepShR);
    if (ccuRepShR->GetShiftType() == ShiftType::LOGICAL_SHIFT) {
        switch (ccuRepShR->GetShiftSubType()) {
            case ShiftSubType::VAR_EQUALS_VAR_SHIFT_VAR: {
                CcuV2::SRL(instr++, ccuRepShR->GetVarD().Id(), ccuRepShR->GetVarN().Id(), ccuRepShR->GetVarM().Id(), 0, 0);
                break;
            }
            case ShiftSubType::VAR_SHIFT_ASSIGN_VAR: {
                CcuV2::SRL(instr++, ccuRepShR->GetVarD().Id(), ccuRepShR->GetVarD().Id(), ccuRepShR->GetVarM().Id(), 0, 0);
                break;
            }
             case ShiftSubType::ADDR_EQUALS_VAR_SHIFT_VAR: {
                CcuV2::SRL(instr++, ccuRepShR->GetAddressD().Id(), ccuRepShR->GetVarN().Id(), ccuRepShR->GetVarM().Id(), 0, 0);
                break;
            }
            case ShiftSubType::ADDR_SHIFT_ASSIGN_VAR: {
                CcuV2::SRL(instr++, ccuRepShR->GetAddressD().Id(), ccuRepShR->GetAddressD().Id(), ccuRepShR->GetVarM().Id(), 0, 0);
                break;
            }
            default: {
                HCCL_ERROR("Invalid Shift right");
                return HCCL_E_PARA;
            }
        }
    } else {
        HCCL_ERROR("Invalid Shift");
        return HCCL_E_PARA;
    }
    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepFuncBlockTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId,
    CcuRepFuncBlock* funcBlockPtr, const TransDep &dep, uint32_t step)
{
    CHK_PTR_NULL(funcBlockPtr);
    std::vector<CcuRepArg>& inArgs = funcBlockPtr->GetInArgs();
    (void)inArgs;
    std::vector<CcuRepArg>& outArgs = funcBlockPtr->GetOutArgs();
    CcuRepReferenceManager* funcManager = funcBlockPtr->GetFuncManager();
    CHK_PTR_NULL(funcManager);
    uint16_t callLayer = funcBlockPtr->GetCallLayer();
    if (step == 0) {
        // 函数入口为nop
        CcuV2::Nop(instr++);
        curInstrId++;
    } else if (step == 1) {
        // 处理输出的参数
        uint32_t iOutArg = 0;
        for (uint32_t i = 0; i < outArgs.size(); i++) {
            if (outArgs[i].type == CcuArgType::VARIABLE) {
                CcuV2::Add(instr++, funcManager->GetFuncOut()[iOutArg++].Id(),
                            outArgs[i].var.Id(), dep.reserveXnId);
                curInstrId++;
            } else if (outArgs[i].type == CcuArgType::VARIABLE_LIST) {
                for (uint32_t j = 0; j < outArgs[i].varList.size(); j++) {
                    CcuV2::Add(instr++, funcManager->GetFuncOut()[iOutArg++].Id(),
                                outArgs[i].varList[j].Id(), dep.reserveXnId);
                    curInstrId++;
                }
            }
        }
        
        // 返回调用处
        uint32_t relJmpInstrNum = 9;  // relJmp需要9条指令
        CcuV2::RelJmp(instr, funcManager->GetFuncRet(callLayer).Id(), curInstrId + relJmpInstrNum, dep.commXn[0], dep.commXn[1]);
        instr += relJmpInstrNum;
        curInstrId += relJmpInstrNum;
        CcuV2::Jump(instr++, funcManager->GetFuncRet(callLayer).Id(), dep.reserveXnId, dep.reserveXnId, 0);
        curInstrId++;
    } else {
        HCCL_ERROR("Unsupported step[%d] for CcuRepFuncBlockTranslate", step);
        return HCCL_E_PARA;
    }
    return HcclResult::HCCL_SUCCESS;
}
 
HcclResult CcuInsGeneraterV2::CcuRepFuncCallTranslate(CcuKernel* ccuKernel, CcuInstr *&curInstr, uint16_t &curInstrId,
    CcuRepFuncCall* funcCallPtr, const TransDep &dep)
{
    (void)curInstr;
    (void)curInstrId;
    CHK_PTR_NULL(funcCallPtr);
    uint32_t iInArg = 0;
    std::vector<CcuRepArg>& inArgs = funcCallPtr->GetInArgs();
    std::vector<CcuRepArg>& outArgs = funcCallPtr->GetOutArgs();
    uint32_t inArgCount = funcCallPtr->GetInArgCount();
    CcuRepReferenceManager* funcManager = funcCallPtr->GetFuncManager();
    CHK_PTR_NULL(funcManager);
    std::shared_ptr<CcuRepFuncBlock>& funcBlock = funcCallPtr->GetFuncBlock();
    CHK_PTR_NULL(funcBlock);
    CcuInstr* instr = funcCallPtr->GetInstr();
    CHK_PTR_NULL(instr);
    Variable funcAddrVar = funcCallPtr->GetFuncAddrVar();
    int32_t callLayer = funcCallPtr->GetCallLayer();
    uint16_t instrId = funcCallPtr->StartInstrId();
 
    std::vector<Variable> formalIns;
    formalIns = funcBlock->GetInArgVars();
    if (static_cast<uint32_t>(formalIns.size()) != inArgCount) {
        HCCL_ERROR("FuncCall arg count mismatch: caller = %u, callee formal = %u",
                                            inArgCount, static_cast<uint32_t>(formalIns.size()));
        return HCCL_E_PARA;
    }

    for (uint32_t i = 0; i < inArgs.size(); i++) {
        if (inArgs[i].type == CcuArgType::VARIABLE) {
            CcuV2::Add(instr + iInArg, formalIns[iInArg].Id(), inArgs[i].var.Id(), dep.reserveXnId);
            iInArg++;
        } else if (inArgs[i].type == CcuArgType::VARIABLE_LIST) {
            for (uint32_t j = 0; j < inArgs[i].varList.size(); j++) {
                CcuV2::Add(instr + iInArg, formalIns[iInArg].Id(), inArgs[i].varList[j].Id(), dep.reserveXnId);
                iInArg++;
            }
        }
    }
 
    uint32_t locId = 0;
    if (funcBlock != nullptr) {
        CcuV2::LoadImdToXn(instr + inArgCount + locId++, funcManager->GetFuncCall().Id(), funcBlock->StartInstrId());
    } else {
        CcuV2::Add(instr + inArgCount + locId++, funcManager->GetFuncCall().Id(), funcAddrVar.Id(), dep.reserveXnId);
    }
    CcuV2::LoadImdToXn(instr + inArgCount + locId++, funcManager->GetFuncRet(callLayer).Id(),
                        instrId + inArgCount + 12); // 需要指向函数返回位置，为输入指令Id + 12
    CcuV2::RelJmp(instr + inArgCount + locId, funcManager->GetFuncCall().Id(),
                  instrId + inArgCount + 11, // Jmp的目标指令为其后11条指令
                  dep.commXn[0], dep.commXn[1]);
    locId += 9;  // relJmp需要9条指令
    CcuV2::Jump(instr + inArgCount + locId++, funcManager->GetFuncCall().Id(), dep.reserveXnId, dep.reserveXnId, 0);
    CcuV2::Nop(instr + inArgCount + locId++);
 
    uint32_t iOutArg = 0;
    uint32_t extraInstrNum = GetInstrCount(funcCallPtr->Type());
    for (uint32_t i = 0; i < outArgs.size(); i++) {
        if (outArgs[i].type == CcuArgType::VARIABLE) {
            CcuV2::Add(instr + inArgCount + extraInstrNum + iOutArg, outArgs[i].var.Id(),
                        funcManager->GetFuncOut()[iOutArg].Id(), dep.reserveXnId);
            iOutArg++;
        } else if (outArgs[i].type == CcuArgType::VARIABLE_LIST) {
            for (uint32_t j = 0; j < outArgs[i].varList.size(); j++) {
                LoadXXInstr(instr + inArgCount + extraInstrNum + iOutArg,
                            outArgs[i].varList[j].Id(), funcManager->GetFuncOut()[iOutArg].Id(), dep.reserveXnId);
                CcuV2::Add(instr + inArgCount + extraInstrNum + iOutArg,
                            outArgs[i].varList[j].Id(), funcManager->GetFuncOut()[iOutArg].Id(), dep.reserveXnId);
                iOutArg++;
            }
        }
    }
    return HcclResult::HCCL_SUCCESS;
}
 
uint32_t GetRelativeInstrId(uint32_t currentInstrId, uint32_t targetInstrId)
{
    if (targetInstrId > currentInstrId) {
        return targetInstrId - currentInstrId;
    } else {
        // CCU V121 确认Jmp反转条件
        return 0x10000 - (currentInstrId - targetInstrId);
    }
}
 
HcclResult CcuInsGeneraterV2::CcuRepJumpTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJump* jumpPtr, const TransDep &dep)
{
    (void)instr;
    (void)curInstrId;
    (void)dep;
    // 翻译直接跳转指令
    CHK_PTR_NULL(jumpPtr);
    std::shared_ptr<CcuRepJumpLabel> jumpLabel = jumpPtr->GetJumpLabel();
    CHK_PTR_NULL(jumpLabel);
    uint16_t instrIdOffset = GetRelativeInstrId(jumpPtr->StartInstrId() + 1, jumpLabel->StartInstrId());
    CcuV2::LoadImdToXn(jumpPtr->GetInstr() + 0, jumpPtr->GetTargetInstrId().Id(), instrIdOffset, 0, 0);
    //  无条件跳转
    CcuV2::Jump(jumpPtr->GetInstr() + 1, jumpPtr->GetTargetInstrId().Id(), 0, 0, static_cast<int>(ConditionType::DEFAULT));
 
    return HcclResult::HCCL_SUCCESS;
}
 
HcclResult CcuInsGeneraterV2::CcuRepJumpTranslateV2Base(CcuInstr *&curInstr, uint16_t &curInstrId, CcuRepJumpBase* jumpBasePtr,
                                                    uint64_t expected, const Variable &condition, const Variable &expectedVar,
                                                    ConditionType condType)
{
    (void)curInstr;
    (void)curInstrId;
    CHK_PTR_NULL(jumpBasePtr);
    CcuInstr* instr = jumpBasePtr->GetInstr();
    uint16_t instrId = jumpBasePtr->StartInstrId();
    Variable& targetInstrId = jumpBasePtr->GetTargetInstrId();
    std::shared_ptr<CcuRepJumpLabel> jumpLabel = jumpBasePtr->GetJumpLabel();
    CHK_PTR_NULL(jumpLabel);
 
    if (jumpBasePtr->IsComparedWithImmd()) {
        CcuV2::LoadImdToXn(instr + 0, expectedVar.Id(), expected, 0, 0);
        uint16_t instrIdOffset = GetRelativeInstrId(instrId + 2, jumpLabel->StartInstrId()); // 2: jump指令偏移
        CcuV2::LoadImdToXn(instr + 1, targetInstrId.Id(), instrIdOffset, 0, 0);
        CcuV2::Jump(instr + 2, targetInstrId.Id(), condition.Id(), expectedVar.Id(), // 2: jump指令偏移
                    static_cast<int>(condType));
    } else {
        uint16_t instrIdOffset = GetRelativeInstrId(instrId + 1, jumpLabel->StartInstrId());
        CcuV2::LoadImdToXn(instr + 0, targetInstrId.Id(), instrIdOffset, 0, 0);
        CcuV2::Jump(instr + 1, targetInstrId.Id(), condition.Id(), expectedVar.Id(), static_cast<int>(condType));
    }
    
    return HcclResult::HCCL_SUCCESS;
}
 
HcclResult CcuInsGeneraterV2::CcuRepJumpNETranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpNE* jumpNEPtr, const TransDep &dep)
{
    (void)dep;
    CHK_PTR_NULL(jumpNEPtr);
    return CcuRepJumpTranslateV2Base(instr, curInstrId, jumpNEPtr, jumpNEPtr->GetExpectedNum(), jumpNEPtr->GetCondition(),
                                    jumpNEPtr->GetExpectedVar(), ConditionType::NOT_EQUAL);
}
 
HcclResult CcuInsGeneraterV2::CcuRepJumpEQTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpEQ* jumpEQPtr, const TransDep &dep)
{
    (void)dep;
    CHK_PTR_NULL(jumpEQPtr);
    return CcuRepJumpTranslateV2Base(instr, curInstrId, jumpEQPtr, jumpEQPtr->GetExpectedNum(), jumpEQPtr->GetCondition(),
                                    jumpEQPtr->GetExpectedVar(), ConditionType::EQUAL);
}
 
HcclResult CcuInsGeneraterV2::CcuRepJumpLETranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpLE* jumpLEPtr, const TransDep &dep)
{
    (void)dep;
    CHK_PTR_NULL(jumpLEPtr);
    return CcuRepJumpTranslateV2Base(instr, curInstrId, jumpLEPtr, jumpLEPtr->GetExpectedNum(), jumpLEPtr->GetCondition(),
                                    jumpLEPtr->GetExpectedVar(), ConditionType::LESS_EQUAL);
}
 
HcclResult CcuInsGeneraterV2::CcuRepJumpGETranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpGE* jumpGEPtr, const TransDep &dep)
{
    (void)dep;
    CHK_PTR_NULL(jumpGEPtr);
    return CcuRepJumpTranslateV2Base(instr, curInstrId, jumpGEPtr, jumpGEPtr->GetExpectedNum(), jumpGEPtr->GetCondition(),
                                    jumpGEPtr->GetExpectedVar(), ConditionType::GREATER_EQUAL);
}
 
HcclResult CcuInsGeneraterV2::CcuRepJumpGTTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpGT* jumpGTPtr, const TransDep &dep)
{
    (void)dep;
    CHK_PTR_NULL(jumpGTPtr);
    return CcuRepJumpTranslateV2Base(instr, curInstrId, jumpGTPtr, jumpGTPtr->GetExpectedNum(), jumpGTPtr->GetCondition(),
                                    jumpGTPtr->GetExpectedVar(), ConditionType::GREATER_THAN);
}
 
HcclResult CcuInsGeneraterV2::CcuRepJumpLTTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepJumpLT* jumpLTPtr, const TransDep &dep)
{
    (void)dep;
    CHK_PTR_NULL(jumpLTPtr);
    return CcuRepJumpTranslateV2Base(instr, curInstrId, jumpLTPtr, jumpLTPtr->GetExpectedNum(), jumpLTPtr->GetCondition(),
                                    jumpLTPtr->GetExpectedVar(), ConditionType::LESS_THAN);
}


HcclResult CcuInsGeneraterV2::CcuRepLoopTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepLoop* loopPtr)
{
    (void)curInstrId;
    CHK_PTR_NULL(loopPtr);
    auto loopBlock = loopPtr->GetLoopBlock();
    CHK_PTR_NULL(loopBlock);
    CcuV2::Loop(instr++, loopBlock->StartInstrId(), loopBlock->StartInstrId() + loopBlock->InstrCount() - 1,
                loopPtr->GetLoopIterNum().Id(), loopPtr->GetLoopGsaOffset().Id(), loopPtr->GetLoopParam()->Id());
    return HcclResult::HCCL_SUCCESS;
}
 
HcclResult CcuInsGeneraterV2::CcuRepLoopCallTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepLoopCall* loopCallPtr, const TransDep &dep)
{
    (void)curInstrId;
    (void)dep;
    CHK_PTR_NULL(loopCallPtr);
    std::vector<CcuRepArg> &inArgs = loopCallPtr->GetInArgs();
    auto loopBlock = loopCallPtr->GetLoopBlock();
    CHK_PTR_NULL(loopBlock);
 
    for (uint32_t i = 0; i < inArgs.size(); i++) {
        if (inArgs[i].type == CcuArgType::VARIABLE && loopBlock->GetArg(i).type == CcuArgType::VARIABLE) {
            CcuV2::Assign(instr++, loopBlock->GetArg(i).var.Id(), inArgs[i].var.Id());
        } else if (inArgs[i].type == CcuArgType::VARIABLE_LIST
                   && loopBlock->GetArg(i).type == CcuArgType::VARIABLE_LIST) {
            if (inArgs[i].varList.size() != loopBlock->GetArg(i).varList.size()) {
                HCCL_ERROR("Mismatched Arg Size");
                return HCCL_E_PARA;
            }
            for (uint32_t j = 0; j < inArgs[i].varList.size(); j++) {
                CcuV2::Assign(instr++, loopBlock->GetArg(i).varList[j].Id(), inArgs[i].varList[j].Id());
            }
        } else if (inArgs[i].type == CcuArgType::MEMORY && loopBlock->GetArg(i).type == CcuArgType::MEMORY) {
            CcuV2::Assign(instr++, loopBlock->GetArg(i).mem.addr.Id(), inArgs[i].mem.addr.Id());
            CcuV2::Assign(instr++, loopBlock->GetArg(i).mem.token.Id(), inArgs[i].mem.token.Id());
        } else if (inArgs[i].type == CcuArgType::LOCAL_ADDR && loopBlock->GetArg(i).type == CcuArgType::LOCAL_ADDR) {
            CcuV2::Assign(instr++, loopBlock->GetArg(i).localAddr.addr.Id(), inArgs[i].localAddr.addr.Id());
            CcuV2::Assign(instr++, loopBlock->GetArg(i).localAddr.token.Id(), inArgs[i].localAddr.token.Id());
        } else if (inArgs[i].type == CcuArgType::REMOTE_ADDR && loopBlock->GetArg(i).type == CcuArgType::REMOTE_ADDR) {
            CcuV2::Assign(instr++, loopBlock->GetArg(i).remoteAddr.addr.Id(), inArgs[i].remoteAddr.addr.Id());
            CcuV2::Assign(instr++, loopBlock->GetArg(i).remoteAddr.token.Id(), inArgs[i].remoteAddr.token.Id());
        } else if (inArgs[i].type == CcuArgType::MEMORY_LIST && loopBlock->GetArg(i).type == CcuArgType::MEMORY_LIST) {
            if (inArgs[i].memList.size() != loopBlock->GetArg(i).memList.size()) {
                HCCL_ERROR("Mismatched Arg Size");
                return HCCL_E_PARA;
            }
            for (uint32_t j = 0; j < inArgs[i].memList.size(); j++) {
                CcuV2::Assign(instr++, loopBlock->GetArg(i).memList[j].addr.Id(), inArgs[i].memList[j].addr.Id());
                CcuV2::Assign(instr++, loopBlock->GetArg(i).memList[j].token.Id(), inArgs[i].memList[j].token.Id());
            }
        } else if (inArgs[i].type == CcuArgType::LOCAL_ADDR_LIST && loopBlock->GetArg(i).type == CcuArgType::LOCAL_ADDR_LIST) {
            if (inArgs[i].localAddrList.size() != loopBlock->GetArg(i).localAddrList.size()) {
                HCCL_ERROR("Mismatched Arg Size");
                return HCCL_E_PARA;
            }
            for (uint32_t j = 0; j < inArgs[i].localAddrList.size(); j++) {
                CcuV2::Assign(instr++, loopBlock->GetArg(i).localAddrList[j].addr.Id(), inArgs[i].localAddrList[j].addr.Id());
                CcuV2::Assign(instr++, loopBlock->GetArg(i).localAddrList[j].token.Id(), inArgs[i].localAddrList[j].token.Id());
            }
        } else if (inArgs[i].type == CcuArgType::REMOTE_ADDR_LIST && loopBlock->GetArg(i).type == CcuArgType::REMOTE_ADDR_LIST) {
            if (inArgs[i].remoteAddrList.size() != loopBlock->GetArg(i).remoteAddrList.size()) {
                HCCL_ERROR("Mismatched Arg Size");
                return HCCL_E_PARA;
            }
            for (uint32_t j = 0; j < inArgs[i].remoteAddrList.size(); j++) {
                CcuV2::Assign(instr++, loopBlock->GetArg(i).remoteAddrList[j].addr.Id(), inArgs[i].remoteAddrList[j].addr.Id());
                CcuV2::Assign(instr++, loopBlock->GetArg(i).remoteAddrList[j].token.Id(), inArgs[i].remoteAddrList[j].token.Id());
            }
        } else {
             HCCL_ERROR("Mismatched Arg Type");
             return HCCL_E_PARA;
        }
    }
 
    return HcclResult::HCCL_SUCCESS;
}
 
HcclResult CcuInsGeneraterV2::CcuRepSetLoopTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepSetLoop* setLoopPtr)
{
    (void)curInstrId;
    CHK_PTR_NULL(setLoopPtr);
    // CCU V121 将executorId赋值给loop指令的Xp，上层计算的loopContextId实际上没有用
    CcuV2::LoadImdToXn(instr++, setLoopPtr->loopParam.Id(), setLoopPtr->executor.Id());
    return HcclResult::HCCL_SUCCESS;
}

 
HcclResult CcuInsGeneraterV2::CcuRepLoadTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId,     CcuRepLoad* loadPtr, const TransDep &dep)
{
    (void)curInstrId;
    CHK_PTR_NULL(loadPtr);
    CHK_PTR_NULL(ccuKernel);
    auto constValue2VarMap = ccuKernel->GetConstValue2VarMap();
    CcuV2::CacheConfig cacheConfig{0x0, 0x0};

    // var寄存器的真实id在常量准备阶段（Register）无法获取，故不记录在常量表中，单独赋值处理
    CcuV2::LoadImdToXn(instr++, dep.commXn[0], loadPtr->GetVar().Id()); // dst xn id
    CcuV2::LoadXFromMem(instr++,
                        dep.commXn[0],
                        constValue2VarMap[loadPtr->GetAddr()].Id(),
                        constValue2VarMap[dep.memTokenInfo].Id(),
                        constValue2VarMap[CCU_RESOURCE_XN_PER_SIZE * loadPtr->GetNum()].Id(),
                        cacheConfig, dep.commSignal, loadPtr->GetMask());
    CcuV2::SetCKE(instr++, 0, 0, dep.commSignal, loadPtr->GetMask(), 1);
 
    return HcclResult::HCCL_SUCCESS;
}
 
HcclResult CcuInsGeneraterV2::CcuRepLoadVarTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId,     CcuRepLoadVar* loadVarPtr, const TransDep &dep)
{
    (void)curInstrId;
    CHK_PTR_NULL(loadVarPtr);
    CHK_PTR_NULL(ccuKernel);
    auto constValue2VarMap = ccuKernel->GetConstValue2VarMap();
    CcuV2::CacheConfig cacheConfig{0x0, 0x0};

    // var寄存器的真实id在常量准备阶段（Register）无法获取，故不记录在常量表中，单独赋值处理
    CcuV2::LoadImdToXn(instr++, dep.commXn[0], loadVarPtr->GetVar().Id()); // dst xn id
    CcuV2::LoadXFromMem(instr++,
                        dep.commXn[0],
                        loadVarPtr->GetSrc().Id(),
                        constValue2VarMap[dep.memTokenInfo].Id(),
                        constValue2VarMap[CCU_RESOURCE_XN_PER_SIZE * loadVarPtr->GetNum()].Id(),
                        cacheConfig, dep.commSignal, loadVarPtr->GetMask());
    CcuV2::SetCKE(instr++, 0, 0, dep.commSignal, loadVarPtr->GetMask(), 1);
    return HcclResult::HCCL_SUCCESS;
}
 
HcclResult CcuInsGeneraterV2::CcuRepLoadArgTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId,     CcuRepLoadArg* loadArgPtr, const TransDep &dep)
{
    (void)curInstrId;
    CHK_PTR_NULL(loadArgPtr);
    if (dep.isFuncBlock) {
        // Xn(var) = Xn(loadXnId) + 0
        CcuV2::Add(instr++, loadArgPtr->GetVar().Id(), dep.loadXnId, dep.reserveXnId);
    } else {
        CcuV2::LoadSqeArgsToX(instr++, loadArgPtr->GetVar().Id(), loadArgPtr->GetArgId());
    }
 
    return HcclResult::HCCL_SUCCESS;
}
 
HcclResult CcuInsGeneraterV2::CcuRepNopTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepNop* nopPtr, const TransDep &dep)
{
    (void)curInstrId;
    (void)nopPtr;
    (void)dep;
    CcuV2::Nop(instr++);
 
    return HcclResult::HCCL_SUCCESS;
}
 
HcclResult CcuInsGeneraterV2::CcuRepStoreTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId,     CcuRepStore* storePtr, const TransDep &dep)
{
    (void)curInstrId;
    CHK_PTR_NULL(storePtr);
    CHK_PTR_NULL(ccuKernel);
    auto constValue2VarMap = ccuKernel->GetConstValue2VarMap();
    CcuV2::CacheConfig cacheConfig{0x0, 0x0};

    // var寄存器的真实id在常量准备阶段（Register）无法获取，故不记录在常量表中，单独赋值处理
    CcuV2::LoadImdToXn(instr++, dep.commXn[0], storePtr->GetVar().Id()); // src xn id
    CcuV2::StoreXToMem(instr++,
                        constValue2VarMap[storePtr->GetAddr()].Id(),
                        constValue2VarMap[dep.memTokenInfo].Id(),
                        dep.commXn[0],
                        constValue2VarMap[CCU_RESOURCE_XN_PER_SIZE * storePtr->GetNum()].Id(),
                        cacheConfig, dep.commSignal, storePtr->GetMask());
    CcuV2::SetCKE(instr++, 0, 0, dep.commSignal, storePtr->GetMask(), 1);
 
    return HcclResult::HCCL_SUCCESS;
}
 
HcclResult CcuInsGeneraterV2::CcuRepStoreVarTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId, CcuRepStoreVar* storeVarPtr, const TransDep &dep)
{
    CHK_PTR_NULL(storeVarPtr);
    CHK_PTR_NULL(ccuKernel);
    (void)curInstrId;   
    CcuV2::CacheConfig cacheConfig{0x0, 0x0};

    // var寄存器的真实id在常量准备阶段（Register）无法获取，故不记录在常量表中，单独赋值处理
    CcuV2::LoadImdToXn(instr++, dep.commXn[0], storeVarPtr->GetVar().Id());
    auto constValue2VarMap = ccuKernel->GetConstValue2VarMap();
    if (storeVarPtr->GetHscbFlag()) {
        CcuV2::HSCBStoreXToMem(instr++,
                                storeVarPtr->GetDst().Id(),
                                dep.commXn[0],
                                constValue2VarMap[CCU_RESOURCE_XN_PER_SIZE * storeVarPtr->GetNum()].Id(),
                                cacheConfig, dep.commSignal, storeVarPtr->GetMask());
        CcuV2::SetCKE(instr++, 0, 0, dep.commSignal, storeVarPtr->GetMask(), 1);
    } else {
        CcuV2::StoreXToMem(instr++,
                            storeVarPtr->GetDst().Id(),
                            constValue2VarMap[dep.memTokenInfo].Id(),
                            dep.commXn[0],
                            constValue2VarMap[CCU_RESOURCE_XN_PER_SIZE * storeVarPtr->GetNum()].Id(),
                            cacheConfig, dep.commSignal, storeVarPtr->GetMask());
    }
    CcuV2::SetCKE(instr++, 0, 0, dep.commSignal, storeVarPtr->GetMask(), 1);

    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::PrepareConstValue(const CcuRepBase* repPtr, const TransDep &dep, CcuKernel *ccuKernel)
{
    CHK_PTR_NULL(repPtr);
    CHK_PTR_NULL(ccuKernel);
    // 为每个需要翻译常量赋值指令的rep收集翻译需求
    void *channelPtr{nullptr};
    HCCL_INFO("CcuInsGeneraterV2::PrepareConstValue Current RepType[%d]", repPtr->Type());
    switch(repPtr->Type()) {
        case CcuRepType::LOAD: {
            CcuRepLoad* loadPtr = const_cast<CcuRepLoad*>(dynamic_cast<const CcuRepLoad*>(repPtr));
            CHK_PTR_NULL(loadPtr);
            std::vector<uint64_t> values = {loadPtr->GetAddr(),  // src addr
                                            dep.memTokenInfo,    // src token
                                            CCU_RESOURCE_XN_PER_SIZE * loadPtr->GetNum()};  // length

            CHK_RET(ccuKernel->Add2ConstValue2VarMap(values));
            break;
        }
        case CcuRepType::LOAD_VAR: {
            CcuRepLoadVar* loadVarPtr = const_cast<CcuRepLoadVar*>(dynamic_cast<const CcuRepLoadVar*>(repPtr));
            CHK_PTR_NULL(loadVarPtr);
            std::vector<uint64_t> values = {dep.memTokenInfo,  // src token
                                            CCU_RESOURCE_XN_PER_SIZE * loadVarPtr->GetNum()};  // length

            CHK_RET(ccuKernel->Add2ConstValue2VarMap(values));
            break;
        }
        case CcuRepType::STORE: {
            CcuRepStore* storePtr = const_cast<CcuRepStore*>(dynamic_cast<const CcuRepStore*>(repPtr));
            CHK_PTR_NULL(storePtr);
            std::vector<uint64_t> values = {storePtr->GetAddr(),  // dst addr
                                            dep.memTokenInfo,     // dst token
                                            CCU_RESOURCE_XN_PER_SIZE * storePtr->GetNum()};  // length

            CHK_RET(ccuKernel->Add2ConstValue2VarMap(values));
            break;
        }
        case CcuRepType::STORE_VAR: {
            CcuRepStoreVar* storeVarPtr = const_cast<CcuRepStoreVar*>(dynamic_cast<const CcuRepStoreVar*>(repPtr));
            CHK_PTR_NULL(storeVarPtr);
            std::vector<uint64_t> values = {CCU_RESOURCE_XN_PER_SIZE * storeVarPtr->GetNum()};     // length

            if (!storeVarPtr->GetHscbFlag()) {values.push_back(dep.memTokenInfo);}
            CHK_RET(ccuKernel->Add2ConstValue2VarMap(values));
            break;
        }
        case CcuRepType::REM_POST_SEM: {
            CcuRepRemPostSem* repRemPostSemPtr = const_cast<CcuRepRemPostSem*>(dynamic_cast<const CcuRepRemPostSem*>(repPtr));
            CHK_PTR_NULL(repRemPostSemPtr);
            CHK_RET(static_cast<HcclResult>(HcommChannelGet(repRemPostSemPtr->GetChannel(), &channelPtr)));
            CcuUrmaChannel *channelImpl = dynamic_cast<CcuUrmaChannel*>(static_cast<Channel*>(channelPtr));
            CHK_PTR_NULL(channelImpl);

            uint64_t rmtSignalAddr{0};
            uint32_t rmtTokenId{0};
            uint32_t rmtTokenValue{0};
            uint32_t channelId = channelImpl->GetChannelId();

            if (channelImpl->GetRmtSignalAddrByIndex(repRemPostSemPtr->GetSemIndex(), rmtSignalAddr) != HcclResult::HCCL_SUCCESS) {
                HCCL_ERROR("[CcuInsGeneraterV2][%s] failed to get remote signal addr, channelHandle[0x%llx].",
                    __func__, repRemPostSemPtr->GetChannel());
                return HCCL_E_UNAVAIL;
            }

            channelImpl->GetRmtCcuBufferTokenInfo(rmtTokenId, rmtTokenValue);
            uint64_t rmtToken = CcuRep::GetToken(rmtTokenId, rmtTokenValue, 1);

            std::vector<uint64_t> values = {channelId, rmtSignalAddr, rmtToken};
            CHK_RET(ccuKernel->Add2ConstValue2VarMap(values));
            break;
        }
        case CcuRepType::REM_POST_VAR: {
            CcuRepRemPostVar* repRemPostVarPtr = const_cast<CcuRepRemPostVar*>(dynamic_cast<const CcuRepRemPostVar*>(repPtr));
            CHK_PTR_NULL(repRemPostVarPtr);
            CHK_RET(static_cast<HcclResult>(HcommChannelGet(repRemPostVarPtr->GetChannel(), &channelPtr)));
            CcuUrmaChannel *channelImpl = dynamic_cast<CcuUrmaChannel*>(static_cast<Channel*>(channelPtr));
            CHK_PTR_NULL(channelImpl);

            uint32_t channelId = channelImpl->GetChannelId();
            uint64_t rmtSignalAddr{0};
            uint32_t rmtTokenId{0};
            uint32_t rmtTokenValue{0};
            uint64_t rmtVarAddr{0};
            if (channelImpl->GetRmtSignalAddrByIndex(repRemPostVarPtr->GetSemIndex(), rmtSignalAddr) != HcclResult::HCCL_SUCCESS) {
                HCCL_ERROR("[CcuInsGeneraterV2][%s] failed to get remote signal addr, channelHandle[0x%llx].",
                    __func__, repRemPostVarPtr->GetChannel());
                return HCCL_E_UNAVAIL;
            }
            if (channelImpl->GetRmtVarAddrByIndex(repRemPostVarPtr->GetParamIndex(), rmtVarAddr) != HcclResult::HCCL_SUCCESS) {
                HCCL_ERROR("[CcuInsGeneraterV2][%s] failed to get remote var addr, channelHandle[0x%llx].",
                    __func__, repRemPostVarPtr->GetChannel());
                return HCCL_E_UNAVAIL;
            }

            channelImpl->GetRmtCcuBufferTokenInfo(rmtTokenId, rmtTokenValue);
            uint64_t rmtToken = CcuRep::GetToken(rmtTokenId, rmtTokenValue, 1);

            std::vector<uint64_t> values = {channelId, rmtSignalAddr, rmtToken, rmtVarAddr};

            CHK_RET(ccuKernel->Add2ConstValue2VarMap(values));
            break;
        }
        case CcuRepType::WRITE: {
            CcuRepWrite* repWritePtr = const_cast<CcuRepWrite*>(dynamic_cast<const CcuRepWrite*>(repPtr));
            CHK_PTR_NULL(repWritePtr);
            CHK_RET(static_cast<HcclResult>(HcommChannelGet(repWritePtr->GetChannel(), &channelPtr)));
            CcuUrmaChannel *channelImpl = dynamic_cast<CcuUrmaChannel*>(static_cast<Channel*>(channelPtr));
            CHK_PTR_NULL(channelImpl);
            uint32_t rmtTokenId{0};
            uint32_t rmtTokenValue{0};
            CHK_RET(channelImpl->GetRmtCcuBufferTokenInfo(rmtTokenId, rmtTokenValue));
            uint64_t rmtToken = CcuRep::GetToken(rmtTokenId, rmtTokenValue, 1);

            std::vector<uint64_t> values = {channelImpl->GetChannelId(), rmtToken};
            CHK_RET(ccuKernel->Add2ConstValue2VarMap(values));
            break;
        }
        case CcuRepType::READ: {
            CcuRepRead* repReadPtr = const_cast<CcuRepRead*>(dynamic_cast<const CcuRepRead*>(repPtr));
            CHK_PTR_NULL(repReadPtr);
            CHK_RET(static_cast<HcclResult>(HcommChannelGet(repReadPtr->GetChannel(), &channelPtr)));
            CcuUrmaChannel *channelImpl = dynamic_cast<CcuUrmaChannel*>(static_cast<Channel*>(channelPtr));
            CHK_PTR_NULL(channelImpl);
            std::vector<uint64_t> values = {channelImpl->GetChannelId()};
            CHK_RET(ccuKernel->Add2ConstValue2VarMap(values));
            break;
        }
        case CcuRepType::BUF_WRITE: {
            CcuRepBufWrite* repBufWritePtr = const_cast<CcuRepBufWrite*>(dynamic_cast<const CcuRepBufWrite*>(repPtr));
            CHK_PTR_NULL(repBufWritePtr);
            CHK_RET(static_cast<HcclResult>(HcommChannelGet(repBufWritePtr->GetChannel(), &channelPtr)));
            CcuUrmaChannel *channelImpl = dynamic_cast<CcuUrmaChannel*>(static_cast<Channel*>(channelPtr));
            CHK_PTR_NULL(channelImpl);
            uint32_t rmtTokenId{0};
            uint32_t rmtTokenValue{0};
            CHK_RET(channelImpl->GetRmtCcuBufferTokenInfo(rmtTokenId, rmtTokenValue));
            uint64_t rmtToken = CcuRep::GetToken(rmtTokenId, rmtTokenValue, 1);

            std::vector<uint64_t> values = {channelImpl->GetChannelId(), rmtToken, dep.ccuResSpaceTokenInfo};
            CHK_RET(ccuKernel->Add2ConstValue2VarMap(values));
            break;
        }
        case CcuRepType::BUF_READ: {
            CcuRepBufRead* repBufReadPtr = const_cast<CcuRepBufRead*>(dynamic_cast<const CcuRepBufRead*>(repPtr));
            CHK_PTR_NULL(repBufReadPtr);
            CHK_RET(static_cast<HcclResult>(HcommChannelGet(repBufReadPtr->GetChannel(), &channelPtr)));
            CcuUrmaChannel *channelImpl = dynamic_cast<CcuUrmaChannel*>(static_cast<Channel*>(channelPtr));
            CHK_PTR_NULL(channelImpl);
            std::vector<uint64_t> values = {channelImpl->GetChannelId(), dep.ccuResSpaceTokenInfo};
            CHK_RET(ccuKernel->Add2ConstValue2VarMap(values));
            break;
        }
        case CcuRepType::RECORD_SHARED_NOTIFY: {
            CcuRepRecordSharedNotify* sharedNotifyPtr =
                const_cast<CcuRepRecordSharedNotify*>(dynamic_cast<const CcuRepRecordSharedNotify*>(repPtr));
            CHK_PTR_NULL(sharedNotifyPtr);
            uint64_t ckeAddr = dep.xnBaseAddr[sharedNotifyPtr->GetNotify().DieId()] +
                CCU_RESOURCE_XN_V2_RESERVE_SIZE + (sharedNotifyPtr->GetNotify().Id() * CCU_RESOURCE_CKE_PER_SIZE);
            std::vector<uint64_t> values = {ckeAddr,  // dst addr
                                            dep.memTokenInfo,     // dst token
                                            CCU_RESOURCE_CKE_MASK_LENGTH,  // length
                                            sharedNotifyPtr->GetMask()};  // src xn
            CHK_RET(ccuKernel->Add2ConstValue2VarMap(values));
            break;
        }
        default: {
            break;
        }
    }
    return HcclResult::HCCL_SUCCESS;
}

HcclResult CcuInsGeneraterV2::CcuRepLoopGroupBundleTranslate(CcuKernel* ccuKernel, CcuInstr *&instr, uint16_t &curInstrId,
    CcuRepLoopGroupBundle* bundlePtr, const TransDep &dep)
{
    UNUSED(ccuKernel);
    CHK_PTR_NULL(bundlePtr);
    const auto &loops = bundlePtr->GetLoops();
    const auto layout = bundlePtr->GetLayout();
    // 兼容路径：V2 下需插入位重排指令
    const bool isCompat = (layout == CcuRepLoopGroupBundle::Layout::PackedVar);
    const bool isConfig = (layout == CcuRepLoopGroupBundle::Layout::Config);

    // 每 loop 寄存器：按各 loop 自身构造方式载入，与 group 的构造方式相互独立
    for (const auto &loop : loops) {
        CcuV2::LoadImdToXn(instr++, loop.ctxIdVar.Id(), loop.executor.Id());
        curInstrId++;
        if (loop.layout == CcuRepLoopGroupBundle::Layout::Config) {
            CcuV2::LoadImdToXn(instr++, loop.iterNumVar.Id(), loop.config.iterNum);
            curInstrId++;
            CcuV2::LoadImdToXn(instr++, loop.addrOffsetVar.Id(), loop.config.addrOffset);
            curInstrId++;
        } else if (loop.layout == CcuRepLoopGroupBundle::Layout::PackedVar) {
            // loopParamVar 布局：iterNum[12:0] gsaOffset[44:13] ctxId[52:45]
            CcuV2::LoadImdToXn(instr++, dep.reserveXnId, 0x1FFFULL);
            curInstrId++;
            CcuV2::And(instr++, loop.iterNumVar.Id(), loop.loopParamVar.Id(), dep.reserveXnId);
            curInstrId++;
            CcuV2::LoadImdToXn(instr++, dep.reserveXnId, 13);  // 右移13位
            curInstrId++;
            CcuV2::SRL(instr++, loop.addrOffsetVar.Id(), loop.loopParamVar.Id(), dep.reserveXnId);
            curInstrId++;
            CcuV2::LoadImdToXn(instr++, dep.reserveXnId, 0xFFFFFFFFULL);
            curInstrId++;
            CcuV2::And(instr++, loop.addrOffsetVar.Id(), loop.addrOffsetVar.Id(), dep.reserveXnId);
            curInstrId++;
        }
    }

    // loopGroupConfig：config 按 960 位分布打包立即数；兼容路径把旧 parallelVar 重排到新分布
    // 新分布：LoopNum[9:0] RepeatLoopIndex[18:10] ExtendNum[27:19]
    // 旧分布：totalLoopNum<<41 repeatLoopIndex<<48 repeatNum<<55
    uint16_t loopGroupConfigId = bundlePtr->GetParallelVar().Id();
    if (isConfig) {
        const auto &cfg = bundlePtr->GetConfig();
        uint64_t parallelImm = GetParallelParamV2(cfg.cloneNum, bundlePtr->GetRepeatLoopIdx(),
                                                  bundlePtr->GetTotalLoopNum());
        CcuV2::LoadImdToXn(instr++, bundlePtr->GetParallelVar().Id(), parallelImm);
        curInstrId++;
        uint64_t offsetImm = GetOffsetParam(cfg.addrOffset, cfg.ccuBufferOffset, cfg.eventOffset);
        CcuV2::LoadImdToXn(instr++, bundlePtr->GetOffsetParam().Id(), offsetImm);
        curInstrId++;
        CcuV2::LoadImdToXn(instr++, bundlePtr->GetXnOffsetVar().Id(), cfg.varOffset);
        curInstrId++;
    } else if (isCompat) {
        const uint16_t newXm = bundlePtr->GetNewParallelVar().Id();
        const uint16_t scratch = bundlePtr->GetScratchVar().Id();
        const uint16_t src = bundlePtr->GetParallelVar().Id();
        struct FieldMap { uint16_t srcShift; uint16_t dstShift; };
        const FieldMap fields[] = {{41, 0}, {48, 10}, {55, 19}};
        for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
            const uint16_t dst = (i == 0) ? newXm : scratch;
            CcuV2::LoadImdToXn(instr++, dep.reserveXnId, fields[i].srcShift);
            curInstrId++;
            CcuV2::SRL(instr++, dst, src, dep.reserveXnId);
            curInstrId++;
            CcuV2::LoadImdToXn(instr++, dep.reserveXnId, 0x7FULL);
            curInstrId++;
            CcuV2::And(instr++, dst, dst, dep.reserveXnId);
            curInstrId++;
            if (fields[i].dstShift != 0) {
                CcuV2::LoadImdToXn(instr++, dep.reserveXnId, fields[i].dstShift);
                curInstrId++;
                CcuV2::SLL(instr++, dst, dst, dep.reserveXnId);
                curInstrId++;
                CcuV2::Or(instr++, newXm, newXm, scratch);
                curInstrId++;
            }
        }
        CcuV2::LoadImdToXn(instr++, dep.reserveXnId, 0);
        curInstrId++;
        loopGroupConfigId = newXm;
    }

    // LoopGroup：loops 定义在其后第 3 条起（跳过 2 条无条件跳转）
    // xnOffset(Xp)：config/version960 有来源，兼容路径无来源填 0
    const uint16_t xnOffsetId = isCompat ? dep.reserveXnId : bundlePtr->GetXnOffsetVar().Id();
    CcuV2::LoopGroup(instr++, curInstrId + 3, loopGroupConfigId, bundlePtr->GetOffsetParam().Id(), xnOffsetId);  // 向后3条为loop入口
    curInstrId++;

    // 无条件跳转，跳过后续 loop 定义
    const uint16_t loopCount = static_cast<uint16_t>(loops.size());
    const uint16_t jumpInstrId = curInstrId + 1;
    const uint16_t targetInstrId = curInstrId + 2 + loopCount;  // 跳转目的为loop指令后额外2条
    CcuV2::LoadImdToXn(instr++, dep.reserveXnId, GetRelativeInstrId(jumpInstrId, targetInstrId));
    curInstrId++;
    CcuV2::Jump(instr++, dep.reserveXnId, 0, 0, static_cast<int>(ConditionType::DEFAULT));
    curInstrId++;

    for (const auto &loop : loops) {
        const auto &block = loop.repLoopBlock;
        CHK_PTR_NULL(block);
        CcuV2::Loop(instr++, block->StartInstrId(), block->StartInstrId() + block->InstrCount() - 1,
                    loop.iterNumVar.Id(), loop.addrOffsetVar.Id(), loop.ctxIdVar.Id());
        curInstrId++;
    }

    CcuV2::LoadImdToXn(instr++, dep.reserveXnId, 0);
    curInstrId++;

    return HcclResult::HCCL_SUCCESS;
}

uint16_t CcuInsGeneraterV2::CcuRepLoopGroupBundleInstrCount(CcuRepLoopGroupBundle* bundlePtr)
{
    if (bundlePtr == nullptr) {
        Hccl::THROW<Hccl::CcuApiException>("[%s] bundlePtr is nullptr", __func__);
    }
    uint16_t total = 0;
    // 每 loop 按自身构造方式计条数
    for (const auto &loop : bundlePtr->GetLoops()) {
        switch (loop.layout) {
            case CcuRepLoopGroupBundle::Layout::Config:
                total += 4;  // 3 条载入(ctxId/iterNum/gsaOffset) + 1 条 Loop
                break;
            case CcuRepLoopGroupBundle::Layout::VersionV2:
                total += 2;  // 1 条 ctxId 载入 + 1 条 Loop
                break;
            case CcuRepLoopGroupBundle::Layout::PackedVar:
            default:
                total += 8;  // 7 条(ctxId1 + 位重排6) + 1 条 Loop
                break;
        }
    }
    // group 头按 group 自身构造方式计条数
    switch (bundlePtr->GetLayout()) {
        case CcuRepLoopGroupBundle::Layout::Config:
            total += 7;  // 打包3(parallel/offset/xnOffset) + loopgroup1 + 跳过2 + 收尾1
            break;
        case CcuRepLoopGroupBundle::Layout::VersionV2:
            total += 4;  // loopgroup1 + 跳过2 + 收尾1
            break;
        case CcuRepLoopGroupBundle::Layout::PackedVar:
        default:
            total += 23;  // 位重排19 + loopgroup1 + 跳过2 + 收尾1
            break;
    }
    return total;
}

}
}  // namespace hcomm
