/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS FILE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root directory of the software repository for the full text of the License.
 */

#include <errno.h>
#include <stdlib.h>
#include <stdint.h>
#include <time.h>
#include "securec.h"
#include "user_log.h"
#include "ra_comm.h"
#include "ra_hdc.h"
#include "ra_rs_comm.h"
#include "ra_rs_err.h"
#include "ra_adp.h"
#include "ra_adp_create_channels.h"
#include "ra_adp_socket.h"   /* gSocketOps: device 侧 rs socket 原语 */
#include "ra_adp_ctx.h"      /* gRaRsCtxOps: device 侧 tp/jetty 原语(getTpInfoList/getTpAttr/ctxQpCreate/ctxQpImport...) */
#include "ra_ctx.h"          /* struct RaCtxHandle(devIndex) */
#include "hccp_tp.h"         /* GetTpCfg / TransportModeT(CONN_RM) */
#include "hccp_ctx.h"        /* HccpTpInfo */
#include <sys/socket.h>      /* AF_INET / AF_INET6 */
#include <netinet/in.h>
#include <unistd.h>          /* usleep */

#define RA_CC_TASK_MAGIC   0x52434354U   /* "RCCT" */
#define RA_CC_TASK_VERSION 1U

extern struct RsSocketOps gSocketOps;   /* 定义于 ra_adp_socket.c, 同 ra_adp 库 */
extern struct RsCtxOps gRaRsCtxOps;     /* 定义于 ra_adp_ctx.c, 同 ra_adp 库: tp/jetty 原语 */

/* 单条链的运行时状态机节点(对齐设计文档 Q3 状态序列)。 */
enum RaCcState {
    RA_CC_S_SOCK_INIT = 0,
    RA_CC_S_WLIST,
    RA_CC_S_LISTEN,
    RA_CC_S_CONNECT,
    RA_CC_S_TAG_SYNC,
    RA_CC_S_TP_INFO,
    RA_CC_S_TP_ATTR,
    RA_CC_S_JETTY_CREATE,
    RA_CC_S_HANDSHAKE,
    RA_CC_S_JETTY_IMPORT,
    RA_CC_S_EXCHANGE,
    RA_CC_S_DONE,
    RA_CC_S_FAILED,
};

struct RaCcChan {
    enum RaCcState state;
    unsigned int idx;
    unsigned int remoteRank;
    unsigned int role;
    unsigned int protocol;
    unsigned int listenPort;
    unsigned int isNewChannel;
    unsigned int retStatus;     /* 回填: 0=READY */
    unsigned int failedReason;
    /* socket 真实原语所需(realMode=1 时用) */
    unsigned int phyId;
    unsigned long long ctxHandle;   /* host endpoint ctx 句柄(device VA), deref RaCtxHandle 取 devIndex */
    unsigned int realMode;
    /* tp/jetty 阶段所需(realMode=1 时用) */
    unsigned int tpProtocol;        /* TpProtocol: 0=CTP,1=TP,2=UBOE */
    unsigned long long tpHandle;    /* getTpInfoList 返回 */
    unsigned int needSetTpAttr;     /* 是否 SetTpAttr 写回 SL */
    uint16_t slBitmap;              /* getTpAttr 返回, CreateJetty 用 */
    uint8_t sl;
    /* per-endpoint jetty 资源句柄(host 预分配, 共享) + jetty create 输出 */
    unsigned long long jfcHandle;
    unsigned long long tokenIdHandle;
    unsigned int tokenValue;
    unsigned int jettyId;           /* ctxQpCreate 返回, 握手交换 */
    unsigned long long sqBuffVa;    /* ctxQpCreate 返回 */
    unsigned int ubAttrSqDepth;     /* UB 队列深度 */
    unsigned int qos;               /* jetty priority */
    /* jetty 握手/import(realMode=1 时用) */
    struct QpKey localKey;          /* ctxQpCreate 返回, 握手发对端 */
    struct QpKey remoteKey;         /* 握手收对端, ctxQpImport 用 */
    unsigned int remoteTokenValue;  /* 握手收对端 token */
    unsigned int remJettyId;        /* ctxQpImport 返回 */
    unsigned int family;        /* AF_INET / AF_INET6 */
    unsigned int localAddrType;
    unsigned int localIpv4Addr;
    unsigned int remoteIpv4Addr;
    const uint8_t *socketTag;   /* 指向 desc->socketTag(device VA, handler 期内有效) */
    unsigned int linkTimeoutSec;
    int fd;                     /* getSockets 返回的连接 fd */
    /* exchange 阶段所需(realMode=1 时用) */
    const uint8_t *localExchangeInfo;   /* 指向 desc->localExchangeInfoOffset 处(device VA) */
    uint32_t localExchangeInfoLen;
    uint8_t *remoteExchangeInfo;        /* device 侧 calloc, 收对端 exchangeInfo */
    uint32_t remoteExchangeInfoLen;
};

/* ---- 各阶段桩: 后续 tick 替换为 device 原语直调(RsSocketListenStart / RsSocketBatchConnect /
 * RsGetSockets / RsSocketSend / RsSocketRecv / TpManager.GetTpInfo / urma_create_jetty /
 * urma_import_jetty), 不再经 host HDC 往返。当前仅推进状态 + 日志, 保证可编译可联调通路。 ---- */
static int RaCcPhaseSocketInit(struct RaCcChan *c)
{
    /* TODO: rs_socket_get_or_init(devPhyId, proto, locAddr) + RsSocketWhiteListAdd */
    hccp_dbg("[create_channels_task] chan[%u] rank[%u] SOCK_INIT", c->idx, c->remoteRank);
    c->state = RA_CC_S_WLIST;
    return 0;
}

static int RaCcPhaseListen(struct RaCcChan *c)
{
    /* realMode=1 且 SERVER: 真实 RsSocketListenStart; 其余 no-op。 */
    if (c->realMode && c->role == 1) {
        struct SocketListenInfo conn = {0};
        conn.phyId = c->phyId;
        conn.family = (int)c->family;
        conn.localIp.addr.s_addr = c->localIpv4Addr;   /* IPv4; IPv6 路径 TODO */
        conn.port = c->listenPort;
        int ret = gSocketOps.socketListenStart(&conn, 1);
        if (ret != 0 && ret != -EEXIST) {
            hccp_err("[create_channels_task] chan[%u] listenStart failed ret[%d] port[%u]", c->idx, ret,
                c->listenPort);
            return ret;
        }
    }
    c->state = RA_CC_S_CONNECT;
    return 0;
}

static int RaCcPhaseConnect(struct RaCcChan *c)
{
    /* realMode=1 且 CLIENT: 真实 RsSocketBatchConnect; SERVER: no-op(accept 在后续)。 */
    if (c->realMode && c->role == 0) {
        struct SocketConnectInfo conn = {0};
        conn.phyId = c->phyId;
        conn.family = (int)c->family;
        conn.localIp.addr.s_addr = c->localIpv4Addr;
        conn.remoteIp.addr.s_addr = c->remoteIpv4Addr;
        conn.port = c->listenPort;
        if (c->socketTag != NULL) {
            (void)strncpy_s(conn.tag, SOCK_CONN_TAG_SIZE, (const char *)c->socketTag, SOCK_CONN_TAG_SIZE - 1);
        }
        int ret = gSocketOps.socketBatchConnect(&conn, 1);
        if (ret != 0) {
            hccp_err("[create_channels_task] chan[%u] batchConnect failed ret[%d] port[%u]", c->idx, ret,
                c->listenPort);
            return ret;
        }
    }
    c->state = RA_CC_S_TAG_SYNC;
    return 0;
}

static int RaCcPhaseTagSync(struct RaCcChan *c)
{
    /* realMode=1: RsGetSockets 按 tag 匹配已 accept/connected 的 fd。非阻塞: 单次查询, 未就绪返回
     * -EAGAIN(由 driver 跨 channel 轮询重试, 实现 connect/tag-wait 阶段并发, 对齐设计 Q3 事件循环)。 */
    if (c->realMode) {
        struct SocketFdData fdData = {0};
        fdData.phyId = c->phyId;
        fdData.family = (int)c->family;
        fdData.localIp.addr.s_addr = c->localIpv4Addr;
        fdData.remoteIp.addr.s_addr = c->remoteIpv4Addr;
        if (c->socketTag != NULL) {
            (void)strncpy_s(fdData.tag, SOCK_CONN_TAG_SIZE, (const char *)c->socketTag, SOCK_CONN_TAG_SIZE - 1);
        }
        int ret = gSocketOps.getSockets(c->role, &fdData, 1);
        if (ret != 0 || fdData.fd < 0) {
            return -EAGAIN;   /* 未就绪, driver 下轮重试 */
        }
        c->fd = fdData.fd;
    }
    c->state = RA_CC_S_TP_INFO;
    return 0;
}

static int RaCcPhaseTpInfo(struct RaCcChan *c)
{
    /* realMode tp/jetty 实现路线图(上机迭代, 直调 gRaRsCtxOps, 不经 host HDC):
     *   1) getEidByIp  2) GetTpCfg  3) getTpInfoList → tpHandle  (本步实现 1, 2/3 后续填)
     * 前置: devIndex 由 deref ctxHandle->devIndex 取得(host endpoint 已 ctxInit)。 */
    if (c->realMode && c->ctxHandle != 0) {
        struct RaCtxHandle *ctx = (struct RaCtxHandle *)(uintptr_t)c->ctxHandle;
        struct RaRsDevInfo devInfo = {0};
        RaRsSetDevInfo(&devInfo, c->phyId, ctx->devIndex);
        struct IpInfo ip[2] = {0};
        ip[0].family = (int)c->family;
        ip[0].ip.addr.s_addr = c->localIpv4Addr;
        ip[1].family = (int)c->family;
        ip[1].ip.addr.s_addr = c->remoteIpv4Addr;
        union HccpEid eid[2] = {0};
        unsigned int num = 2;   /* in: 查 local+remote 两条; out: 实际返回数 */
        int ret = gRaRsCtxOps.getEidByIp(&devInfo, ip, eid, &num);
        if (ret != 0) {
            hccp_err("[create_channels_task] chan[%u] getEidByIp failed ret[%d]", c->idx, ret);
            return ret;
        }
        /* getTpInfoList: transMode=CONN_RM(UB 当前只用 RM Jetty), flag 按 tpProtocol 置位, EID 来自上一步。
         * 构造范式对齐 orion_adapter_hccp.cc:2242-2249。 */
        struct GetTpCfg cfg = {0};
        if (c->tpProtocol == 0) {        /* CTP */
            cfg.flag.bs.ctp = 1;
        } else if (c->tpProtocol == 1) { /* TP */
            cfg.flag.bs.rtp = 1;
        } else {                         /* UBOE */
            cfg.flag.bs.uboe = 1;
        }
        cfg.transMode = CONN_RM;
        cfg.localEid = (num >= 1) ? eid[0] : eid[0];
        cfg.peerEid = (num >= 2) ? eid[1] : eid[1];
        struct HccpTpInfo infoList[1] = {0};
        unsigned int tpNum = 1;   /* TP_HANDLE_REQUEST_NUM */
        ret = gRaRsCtxOps.getTpInfoList(&devInfo, &cfg, infoList, &tpNum);
        if (ret != 0) {
            hccp_err("[create_channels_task] chan[%u] getTpInfoList failed ret[%d]", c->idx, ret);
            return ret;
        }
        c->tpHandle = infoList[0].tpHandle;
    }
    c->state = RA_CC_S_TP_ATTR;
    return 0;
}

static int RaCcPhaseTpAttr(struct RaCcChan *c)
{
    /* realMode: getTpAttr 取 slBitmap/sl(供 CreateJetty), 按 needSetTpAttr 决定 setTpAttr 写回。
     * attrBitmap = (1<<17 slAvailable)|(1<<10 sl); UBOE 加 (1<<8 dscp)|(1<<18 dscpConfigMode)。
     * 对齐 TpQosBuildBootstrapAttrBitmap(tp_qos.cc:289)。 */
    if (c->realMode && c->ctxHandle != 0 && c->tpHandle != 0) {
        struct RaCtxHandle *ctx = (struct RaCtxHandle *)(uintptr_t)c->ctxHandle;
        struct RaRsDevInfo devInfo = {0};
        RaRsSetDevInfo(&devInfo, c->phyId, ctx->devIndex);
        uint32_t attrBitmap = (1U << 17U) | (1U << 10U);   /* slAvailable | sl */
        if (c->tpProtocol == 2U) {                          /* UBOE */
            attrBitmap |= (1U << 8U) | (1U << 18U);         /* dscp | dscpConfigMode */
        }
        struct TpAttr attr = {0};
        int ret = gRaRsCtxOps.getTpAttr(&devInfo, &attrBitmap, c->tpHandle, &attr);
        if (ret != 0) {
            hccp_err("[create_channels_task] chan[%u] getTpAttr failed ret[%d] tpHandle[%llu]", c->idx, ret,
                (unsigned long long)c->tpHandle);
            return ret;
        }
        c->slBitmap = attr.slBitmap;
        c->sl = attr.sl;
        if (c->needSetTpAttr) {
            ret = gRaRsCtxOps.setTpAttr(&devInfo, attrBitmap, c->tpHandle, &attr);
            if (ret != 0) {
                hccp_err("[create_channels_task] chan[%u] setTpAttr failed ret[%d]", c->idx, ret);
                return ret;
            }
        }
    }
    c->state = RA_CC_S_JETTY_CREATE;
    return 0;
}

static int RaCcPhaseJettyCreate(struct RaCcChan *c)
{
    /* realMode jetty 创建(UB jetty = ctx QP create, 建链最慢 ~tens ms 段)。
     * host 提供 jfc/tokenId 句柄, device deref RaCqHandle/RaTokenIdHandle.addr 取 index(对齐
     * RaCtxPrepareQpCreate), 构造 CtxQpAttr(镜像 hcomm_adapter_hccp.cc HccpUbCreateJetty)后 ctxQpCreate。
     * jfcHandle==0 表示 host 未提供, 跳过(桩)。 */
    if (c->realMode && c->ctxHandle != 0 && c->jfcHandle != 0) {
        struct RaCtxHandle *ctx = (struct RaCtxHandle *)(uintptr_t)c->ctxHandle;
        struct RaRsDevInfo devInfo = {0};
        RaRsSetDevInfo(&devInfo, c->phyId, ctx->devIndex);
        struct RaCqHandle *cq = (struct RaCqHandle *)(uintptr_t)c->jfcHandle;
        struct CtxQpAttr qpAttr = {0};
        qpAttr.scqIndex = cq->addr;
        qpAttr.rcqIndex = cq->addr;
        qpAttr.srqIndex = 0;
        qpAttr.sqDepth = c->ubAttrSqDepth;
        qpAttr.rqDepth = 0;
        qpAttr.transportMode = CONN_RM;
        qpAttr.ub.mode = JETTY_MODE_USER_CTL_NORMAL;  /* aicpu 路径 HOST_OPBASE/DEV_USED 均映射此值(HRT_JETTY_MODE_MAP) */
        qpAttr.ub.jettyId = 0;                       /* 申请新 jetty */
        qpAttr.ub.tokenValue = c->tokenValue;
        if (c->tokenIdHandle != 0) {
            struct RaTokenIdHandle *tok = (struct RaTokenIdHandle *)(uintptr_t)c->tokenIdHandle;
            qpAttr.ub.tokenIdAddr = tok->addr;
        }
        qpAttr.ub.priority = (uint8_t)(c->qos & 0xFU);
        qpAttr.ub.rnrRetry = 7;                       /* RNR_RETRY */
        qpAttr.ub.flag.bs.shareJfr = 1;
        qpAttr.ub.jfsFlag.bs.errorSuspend = 1;
        qpAttr.ub.errTimeout = 0;
        /* DEV_USED 模式: 自定义 SQ(对齐 HccpUbCreateJetty DEV_USED 分支) */
        qpAttr.ub.extMode.cstmFlag.bs.sqCstm = 1;
        qpAttr.ub.extMode.sq.buffSize = c->ubAttrSqDepth * 64U * 4U;  /* sqDepth * UB_SQ_WQEBB_SIZE(64) * WQE_NUM_PER_SQE(4) */
        qpAttr.ub.extMode.sq.buffVa = 0;              /* device 侧分配, host 传 0 */
        qpAttr.ub.extMode.sqebbNum = c->ubAttrSqDepth;
        struct QpCreateInfo qpInfo = {0};
        int ret = gRaRsCtxOps.ctxQpCreate(&devInfo, &qpAttr, &qpInfo);
        if (ret != 0) {
            hccp_err("[create_channels_task] chan[%u] ctxQpCreate failed ret[%d]", c->idx, ret);
            return ret;
        }
        c->jettyId = qpInfo.ub.id;
        c->sqBuffVa = qpInfo.ub.sqBuffVa;
        c->localKey = qpInfo.key;
    }
    c->state = RA_CC_S_HANDSHAKE;
    return 0;
}

/* jetty 握手报文: 交换本地 QpKey + tokenValue(供对端 import)。 */
struct RaCcHandshakeMsg {
    struct QpKey key;
    uint32_t tokenValue;
};

static int RaCcPhaseHandshake(struct RaCcChan *c)
{
    /* realMode: 经 c->fd 用 gSocketOps.socketSend/socketRecv 交换 localKey+tokenValue,
     *           SERVER 先 recv 再 send / CLIENT 先 send 再 recv 防死锁。 */
    if (c->realMode && c->fd >= 0) {
        struct RaCcHandshakeMsg localMsg = {0};
        localMsg.key = c->localKey;
        localMsg.tokenValue = c->tokenValue;
        struct RaCcHandshakeMsg remoteMsg = {0};
        int ret;
        if (c->role == 1) {  /* SERVER: recv-then-send */
            ret = gSocketOps.socketRecv(c->fd, &remoteMsg, sizeof(remoteMsg));
            if (ret != 0) { return ret; }
            ret = gSocketOps.socketSend(c->fd, &localMsg, sizeof(localMsg));
            if (ret != 0) { return ret; }
        } else {             /* CLIENT: send-then-recv */
            ret = gSocketOps.socketSend(c->fd, &localMsg, sizeof(localMsg));
            if (ret != 0) { return ret; }
            ret = gSocketOps.socketRecv(c->fd, &remoteMsg, sizeof(remoteMsg));
            if (ret != 0) { return ret; }
        }
        c->remoteKey = remoteMsg.key;
        c->remoteTokenValue = remoteMsg.tokenValue;
    }
    c->state = RA_CC_S_JETTY_IMPORT;
    return 0;
}

static int RaCcPhaseJettyImport(struct RaCcChan *c)
{
    /* realMode: gRaRsCtxOps.ctxQpImport(&devInfo, &RsJettyImportAttr{key=remoteKey,
     *           attr{mode=NORMAL, tokenValue=remoteToken, policy=RR, type=JETTY, tpType=tpProtocol}},
     *           &RsJettyImportInfo) → importInfo.remJettyId。依赖 HANDSHAKE 收到的 remote key/token。 */
    if (c->realMode && c->ctxHandle != 0 && c->remoteKey.size != 0) {
        struct RaCtxHandle *ctx = (struct RaCtxHandle *)(uintptr_t)c->ctxHandle;
        struct RaRsDevInfo devInfo = {0};
        RaRsSetDevInfo(&devInfo, c->phyId, ctx->devIndex);
        struct RsJettyImportAttr importAttr = {0};
        importAttr.key = c->remoteKey;
        importAttr.attr.mode = JETTY_IMPORT_MODE_NORMAL;
        importAttr.attr.tokenValue = c->remoteTokenValue;
        importAttr.attr.policy = JETTY_GRP_POLICY_RR;
        importAttr.attr.type = TARGET_TYPE_JETTY;
        importAttr.attr.tpType = c->tpProtocol;
        struct RsJettyImportInfo importInfo = {0};
        int ret = gRaRsCtxOps.ctxQpImport(&devInfo, &importAttr, &importInfo);
        if (ret != 0) {
            hccp_err("[create_channels_task] chan[%u] ctxQpImport failed ret[%d]", c->idx, ret);
            return ret;
        }
        c->remJettyId = importInfo.remJettyId;
    }
    c->state = RA_CC_S_EXCHANGE;
    return 0;
}

static int RaCcPhaseExchange(struct RaCcChan *c)
{
    /* realMode: 经 c->fd 用 gSocketOps.socketSend/socketRecv 做 4 barrier(infoLen A/B + data C/D),
     *           SERVER 先 recv 再 send / CLIENT 先 send 再 recv 防死锁; 收 remoteExchangeInfo。 */
    if (c->realMode && c->fd >= 0 && c->localExchangeInfo != NULL && c->remoteExchangeInfo != NULL) {
        uint32_t localLen = c->localExchangeInfoLen;
        uint32_t remoteLen = 0;
        int ret;
        if (c->role == 1) {  /* SERVER: recv-then-send */
            ret = gSocketOps.socketRecv(c->fd, &remoteLen, sizeof(remoteLen));
            if (ret != 0) { return ret; }
            if (remoteLen > localLen) { hccp_err("[create_channels_task] chan[%u] remoteInfoLen[%u] > local[%u]",
                c->idx, remoteLen, localLen); return -EINVAL; }
            ret = gSocketOps.socketSend(c->fd, &localLen, sizeof(localLen));
            if (ret != 0) { return ret; }
            ret = gSocketOps.socketRecv(c->fd, c->remoteExchangeInfo, remoteLen);
            if (ret != 0) { return ret; }
            ret = gSocketOps.socketSend(c->fd, c->localExchangeInfo, localLen);
            if (ret != 0) { return ret; }
        } else {             /* CLIENT: send-then-recv */
            ret = gSocketOps.socketSend(c->fd, &localLen, sizeof(localLen));
            if (ret != 0) { return ret; }
            ret = gSocketOps.socketRecv(c->fd, &remoteLen, sizeof(remoteLen));
            if (ret != 0) { return ret; }
            if (remoteLen > localLen) { hccp_err("[create_channels_task] chan[%u] remoteInfoLen[%u] > local[%u]",
                c->idx, remoteLen, localLen); return -EINVAL; }
            ret = gSocketOps.socketSend(c->fd, c->localExchangeInfo, localLen);
            if (ret != 0) { return ret; }
            ret = gSocketOps.socketRecv(c->fd, c->remoteExchangeInfo, remoteLen);
            if (ret != 0) { return ret; }
        }
        c->remoteExchangeInfoLen = remoteLen;
    }
    c->state = RA_CC_S_DONE;
    c->retStatus = 0;   /* READY */
    return 0;
}

/* 从共享 buffer(device VA)读取描述符, 填充 per-channel 运行时状态。
 * 安全门控: descBufHandle==0 时 host 未下发真实 buffer, 返回 0 维持桩行为, 不 deref。
 * host 侧 BuildTaskDescriptor 落地后才会传非 0 device VA, 届时此处读到真实 per-channel 参数。 */
static int RaCcLoadDesc(unsigned long long descBufHandle, unsigned int descLen, unsigned int channelNum,
    struct RaCcChan *chans)
{
    struct RaCreateChannelsTaskDesc *desc = NULL;
    struct RaCreateChannelsChanDesc *chanDesc = NULL;
    unsigned int i;

    if (descBufHandle == 0 || descLen < sizeof(struct RaCreateChannelsTaskDesc) || chans == NULL) {
        return 0;   /* 无描述符, 维持桩: chans 已 calloc 置零 */
    }

    desc = (struct RaCreateChannelsTaskDesc *)(uintptr_t)descBufHandle;
    if (desc->magic != RA_CC_TASK_MAGIC || desc->version != RA_CC_TASK_VERSION) {
        hccp_err("[create_channels_task] desc magic/version mismatch: magic[0x%x] version[%u]",
            desc->magic, desc->version);
        return -EINVAL;
    }
    if (desc->channelNum != channelNum) {
        hccp_err("[create_channels_task] desc channelNum[%u] != ctrl channelNum[%u]", desc->channelNum,
            channelNum);
        return -EINVAL;
    }
    if (desc->chanDescOffset == 0 || desc->chanDescOffset + sizeof(struct RaCreateChannelsChanDesc) * channelNum
        > descLen) {
        hccp_err("[create_channels_task] desc chanDescOffset[%u] invalid for descLen[%u] channelNum[%u]",
            desc->chanDescOffset, descLen, channelNum);
        return -EINVAL;
    }

    chanDesc = (struct RaCreateChannelsChanDesc *)((char *)desc + desc->chanDescOffset);
    for (i = 0; i < channelNum; i++) {
        chans[i].remoteRank = chanDesc[i].remoteRank;
        chans[i].role = chanDesc[i].role;
        chans[i].protocol = chanDesc[i].protocol;
        chans[i].listenPort = chanDesc[i].listenPort;
        chans[i].isNewChannel = chanDesc[i].isNewChannel;
        chans[i].phyId = desc->phyId;
        chans[i].ctxHandle = desc->ctxHandle;
        chans[i].realMode = desc->realMode;
        chans[i].tpProtocol = chanDesc[i].tpProtocol;
        chans[i].tpHandle = 0;
        chans[i].needSetTpAttr = chanDesc[i].needSetTpAttr;
        chans[i].slBitmap = 0;
        chans[i].sl = 0;
        chans[i].jfcHandle = desc->jfcHandle;
        chans[i].tokenIdHandle = desc->tokenIdHandle;
        chans[i].tokenValue = desc->tokenValue;
        chans[i].jettyId = 0;
        chans[i].sqBuffVa = 0;
        chans[i].ubAttrSqDepth = chanDesc[i].ubAttrSqDepth;
        chans[i].qos = chanDesc[i].qos;
        chans[i].localAddrType = chanDesc[i].localAddrType;
        chans[i].localIpv4Addr = chanDesc[i].localIpv4Addr;
        chans[i].remoteIpv4Addr = chanDesc[i].remoteIpv4Addr;
        chans[i].family = (chanDesc[i].localAddrType == 1) ? AF_INET6 : AF_INET;  /* 0=IP_V4,1=IP_V6 */
        chans[i].socketTag = desc->socketTag;
        chans[i].linkTimeoutSec = desc->linkTimeoutSec;
        chans[i].fd = -1;
        chans[i].localExchangeInfoLen = desc->localExchangeInfoLen;
        chans[i].remoteExchangeInfoLen = 0;
        if (desc->localExchangeInfoLen > 0 && desc->localExchangeInfoOffset != 0 &&
            desc->localExchangeInfoOffset + desc->localExchangeInfoLen <= descLen) {
            chans[i].localExchangeInfo = (const uint8_t *)desc + desc->localExchangeInfoOffset;
            chans[i].remoteExchangeInfo = (uint8_t *)calloc(desc->localExchangeInfoLen, 1);
            if (chans[i].remoteExchangeInfo == NULL) {
                hccp_err("[create_channels_task] calloc remoteExchangeInfo failed, chan[%u]", i);
                return -ENOMEM;
            }
        } else {
            chans[i].localExchangeInfo = NULL;
            chans[i].remoteExchangeInfo = NULL;
        }
    }
    hccp_info("[create_channels_task] desc loaded: phyId[%u] engine[%u] channelNum[%u] exchangeLen[%u] realMode[%u]",
        desc->phyId, desc->engine, channelNum, desc->localExchangeInfoLen, desc->realMode);
    return 0;
}

/* 把结果写回共享 result buffer(device VA), 供 host D2H 读取。安全门控: resultBufHandle==0 跳过。 */
static void RaCcWriteResult(unsigned long long resultBufHandle, unsigned int resultLen, unsigned int channelNum,
    unsigned int failedCnt, const struct RaCcChan *chans, const uint64_t phaseUs[4])
{
    struct RaCreateChannelsTaskResult *result = NULL;
    struct RaCreateChannelsChanResult *chanResult = NULL;
    unsigned int i;
    if (resultBufHandle == 0 || resultLen < sizeof(struct RaCreateChannelsTaskResult) ||
        chans == NULL) {
        return;
    }
    result = (struct RaCreateChannelsTaskResult *)(uintptr_t)resultBufHandle;
    result->magic = RA_CC_TASK_MAGIC;
    result->taskRet = (failedCnt == 0) ? 0 : (unsigned int)(-EIO);
    result->channelNum = channelNum;
    result->reserved = 0;
    result->phaseTimingUs[0] = phaseUs[0];   /* sockets */
    result->phaseTimingUs[1] = phaseUs[1];   /* channels(tp+jetty) */
    result->phaseTimingUs[2] = phaseUs[2];   /* connect(handshake+import) */
    result->phaseTimingUs[3] = phaseUs[3];   /* exchange */

    /* per-channel 结果(紧跟 header) + 各链 remoteExchangeInfo 数据(紧跟 chanResult 数组), 长度足够时才写。 */
    if (resultLen >= sizeof(struct RaCreateChannelsTaskResult) +
        sizeof(struct RaCreateChannelsChanResult) * channelNum) {
        chanResult = (struct RaCreateChannelsChanResult *)((char *)result +
            sizeof(struct RaCreateChannelsTaskResult));
        uint64_t dataOff = sizeof(struct RaCreateChannelsTaskResult) +
            sizeof(struct RaCreateChannelsChanResult) * channelNum;
        for (i = 0; i < channelNum; i++) {
            chanResult[i].retStatus = chans[i].retStatus;
            chanResult[i].failedReason = chans[i].failedReason;
            chanResult[i].deviceChannelCtx = 0;   /* TODO: 真实 channel ctx(host ApplyTaskResult 构造 ChannelHandle) */
            chanResult[i].remoteExchangeInfoLen = chans[i].remoteExchangeInfoLen;
            chanResult[i].remoteExchangeInfoOffset = (uint32_t)dataOff;
            if (chans[i].remoteExchangeInfo != NULL && chans[i].remoteExchangeInfoLen > 0 &&
                dataOff + chans[i].remoteExchangeInfoLen <= resultLen) {
                (void)memcpy_s((char *)result + dataOff, resultLen - dataOff,
                    chans[i].remoteExchangeInfo, chans[i].remoteExchangeInfoLen);
                dataOff += chans[i].remoteExchangeInfoLen;
            }
        }
    }
}

/* 推进单条链到下一阻塞点(桩阶段全部立即完成)。返回 0=继续, 非0=终态/出错。 */
static int RaCcAdvanceChan(struct RaCcChan *c)
{
    int ret = 0;
    switch (c->state) {
        case RA_CC_S_SOCK_INIT:    ret = RaCcPhaseSocketInit(c); break;
        case RA_CC_S_WLIST:        c->state = RA_CC_S_LISTEN; break;   /* 白名单并入 SOCK_INIT */
        case RA_CC_S_LISTEN:       ret = RaCcPhaseListen(c); break;
        case RA_CC_S_CONNECT:      ret = RaCcPhaseConnect(c); break;
        case RA_CC_S_TAG_SYNC:     ret = RaCcPhaseTagSync(c); break;
        case RA_CC_S_TP_INFO:      ret = RaCcPhaseTpInfo(c); break;
        case RA_CC_S_TP_ATTR:      ret = RaCcPhaseTpAttr(c); break;
        case RA_CC_S_JETTY_CREATE: ret = RaCcPhaseJettyCreate(c); break;
        case RA_CC_S_HANDSHAKE:    ret = RaCcPhaseHandshake(c); break;
        case RA_CC_S_JETTY_IMPORT: ret = RaCcPhaseJettyImport(c); break;
        case RA_CC_S_EXCHANGE:     ret = RaCcPhaseExchange(c); break;
        case RA_CC_S_DONE:         return 0;
        case RA_CC_S_FAILED:       return -EIO;
        default:                   c->state = RA_CC_S_FAILED; return -EINVAL;
    }
    if (ret != 0 && ret != -EAGAIN) {
        c->state = RA_CC_S_FAILED;
        c->failedReason = (unsigned int)(-ret);
    }
    return ret;
}

/*
 * CreateChannels 整体下沉 device handler。
 * 当前往返只携带内联控制消息(union OpCreateChannelsTaskData); 描述符共享 buffer 的读取与
 * 真实原语调用留 TODO(见各 Phase)。本桩校验参数后, 按 channelNum 建立状态机节点并跑完各阶段,
 * 回填 SUCCESS, 保证 host↔device 通路可联调。
 */
int RaRsCreateChannelsTask(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen)
{
    union OpCreateChannelsTaskData *taskData =
        (union OpCreateChannelsTaskData *)(inBuf + sizeof(struct MsgHead));
    union OpCreateChannelsTaskData *taskDataOut = NULL;
    struct RaCcChan *chans = NULL;
    unsigned int i;
    unsigned int channelNum;
    int ret;

    HCCP_CHECK_PARAM_LEN_RET_HOST(sizeof(union OpCreateChannelsTaskData), sizeof(struct MsgHead), rcvBufLen,
        opResult);

    channelNum = taskData->txData.channelNum;
    if (channelNum == 0 || taskData->txData.descBufHandle == 0 || taskData->txData.descLen == 0) {
        hccp_err("[create_channels_task] invalid param: channelNum[%u] descHandle[%llu] descLen[%u]",
            channelNum, (unsigned long long)taskData->txData.descBufHandle, taskData->txData.descLen);
        *opResult = -EINVAL;
        return 0;
    }

    chans = (struct RaCcChan *)calloc(channelNum, sizeof(struct RaCcChan));
    if (chans == NULL) {
        hccp_err("[create_channels_task] calloc chans failed, channelNum[%u]", channelNum);
        *opResult = -ENOMEM;
        return 0;
    }
    for (i = 0; i < channelNum; i++) {
        chans[i].state = RA_CC_S_SOCK_INIT;
        chans[i].idx = i;
        chans[i].remoteRank = 0;
        chans[i].role = 0;
    }

    /* 从共享 buffer 读真实 per-channel 参数; descBufHandle==0 时维持桩。 */
    ret = RaCcLoadDesc(taskData->txData.descBufHandle, taskData->txData.descLen, channelNum, chans);
    if (ret != 0) {
        for (i = 0; i < channelNum; i++) {
            free(chans[i].remoteExchangeInfo);
        }
        free(chans);
        *opResult = ret;
        return 0;
    }

    /* phase-barrier 并发推进: 每轮把所有未完成链各推进一次状态转移, TAG_SYNC 等未就绪返回
     * -EAGAIN 留待下轮重试 → connect/tag-wait 阶段跨链并发(对齐设计 Q3 单线程事件循环)。
     * 全部链 EAGAIN 时 usleep 1ms 让出; 整体超时按 linkTimeoutSec。
     * 同时记录各 phase group 完成时刻 → phaseTimingUs[sockets/channels/connect/exchange]。 */
    struct timespec tStart;
    struct timespec tEnd;
    (void)clock_gettime(CLOCK_MONOTONIC, &tStart);
    uint64_t timeoutNs = (uint64_t)chans[0].linkTimeoutSec * 1000000000ULL;
    uint64_t socketsEndNs = 0;   /* 全部链越过 TAG_SYNC(进入 TP_INFO) */
    uint64_t channelsEndNs = 0;  /* 全部链越过 JETTY_CREATE(进入 HANDSHAKE) */
    uint64_t connectEndNs = 0;   /* 全部链越过 JETTY_IMPORT(进入 EXCHANGE) */
    int active = 1;
    while (active) {
        active = 0;
        int anyEagain = 0;
        int anyAdvanced = 0;
        for (i = 0; i < channelNum; i++) {
            if (chans[i].state == RA_CC_S_DONE || chans[i].state == RA_CC_S_FAILED) {
                continue;
            }
            active = 1;
            ret = RaCcAdvanceChan(&chans[i]);
            if (ret == -EAGAIN) {
                anyEagain = 1;   /* 未就绪, 下轮重试 */
            } else if (ret != 0) {
                /* RaCcAdvanceChan 已置 FAILED */
            } else {
                anyAdvanced = 1;
            }
        }
        (void)clock_gettime(CLOCK_MONOTONIC, &tEnd);
        uint64_t elapsedNs = (uint64_t)(tEnd.tv_sec - tStart.tv_sec) * 1000000000ULL +
            (uint64_t)(tEnd.tv_nsec - tStart.tv_nsec);
        /* phase group 完成时刻: 所有链状态 >= 下一 group 起点 */
        if (socketsEndNs == 0) {
            int allPast = 1;
            for (i = 0; i < channelNum; i++) {
                if (chans[i].state < RA_CC_S_TP_INFO && chans[i].state != RA_CC_S_FAILED) { allPast = 0; break; }
            }
            if (allPast) { socketsEndNs = elapsedNs; }
        }
        if (channelsEndNs == 0) {
            int allPast = 1;
            for (i = 0; i < channelNum; i++) {
                if (chans[i].state < RA_CC_S_HANDSHAKE && chans[i].state != RA_CC_S_FAILED) { allPast = 0; break; }
            }
            if (allPast) { channelsEndNs = elapsedNs; }
        }
        if (connectEndNs == 0) {
            int allPast = 1;
            for (i = 0; i < channelNum; i++) {
                if (chans[i].state < RA_CC_S_EXCHANGE && chans[i].state != RA_CC_S_FAILED) { allPast = 0; break; }
            }
            if (allPast) { connectEndNs = elapsedNs; }
        }
        if (elapsedNs >= timeoutNs) {
            for (i = 0; i < channelNum; i++) {
                if (chans[i].state != RA_CC_S_DONE && chans[i].state != RA_CC_S_FAILED) {
                    hccp_err("[create_channels_task] chan[%u] timeout in state[%d]", i, chans[i].state);
                    chans[i].state = RA_CC_S_FAILED;
                    chans[i].failedReason = (unsigned int)(-ETIMEDOUT);
                }
            }
            break;
        }
        if (anyEagain && !anyAdvanced) {
            usleep(1000);   /* 全在等 socket 就绪, 1ms 让出 */
        }
    }
    (void)clock_gettime(CLOCK_MONOTONIC, &tEnd);
    uint64_t totalNs = (uint64_t)(tEnd.tv_sec - tStart.tv_sec) * 1000000000ULL +
        (uint64_t)(tEnd.tv_nsec - tStart.tv_nsec);
    uint64_t totalUs = totalNs / 1000ULL;
    /* phaseTimingUs: sockets / channels(tp+jetty) / connect(handshake+import) / exchange */
    uint64_t phaseUs[4] = {0, 0, 0, 0};
    phaseUs[0] = (socketsEndNs > 0) ? socketsEndNs / 1000ULL : 0;
    phaseUs[1] = (channelsEndNs > 0 && socketsEndNs > 0) ? (channelsEndNs - socketsEndNs) / 1000ULL : 0;
    phaseUs[2] = (connectEndNs > 0 && channelsEndNs > 0) ? (connectEndNs - channelsEndNs) / 1000ULL : 0;
    phaseUs[3] = (totalNs > 0 && connectEndNs > 0) ? (totalNs - connectEndNs) / 1000ULL : 0;

    /* 汇总: 任一失败则 task 失败(桩阶段全部 SUCCESS)。 */
    unsigned int failedCnt = 0;
    for (i = 0; i < channelNum; i++) {
        if (chans[i].state != RA_CC_S_DONE) {
            failedCnt++;
        }
    }
    /* 把结果写回共享 result buffer, 供 host D2H 读取(端到端 round-trip 闭环)。 */
    RaCcWriteResult(taskData->txData.resultBufHandle, taskData->txData.resultLen, channelNum, failedCnt, chans,
        phaseUs);
    for (i = 0; i < channelNum; i++) {
        free(chans[i].remoteExchangeInfo);
        chans[i].remoteExchangeInfo = NULL;
    }
    free(chans);

    hccp_info("[create_channels_task] done: phyId[%u] channelNum[%u] failed[%u] totalUs[%llu] (phase stubs, real primitives TODO)",
        taskData->txData.phyId, channelNum, failedCnt, (unsigned long long)totalUs);

    taskDataOut = (union OpCreateChannelsTaskData *)(outBuf + sizeof(struct MsgHead));
    taskDataOut->rxData.taskRet = (failedCnt == 0) ? 0 : (unsigned int)(-EIO);
    *opResult = 0;
    return 0;
}
