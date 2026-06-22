/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef RA_ADP_VERBS_H
#define RA_ADP_VERBS_H

#include "ra.h"
#include "ra_hdc_rdma.h"
#include "ra_hdc_rdma_verbs.h"
#include "ra_hdc_lite.h"
#include "ra_rs_comm.h"

struct RsOps {
    int (*rdevInit)(struct rdev rdevInfo, unsigned int notifyType, unsigned int *rdevIndex);
    int (*rdevInitWithBackup)(struct rdev rdevInfo, struct rdev backupRdevInfo,
        unsigned int notifyType, unsigned int *rdevIndex);
    int (*rdevGetPortStatus)(unsigned int phyId, unsigned int rdevIndex, enum PortStatus *status);
    int (*rdevDeinit)(unsigned int phyId, unsigned int notifyType, unsigned int rdevIndex);
    int (*qpCreate)(unsigned int phyId, unsigned int rdevIndex, struct RsQpNorm qpNorm,
        struct RsQpResp *qpResp);
    int (*qpCreateWithAttrs)(unsigned int phyId, unsigned int rdevIndex,
        struct RsQpNormWithAttrs *qpNorm, struct RsQpRespWithAttrs *qpResp);
    int (*qpCreateWithCQWithAttrs)(unsigned int phyId, unsigned int rdevIndex,
        unsigned int sendCqn, unsigned int recvCqn,
        struct RsQpNormWithAttrs *qpNorm, struct RsQpRespWithAttrs *qpResp);
    int (*qpDestroy)(unsigned int phyId, unsigned int rdevIndex, unsigned int qpn);
    int (*qpDestroyWithoutCQ)(unsigned int phyId, unsigned int rdevIndex, unsigned int qpn);
    int (*typicalQpModify)(unsigned int phyId, unsigned int rdevIndex, struct TypicalQp localQpInfo,
        struct TypicalQp remoteQpInfo, unsigned int *udpSport);
    int (*typicalCqCreate)(unsigned int phyId, unsigned int rdevIndex, unsigned int cqDepth,
        unsigned int *cqn);
    int (*typicalCqDestroy)(unsigned int phyId, unsigned int rdevIndex, unsigned int cqn);
    int (*getLiteCqAttr)(unsigned int phyId, unsigned int rdevIndex, unsigned int cqn,
        struct rdma_lite_device_cq_attr *deviceCqAttr);
    int (*qpBatchModify)(unsigned int phyId, unsigned int rdevIndex, int status, int qpn[], int qpnNum);
    int (*qpConnectAsync)(unsigned int phyId, unsigned int rdevIndex, unsigned int qpn, int fd);
    int (*getQpStatus)(unsigned int phyId, unsigned int rdevIndex, unsigned int qpn,
        struct RsQpStatusInfo *qpInfo);
    int (*mrReg)(unsigned int phyId, unsigned int rdevIndex, unsigned int qpn, struct RdmaMrRegInfo *mrRegInfo);
    int (*mrDereg)(unsigned int phyId, unsigned int rdevIndex, unsigned int qpn, char *addr);
    int (*registerMr)(unsigned int phyId, unsigned int rdevIndex, struct RdmaMrRegInfo *mrRegInfo,
        void **mrHandle);
    int (*typicalRegisterMr)(unsigned int phyId, unsigned int rdevIndex, struct RdmaMrRegInfo *mrRegInfo,
        void **mrHandle);
    int (*remapMr)(unsigned int phyId, unsigned int rdevIndex, struct MemRemapInfo memList[],
        unsigned int memNum);
    int (*typicalDeregisterMr)(unsigned int phyId, unsigned int devIndex, unsigned long long addr);
    int (*sendWr)(unsigned int phyId, unsigned int rdevIndex, unsigned int qpn, struct SendWr *wr,
        struct SendWrRsp *wrRsp);
    int (*sendWrList)(struct RsWrlistBaseInfo baseInfo, struct WrInfo *wrList,
        unsigned int sendNum, struct SendWrRsp *wrRsp, unsigned int *completeNum);
    int (*getNotifyMrInfo)(unsigned int phyId, unsigned int rdevIndex, struct MrInfoT *info);
    int (*notifyCfgSet)(unsigned int phyId, unsigned long long va, unsigned long long size);
    int (*notifyCfgGet)(unsigned int phyId, unsigned long long *va, unsigned long long *size);
    int (*setHostPid)(unsigned int phyId, pid_t hostPid, const char *pidSign);
    int (*getInterfaceVersion)(unsigned int opcode, unsigned int *version);
    int (*setTsqpDepth)(unsigned int phyId, unsigned int rdevIndex, unsigned int tempDepth, unsigned int *qpNum);
    int (*getTsqpDepth)(unsigned int phyId, unsigned int rdevIndex, unsigned int *tempDepth, unsigned int *qpNum);
    int (*setQpAttrQos)(unsigned int phyId, unsigned int rdevIndex, unsigned int qpn, struct QosAttr *attr);
    int (*setQpAttrTimeout)(unsigned int phyId, unsigned int rdevIndex, unsigned int qpn, unsigned int *timeout);
    int (*setQpAttrRetryCnt)(unsigned int phyId, unsigned int rdevIndex, unsigned int qpn,
        unsigned int *retryCnt);
    int (*getCqeErrInfo)(struct CqeErrInfo *info);
    int (*getLiteSupport)(unsigned int phyId, unsigned int rdevIndex, int *supportLite);
    int (*getLiteRdevCap)(unsigned int phyId, unsigned int rdevIndex, struct LiteRdevCapResp *resp);
    int (*getLiteQpCqAttr)(
        unsigned int phyId, unsigned int rdevIndex, unsigned int qpn, struct LiteQpCqAttrResp *resp);
    int (*getLiteQpAttr)(
        unsigned int phyId, unsigned int rdevIndex, unsigned int qpn, struct LiteQpAttrResp *resp);
    int (*getLiteMemAttr)(
        unsigned int phyId, unsigned int rdevIndex, unsigned int qpn, struct LiteMemAttrResp *resp);
    int (*getLiteConnectedInfo)(
        unsigned int phyId, unsigned int rdevIndex, unsigned int qpn, struct LiteConnectedInfoResp *resp);
    int (*getCqeErrInfoNum)(unsigned int phyId, unsigned int rdevIdx, unsigned int *num);
    int (*getCqeErrInfoList)(unsigned int phyId, unsigned int rdevIdx, struct CqeErrInfo *info,
        unsigned int *num);
    int (*getTlsEnable)(unsigned int phyId, bool *tlsEnable);
    int (*getSecRandom)(int *value);
    int (*getHccnCfg)(unsigned int phyId, enum HccnCfgKey key, char *value, unsigned int *valueLen);
};

extern struct RsOps gRaRsOps;

extern int RaRsQpCreateWithCQWithAttrs(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen);
extern int RaRsTypicalCqCreate(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen);
extern int RaRsTypicalCqDestroy(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen);
extern int RaRsGetLiteCqAttr(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen);
extern int RaRsQpDestroyWithoutCQ(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen);
extern int RaRsGetLiteQpAttr(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen);

#endif // RA_ADP_VERBS_H
