/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "aicpu_task_cache_utils.h"

#include "log.h"

using Hccl::Rt91095StarsSqeType;
using Hccl::Rt91095StarsSqeHeader;
using Hccl::Rt91095StarsUbdmaDBmodeSqe;
using Hccl::Rt91095StarsNotifySqe;
using Hccl::Rt91095StarsMemcpySqe;
using Hccl::UdmaSqeCommon;
using Hccl::UdmaSqeWrite;
using Hccl::UdmaSqeWriteWithNotify;
using Hccl::UdmaSqOpcode;

namespace hcomm {

u64 g_hcclDebugConfig = 0;

HcclResult AicpuTaskCacheUtils::DumpSqeContent(const uint8_t *sqePtr, uint64_t debugConfig)
{
    g_hcclDebugConfig = debugConfig;
    if ((UNLIKELY(debugConfig & HCOMM_PLF_TASK)) || UNLIKELY(HcclCheckLogLevel(HCCL_LOG_DEBUG))) {
        CHK_PTR_NULL(sqePtr);
        Rt91095StarsSqeHeader* sqeHeaderPtr = (Rt91095StarsSqeHeader*)sqePtr;
        const Rt91095StarsSqeType sqeType = static_cast<Rt91095StarsSqeType>(sqeHeaderPtr->type);
        switch(sqeType) {
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_UBDMA: {
                Rt91095StarsUbdmaDBmodeSqe *ubDmaSqe = (Rt91095StarsUbdmaDBmodeSqe *)sqePtr;
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] Rt91095StarsUbdmaDBmodeSqe sqeType[%u]", sqeType);
                CHK_RET(DumpSqeHeader_(ubDmaSqe->header));
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] mode[%u] doorbellNum[%u] res0[%u] res1[%u] res2[%u] kernelCreate[%u], res3[%u]",
                    ubDmaSqe->mode, ubDmaSqe->doorbellNum, ubDmaSqe->res0, ubDmaSqe->res1, ubDmaSqe->res2, ubDmaSqe->kernelCredit, ubDmaSqe->res3);
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] sqeLength[%u] jettyId1[%u] res4[%u] funcId1[%u] piValue1[%u] res5[%u] dieId1[%u]",
                    ubDmaSqe->sqeLength, ubDmaSqe->jettyId1, ubDmaSqe->res4, ubDmaSqe->funcId1, ubDmaSqe->piValue1, ubDmaSqe->res5, ubDmaSqe->dieId1);
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] jettyId2[%u] res6[%u] funcId2[%u] piValue2[%u] res7[%u] dieId2[%u] res8[0][%u]",
                    ubDmaSqe->jettyId2, ubDmaSqe->res6, ubDmaSqe->funcId2, ubDmaSqe->piValue2, ubDmaSqe->res7, ubDmaSqe->dieId2, ubDmaSqe->res8[0]);
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] res8[1][%u] res8[2][%u] res8[3][%u] res8[4][%u] res8[5][%u] res8[6][%u] res8[7][%u]",
                    ubDmaSqe->res8[1], ubDmaSqe->res8[2], ubDmaSqe->res8[3], ubDmaSqe->res8[4], ubDmaSqe->res8[5], ubDmaSqe->res8[6], ubDmaSqe->res8[7]);
                break;
            }
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_RECORD:
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_WAIT: {
                Rt91095StarsNotifySqe *notifySqe = (Rt91095StarsNotifySqe *)sqePtr;
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] Rt91095StarsNotifySqe sqeType[%u]", sqeType);
                CHK_RET(DumpSqeHeader_(notifySqe->header));
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] notifyId[%u] res2[%u] cntFlag[%u] clrFlag[%u] subType[%u] kernelCredit[%u] res4[%u]",
                    notifySqe->notifyId, notifySqe->res2, notifySqe->cntFlag, notifySqe->clrFlag, notifySqe->subType, notifySqe->kernelCredit, notifySqe->res4);
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] sqeLength[%u] cntValue[%u] waitModeBit[%u] recordModeBit[%u] bitmap[%u] res5[%u] timeout[%u] exeResult[%u]",
                    notifySqe->sqeLength, notifySqe->cntValue, notifySqe->waitModeBit, notifySqe->recordModeBit, notifySqe->bitmap, notifySqe->res5, notifySqe->timeout, notifySqe->exeResult);
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] res7[0][%u] res7[1][%u] res7[2][%u] res7[3][%u] res7[4][%u] res7[5][%u] res7[6][%u] res7[7][%u]",
                    notifySqe->res7[0], notifySqe->res7[1], notifySqe->res7[2], notifySqe->res7[3],
                    notifySqe->res7[4], notifySqe->res7[5], notifySqe->res7[6], notifySqe->res7[7]);
                break;
            }
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_SDMA: {
                Rt91095StarsMemcpySqe *sdmaSqe = (Rt91095StarsMemcpySqe *)sqePtr;
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] Rt91095StarsMemcpySqe sqeType[%u]", sqeType);
                CHK_RET(DumpSqeHeader_(sdmaSqe->header));
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] res1[%u] res2[%u] kernelCredit[%u] res3[%u]",
                    sdmaSqe->res1, sdmaSqe->res2, sdmaSqe->kernelCredit, sdmaSqe->res3);
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] opcode[%u] sssv[%u] dssv[%u] sns[%u] dns[%u] sro[%u] dro[%u] stride[%u] ie2[%u] compEn[%u] res4[%u]",
                    sdmaSqe->opcode, sdmaSqe->sssv, sdmaSqe->dssv, sdmaSqe->sns, sdmaSqe->dns,
                    sdmaSqe->sro, sdmaSqe->dro, sdmaSqe->stride, sdmaSqe->ie2, sdmaSqe->compEn, sdmaSqe->res4);
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeContent] sqeId[%u] mapamPartId[%u] mpamns[%u] pmg[%u] qos[%u] d2dOffsetFlag[%u] srcStreamId[%u] srcSubStreamId[%u]",
                    sdmaSqe->sqeId, sdmaSqe->mapamPartId, sdmaSqe->mpamns, sdmaSqe->pmg, sdmaSqe->qos, sdmaSqe->d2dOffsetFlag, sdmaSqe->srcStreamId, sdmaSqe->srcSubStreamId);
                break;
            }
            default: {
                HCCL_WARNING("[AicpuTaskCacheUtils][DumpSqeContent] sqeType[%u] is unsupported", sqeType);
                break;
            }
        }
    }

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheUtils::DumpWqeContent(const uint8_t *wqePtr, uint64_t debugConfig)
{
    // AR5 打印task (UdmaSqeRead or UdmaSqeWrite or UdmaSqeWriteWithNotify)
    // 参考AicpuTaskCacheEntry::UpdateWqeAddrRefreshInfo_, 根据wqeCode解析WQE内容
    // 注意: UdmaSqOpcode::UDMA_OPC_READ/UDMA_OPC_WRITE均使用UdmaSqeWrite

    g_hcclDebugConfig = debugConfig;
    if ((UNLIKELY(debugConfig & HCOMM_PLF_TASK)) || UNLIKELY(HcclCheckLogLevel(HCCL_LOG_DEBUG))) {
        CHK_PTR_NULL(wqePtr);
        UdmaSqeCommon* wqeCommonPtr = (UdmaSqeCommon*)(wqePtr);
        const uint8_t wqeCode = static_cast<uint8_t>(wqeCommonPtr->opcode);
        switch (wqeCode) {
            case UdmaSqOpcode::UDMA_OPC_READ:
            case UdmaSqOpcode::UDMA_OPC_WRITE: {
                UdmaSqeWrite *udmaSqeWrite = (UdmaSqeWrite *)wqePtr;
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpWqeContent] udmaSqe[%s] wqeType[%u]",
                    ((wqeCode == UdmaSqOpcode::UDMA_OPC_READ) ? "Read" : "Write"), wqeCode);
                CHK_RET(DumpWqeHeader_(udmaSqeWrite->comm));
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpWqeContent] %s",
                    udmaSqeWrite->u.sge.Desc().c_str());
                break;
            }
            case UdmaSqOpcode::UDMA_OPC_WRITE_WITH_IMM: {
                UdmaSqeWriteWithNotify *udmaSqeWriteWithNotify = (UdmaSqeWriteWithNotify *)wqePtr;
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpWqeContent] UdmaSqeWriteWithNotify "
                    "wqeType[%u]", wqeCode);
                CHK_RET(DumpWqeHeader_(udmaSqeWriteWithNotify->comm));
                HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpWqeContent] %s, %s", udmaSqeWriteWithNotify->notify.Desc().c_str(), udmaSqeWriteWithNotify->localU.sge.Desc().c_str());
                break;
            }
            default: {
                HCCL_WARNING("[AicpuTaskCacheUtils][DumpWqeContent] wqeCode[%u] is unsupported", wqeCode);
                break;
            }
        }
    }

    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheUtils::DumpSqeHeader_(const Rt91095StarsSqeHeader &sqeHeader)
{
    HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeHeader_] SQE header: type[%u] lock[%u] unlock[%u] ie[%u] preP[%u] postP [%u] wrCqe[%u]",
        sqeHeader.type, sqeHeader.lock, sqeHeader.unlock, sqeHeader.ie, sqeHeader.preP, sqeHeader.postP, sqeHeader.wrCqe);
    HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpSqeHeader_] SQE header: ptrMode[%u] rttMode[%u] headUpdate[%u] reserved[%u] numBlocks[%u] rtStreamId[%u] taskId[%u]",
        sqeHeader.ptrMode, sqeHeader.rttMode, sqeHeader.headUpdate, sqeHeader.reserved, sqeHeader.numBlocks, sqeHeader.rtStreamId, sqeHeader.taskId);
    return HCCL_SUCCESS;
}

HcclResult AicpuTaskCacheUtils::DumpWqeHeader_(const UdmaSqeCommon &wqeHeader)
{
    HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpWqeHeader_] WQE header: sqeBbIdx[%u] placeOdr[%u] compOrder[%u] fence[%u] se[%u] cqe[%u] inlineEn[%u] udfFlag[%u]",
        wqeHeader.sqeBbIdx, wqeHeader.placeOdr, wqeHeader.compOrder, wqeHeader.fence, wqeHeader.se, wqeHeader.cqe, wqeHeader.inlineEn, wqeHeader.udfFlag);
    HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpWqeHeader_] WQE header: rsv[%u] tokenEn[%u] rmtJettyType[%u] owner[%u] targetHint[%u] opcode[%u] rsv1[%u] inlineMsgLen[%u]",
        wqeHeader.rsv, wqeHeader.tokenEn, wqeHeader.rmtJettyType, wqeHeader.owner, wqeHeader.targetHint, wqeHeader.opcode, wqeHeader.rsv1, wqeHeader.inlineMsgLen);
    HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpWqeHeader_] WQE header: tpn[%u] sgeNum[%u] rmtObjId[%u] rsv2[%u] rmtEid[0][%u] rmtEid[1][%u] rmtEid[2][%u] rmtEid[3][%u]",
        wqeHeader.tpn, wqeHeader.sgeNum, wqeHeader.rmtObjId, wqeHeader.rsv2, wqeHeader.rmtEid[0], wqeHeader.rmtEid[1], wqeHeader.rmtEid[2], wqeHeader.rmtEid[3]);
    HCOMM_PLF_CONFIG_DEBUG(HCOMM_PLF_TASK, "[AicpuTaskCacheUtils][DumpWqeHeader_] WQE header: rmtTokenValue rsv3[%u] rmtAddrLow[%u] rmtAddrHigh[%u]",
        wqeHeader.inlinedata.rsv3, wqeHeader.rmtAddrLow, wqeHeader.rmtAddrHigh);
    return HCCL_SUCCESS;
}

} // namespace hcomm

