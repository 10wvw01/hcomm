/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_LINK_INFO_H
#define HCOMM_LINK_INFO_H

#include <stdint.h>
#include <hcomm_res_defs.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HCOMM_LINK_QUERY_MAGIC 0x4C4E4B51  // "LNKQ"
#define HCOMM_MSG_LINK_QUERY   1
#define HCOMM_MSG_LINK_RESP    2

// Socket 线格式: 查询请求 (12 字节)
typedef struct {
    uint32_t magic;          // 0x4C4E4B51
    uint8_t  msgType;        // 1=查询请求
    uint32_t requestId;      // 随机 ID，匹配请求与响应
    uint8_t  padding[3];     // 对齐
} HcommLinkQueryReq;

// Socket 线格式: 查询响应 (28 字节)
typedef struct {
    uint32_t magic;          // 0x4C4E4B51
    uint8_t  msgType;        // 2=查询响应
    uint32_t requestId;      // 回传请求 ID
    int32_t  remoteStatus;   // 对端 ChannelStatus (INIT=0/SOCKET_OK=1/...)
    int32_t  errorCode;      // 失败时的 HcclResult 错误码
    uint64_t timestampUs;    // 对端时间戳 (微秒)
    uint8_t  reserved[4];    // 对齐
} HcommLinkQueryResp;

// API 返回 + DFX 存储格式
typedef struct {
    int32_t        localStatus;         // 本端 ChannelStatus
    int32_t        remoteStatus;        // 远端 ChannelStatus，未查询时 = -1
    int32_t        errorCode;           // 失败错误码
    int32_t        linkType;            // 链路类型
    uint32_t       remoteRankId;        // 对端 rank ID
    uint64_t       channelHandle;       // 本端 Channel handle
    CommEngine     engine;              // 通信引擎类型
    CommProtocol   protocol;            // 通信协议类型
    uint8_t        remoteReachable;     // 0=未查询 1=可达 2=查询无响应
    uint8_t        reserved[3];         // 对齐
    uint64_t       localTimestampUs;    // 本端状态采集时间戳 (微秒)
    uint64_t       remoteTimestampUs;   // 远端状态采集时间戳 (微秒)
    uint8_t        reserved2[20];       // 扩展预留
} HcclChannelLinkInfo;

#ifdef __cplusplus
}
#endif

#endif // HCOMM_LINK_INFO_H
