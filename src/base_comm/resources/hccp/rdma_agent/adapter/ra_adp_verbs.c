/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#define _GNU_SOURCE
#include <stdlib.h>
#include <errno.h>
#include <sys/prctl.h>
#include "securec.h"
#include "user_log.h"
#include "dl_hal_function.h"
#include "ra_comm.h"
#include "ra_hdc.h"
#include "ra_hdc_async.h"
#include "ra_hdc_lite.h"
#include "ra_hdc_rdma_notify.h"
#include "ra_hdc_rdma.h"
#include "ra_hdc_rdma_verbs.h"
#include "ra_hdc_socket.h"
#include "ra_hdc_ping.h"
#include "ra_rs_comm.h"
#include "ra_hdc_tlv.h"
#include "ra_rs_err.h"
#include "rs.h"
#include "rs_ping.h"
#ifdef CONFIG_TLV
#include "ra_adp_tlv.h"
#endif
#include "ra_adp_ping.h"
#include "ra_adp_socket.h"
#include "ra_hdc_ctx.h"
#include "ra_hdc_async_ctx.h"
#include "ra_adp_ctx.h"
#include "ra_adp_async.h"
#include "ra_adp.h"

int RaRsQpCreateWithCQWithAttrs(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen)
{
    union OpQpCreateWithCQWithAttrsData *createData = NULL;
    struct RsQpNormWithAttrs qpNorm = { 0 };
    struct RsQpRespWithAttrs qpResp = { 0 };

    HCCP_CHECK_PARAM_LEN_RET_HOST(sizeof(union OpQpCreateWithCQWithAttrsData), sizeof(struct MsgHead), rcvBufLen,
        opResult);

    createData = (union OpQpCreateWithCQWithAttrsData *)(inBuf + sizeof(struct MsgHead));

    qpNorm.isExp = 1;
    qpNorm.isExt = 1;
    qpNorm.extAttrs = createData->txData.extAttrs;

    *opResult = gRaRsOps.qpCreateWithCQWithAttrs(createData->txData.phyId, createData->txData.rdevIndex,
        createData->txData.sendCqn, createData->txData.recvCqn, &qpNorm, &qpResp);
    if (*opResult != 0) {
        hccp_err("qp create with cq with attrs failed ret[%d].", *opResult);
        return 0;
    }

    createData = (union OpQpCreateWithCQWithAttrsData *)(outBuf + sizeof(struct MsgHead));
    createData->rxData.qpn = qpResp.qpn;
    createData->rxData.psn = qpResp.psn;
    createData->rxData.gidIdx = qpResp.gidIdx;

    return 0;
}

int RaRsTypicalCqCreate(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen)
{
    union OpTypicalCqCreateData *createData = (union OpTypicalCqCreateData *)(inBuf +
        sizeof(struct MsgHead));
    unsigned int cqn = 0;

    HCCP_CHECK_PARAM_LEN_RET_HOST(sizeof(union OpTypicalCqCreateData), sizeof(struct MsgHead), rcvBufLen,
        opResult);

    *opResult = gRaRsOps.typicalCqCreate(createData->txData.phyId, createData->txData.rdevIndex,
        createData->txData.cqDepth, &cqn);
    if (*opResult != 0) {
        hccp_err("typical cq create failed ret[%d].", *opResult);
        return 0;
    }

    createData = (union OpTypicalCqCreateData *)(outBuf + sizeof(struct MsgHead));
    createData->rxData.cqn = cqn;

    return 0;
}

int RaRsTypicalCqDestroy(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen)
{
    union OpTypicalCqDestroyData *destroyData = (union OpTypicalCqDestroyData *)(inBuf +
        sizeof(struct MsgHead));

    HCCP_CHECK_PARAM_LEN_RET_HOST(sizeof(union OpTypicalCqDestroyData), sizeof(struct MsgHead), rcvBufLen,
        opResult);

    *opResult = gRaRsOps.typicalCqDestroy(destroyData->txData.phyId, destroyData->txData.rdevIndex,
        destroyData->txData.cqn);
    if (*opResult != 0) {
        hccp_err("typical cq destroy failed ret[%d].", *opResult);
        return 0;
    }

    return 0;
}

int RaRsGetLiteCqAttr(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen)
{
    union OpGetLiteCqAttrData *getLiteCqAttrData =
        (union OpGetLiteCqAttrData *)(inBuf + sizeof(struct MsgHead));
    unsigned int cqn = getLiteCqAttrData->txData.cqn;
    struct rdma_lite_device_cq_attr deviceCqAttr = {0};

    HCCP_CHECK_PARAM_LEN_RET_HOST(
        sizeof(union OpGetLiteCqAttrData), sizeof(struct MsgHead), rcvBufLen, opResult);

    *opResult = gRaRsOps.getLiteCqAttr(getLiteCqAttrData->txData.phyId,
        getLiteCqAttrData->txData.rdevIndex, cqn, &deviceCqAttr);
    if (*opResult != 0) {
        hccp_err("get lite cq attr failed ret[%d], cqn[%u].", *opResult, cqn);
        return 0;
    }

    getLiteCqAttrData = (union OpGetLiteCqAttrData *)(outBuf + sizeof(struct MsgHead));
    getLiteCqAttrData->rxData.deviceCqAttr = deviceCqAttr;

    return 0;
}

int RaRsQpDestroyWithoutCQ(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen)
{
    union OpQpDestroyData *qpDestroyData = (union OpQpDestroyData *)(inBuf + sizeof(struct MsgHead));

    HCCP_CHECK_PARAM_LEN_RET_HOST(sizeof(union OpQpDestroyData), sizeof(struct MsgHead), rcvBufLen, opResult);

    *opResult = gRaRsOps.qpDestroyWithoutCQ(qpDestroyData->txData.phyId, qpDestroyData->txData.rdevIndex,
        qpDestroyData->txData.qpn);
    if (*opResult != 0) {
        hccp_err("qp destroy without cq failed ret[%d].", *opResult);
    }

    return 0;
}

int RaRsGetLiteQpAttr(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen)
{
    union OpLiteQpAttrData *liteQpAttrData =
        (union OpLiteQpAttrData *)(inBuf + sizeof(struct MsgHead));
    union OpLiteQpAttrData *liteQpAttrOut =
        (union OpLiteQpAttrData *)(outBuf + sizeof(struct MsgHead));

    HCCP_CHECK_PARAM_LEN_RET_HOST(
        sizeof(union OpLiteQpAttrData), sizeof(struct MsgHead), rcvBufLen, opResult);

    *opResult = gRaRsOps.getLiteQpAttr(liteQpAttrData->txData.phyId,
        liteQpAttrData->txData.rdevIndex,
        liteQpAttrData->txData.qpn,
        (void *)&liteQpAttrOut->rxData.resp);
    if (*opResult != 0) {
        hccp_err("get_lite_qp_attr failed ret[%d].", *opResult);
    }

    return 0;
}
