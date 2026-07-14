/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS FILE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root directory of the software repository for the full text of the License.
 */

#ifndef CREATE_CHANNELS_SINK_DESC_H
#define CREATE_CHANNELS_SINK_DESC_H

#include <cstdint>
#include <cstddef>

/*
 * CreateChannels 整体下沉 —— host 侧描述符镜像。
 *
 * 注意: 本头是 device 侧 ra_adp_create_channels.h 中 RaCreateChannelsTaskDesc /
 * RaCreateChannelsChanDesc / RaCreateChannelsTaskResult 的 host 端镜像,
 * 字段顺序与类型必须与 device 严格一致(device 直接 deref 共享 buffer)。
 * device 侧改动时务必同步本头。两侧 magic/version 常量亦须一致。
 */

constexpr uint32_t RA_CC_TASK_MAGIC_HOST = 0x52434354U;   /* "RCCT", 同 device RA_CC_TASK_MAGIC */
constexpr uint32_t RA_CC_TASK_VERSION_HOST = 1U;

/* 单条链建链参数(镜像 device RaCreateChannelsChanDesc)。 */
struct RaCreateChannelsChanDescHost {
    uint32_t remoteRank;
    uint32_t remoteDevicePhyId;
    uint32_t role;              /* HcommSocketRole: 0=CLIENT, 1=SERVER */
    uint32_t protocol;          /* CommProtocol */
    uint32_t locType;           /* EndpointLocType */
    uint32_t localDevPhyId;
    uint32_t localSuperDevId;
    uint32_t localServerIdx;
    uint32_t localSuperPodIdx;
    uint32_t remoteDevPhyId;
    uint32_t remoteSuperDevId;
    uint32_t remoteServerIdx;
    uint32_t remoteSuperPodIdx;
    uint32_t localAddrType;
    uint8_t  localAddrRaw[36];
    uint32_t remoteAddrType;
    uint8_t  remoteAddrRaw[36];
    uint32_t notifyNum;
    uint32_t memHandleNum;
    uint64_t memHandles;
    uint8_t  exchangeAllMems;
    uint16_t listenPort;
    uint32_t reuseIdx;          /* 0xFFFFFFFF 表示 UNREUSE */
    uint8_t  isNewChannel;
    uint32_t ubAttrSqDepth;
    uint32_t roceQueueNum;
    uint32_t roceRetryCnt;
    uint32_t roceRetryInterval;
    uint8_t  roceTc;
    uint8_t  roceSl;
    uint32_t roceQpThreshold;
    uint32_t qos;
    uint32_t tpProtocol;
    uint32_t localIpv4Addr;
    uint32_t remoteIpv4Addr;
    uint32_t tpQos;
    uint32_t tpAttrBitmap;
    uint8_t  needSetTpAttr;
    uint8_t  reserved[3];
    uint32_t retStatus;         /* device 回填: 0=READY */
    uint32_t failedReason;
    uint64_t deviceChannelCtx;
    uint32_t remoteExchangeInfoLen;
    uint8_t  reserved2[4];
};

/* task 级参数 + 变长 per-channel 数组 + exchange 载荷(镜像 device RaCreateChannelsTaskDesc)。 */
struct RaCreateChannelsTaskDescHost {
    uint32_t magic;
    uint32_t version;
    uint32_t phyId;
    uint64_t ctxHandle;         /* host endpoint ctx 句柄(device VA), device deref 取 devIndex */
    uint32_t localRank;
    uint32_t engine;
    uint32_t channelNum;
    uint32_t linkTimeoutSec;
    uint32_t opExpansionMode;
    uint32_t rdmaMultiQpThreshold;
    uint8_t  socketTag[256];
    /* per-endpoint jetty 资源句柄(host 预分配, 共享; device deref .addr 取 index) */
    uint64_t jfcHandle;
    uint64_t tokenIdHandle;
    uint32_t tokenValue;
    uint32_t localExchangeInfoLen;
    uint32_t localExchangeInfoOffset;
    uint32_t chanDescOffset;
    uint32_t realMode;            /* 1=device 真实原语; 0=桩 shadow */
    /* 后跟 chans[channelNum] + localExchangeInfo[] */
};

/* task 结果(镜像 device RaCreateChannelsTaskResult)。 */
struct RaCreateChannelsTaskResultHost {
    uint32_t magic;
    uint32_t taskRet;
    uint32_t channelNum;
    uint32_t reserved;
    uint64_t phaseTimingUs[4];
    /* 后跟 channelNum 个 RaCreateChannelsChanResultHost */
};

/* per-channel 结果(镜像 device RaCreateChannelsChanResult)。 */
struct RaCreateChannelsChanResultHost {
    uint32_t retStatus;
    uint32_t failedReason;
    uint64_t deviceChannelCtx;
    uint32_t remoteExchangeInfoLen;
    uint32_t remoteExchangeInfoOffset;
};

#endif /* CREATE_CHANNELS_SINK_DESC_H */
