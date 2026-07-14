/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS FILE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root directory of the software repository for the full text of the License.
 */

#ifndef RA_ADP_CREATE_CHANNELS_H
#define RA_ADP_CREATE_CHANNELS_H

#include <stdint.h>
#include "ra_rs_comm.h"
#include "ra_hdc.h"   /* union OpCreateChannelsTaskData 定义于此(跨 ra_adp / ra_hdc 库可见) */

#ifdef __cplusplus
extern "C" {
#endif

/*
 * CreateChannels 整体下沉契约。
 *
 * 背景: HDC 单条消息数据上限 MAX_HDC_MSG_DATA(4080B), 384 rank 的建链描述符远超此限。
 * 因此 HDC 内联消息只携带控制头(union OpCreateChannelsTaskData), 真正的描述符由 host
 * 写入一段 device 可见的共享 buffer, 内联消息里带其句柄/长度。device handler 从该地址
 * 读取完整描述符, 跑完建链状态机后把结果写回同一片 buffer。
 *
 * 对应设计文档: notebook/CreateChannels_下沉方案.md (Q2 参数 / Q3 单线程状态机)。
 */

/* 单条链的建链参数(对应 HcclChannelDesc + host 解析后的 tp 参数)。flat C 表示, host 侧 BuildTaskDescriptor 填充。 */
struct RaCreateChannelsChanDesc {
    uint32_t remoteRank;
    uint32_t remoteDevicePhyId;
    uint32_t role;              /* HcommSocketRole: 0=CLIENT, 1=SERVER */
    uint32_t protocol;          /* CommProtocol */
    uint32_t locType;           /* EndpointLocType */
    /* 本端/对端位置信息 */
    uint32_t localDevPhyId;
    uint32_t localSuperDevId;
    uint32_t localServerIdx;
    uint32_t localSuperPodIdx;
    uint32_t remoteDevPhyId;
    uint32_t remoteSuperDevId;
    uint32_t remoteServerIdx;
    uint32_t remoteSuperPodIdx;
    /* 本端/对端通信地址(IPv4 取 in_addr.s_addr) */
    uint32_t localAddrType;
    uint8_t  localAddrRaw[36];
    uint32_t remoteAddrType;
    uint8_t  remoteAddrRaw[36];
    /* channel 属性 */
    uint32_t notifyNum;
    uint32_t memHandleNum;
    uint64_t memHandles;        /* device 侧已注册内存句柄数组的首地址(device VA) */
    uint8_t  exchangeAllMems;
    uint16_t listenPort;
    uint32_t reuseIdx;          /* host 复用表算出; 0xFFFFFFFF 表示 UNREUSE */
    uint8_t  isNewChannel;
    /* UB/协议属性 */
    uint32_t ubAttrSqDepth;
    uint32_t roceQueueNum;
    uint32_t roceRetryCnt;
    uint32_t roceRetryInterval;
    uint8_t  roceTc;
    uint8_t  roceSl;
    uint32_t roceQpThreshold;
    uint32_t qos;
    /* GetTpInfo / GetTpAttr 入参 */
    uint32_t tpProtocol;
    uint32_t localIpv4Addr;
    uint32_t remoteIpv4Addr;
    uint32_t tpQos;
    uint32_t tpAttrBitmap;
    uint8_t  needSetTpAttr;
    uint8_t  reserved[3];
    /* 返回: device 建好的 channel 上下文 + per-channel 状态 */
    uint32_t retStatus;         /* 0=READY, 其余=FAILED/SOCKET_TIMEOUT */
    uint32_t failedReason;      /* 资源不足等, 供 host 回滚 */
    uint64_t deviceChannelCtx;
    uint32_t remoteExchangeInfoLen;
    uint8_t  reserved2[4];
};

/* task 级参数 + 变长 per-channel 数组 + exchange 载荷, 整体位于共享 buffer。 */
struct RaCreateChannelsTaskDesc {
    /* task 级 */
    uint32_t magic;             /* 校验 */
    uint32_t version;
    uint32_t phyId;
    uint64_t ctxHandle;         /* host endpoint 的 ctx 句柄(device VA), device deref RaCtxHandle 取 devIndex, tp/jetty 原语必需 */
    uint32_t localRank;
    uint32_t engine;            /* CommEngine */
    uint32_t channelNum;
    uint32_t linkTimeoutSec;
    uint32_t opExpansionMode;
    uint32_t rdmaMultiQpThreshold;
    uint8_t  socketTag[256];    /* commTag + "_engine_" + engine */
    /* per-endpoint jetty 资源句柄(host 预分配, 同一通信域共享; device deref RaCqHandle/RaTokenIdHandle.addr 取 index) */
    uint64_t jfcHandle;         /* jfc 句柄(兼作 SCQ/RCQ, 来自 RdmaHandleManager.GetJfcHandle) */
    uint64_t tokenIdHandle;     /* token 句柄(来自 GetTokenIdInfo.first) */
    uint32_t tokenValue;        /* token value(GetTokenIdInfo.second) */
    /* exchange 载荷(本端) */
    uint32_t localExchangeInfoLen;
    uint32_t localExchangeInfoOffset;  /* 相对 desc 起点的偏移, 指向 localExchangeInfoLen 字节 */
    /* per-channel 数组 */
    uint32_t chanDescOffset;           /* 相对 desc 起点的偏移, 指向 channelNum 个 RaCreateChannelsChanDesc */
    uint32_t realMode;                 /* 1=device 跑真实 rs 原语(上机测试, host 跳过原路径); 0=桩 shadow */
    /* 后跟:
     *   - struct RaCreateChannelsChanDesc chans[channelNum]  (于 chanDescOffset)
     *   - uint8_t localExchangeInfo[localExchangeInfoLen]    (于 localExchangeInfoOffset)
     *   - 每个 channel 的 remoteExchangeInfo 由 host 预留空间, device 写回(偏移记录在 chan.retRemoteInfoOffset)
     */
};

/* task 结果(device 写回共享 buffer 头部, 复用 desc 同一片内存或单独 buffer)。 */
struct RaCreateChannelsTaskResult {
    uint32_t magic;
    uint32_t taskRet;           /* 0=SUCCESS, 其余=UNAVAIL/TIMEOUT/NETWORK */
    uint32_t channelNum;
    uint32_t reserved;
    uint64_t phaseTimingUs[4];  /* sockets/channels/connect/exchange */
    /* 后跟 channelNum 个 RaCreateChannelsChanResult(与 desc 的 chans 数组一一对应) */
};

/* per-channel 结果(device 写回, 紧跟 RaCreateChannelsTaskResult)。 */
struct RaCreateChannelsChanResult {
    uint32_t retStatus;         /* 0=READY, 其余=FAILED/SOCKET_TIMEOUT */
    uint32_t failedReason;      /* 资源不足等, 供 host 回滚 */
    uint64_t deviceChannelCtx;  /* device 建好的 channel 上下文 */
    uint32_t remoteExchangeInfoLen;
    uint32_t remoteExchangeInfoOffset;  /* 相对 result buffer 起点的偏移, 指向 remoteExchangeInfoLen 字节 */
};

int RaRsCreateChannelsTask(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen);

#ifdef __cplusplus
}
#endif

#endif /* RA_ADP_CREATE_CHANNELS_H */
