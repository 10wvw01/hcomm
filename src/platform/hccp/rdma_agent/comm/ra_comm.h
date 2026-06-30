/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef RA_COMM_H
#define RA_COMM_H

#include "ra.h"
#include "hccp_common.h"
#include "ra_rs_comm.h"

#define RA_HDC_RECV_SEND_TIMEOUT    120000
#define RA_HDC_RETRY_SEND_TIMEOUT    10000
#define SOCKET_USE_PORT_BIT 31U
#define SOCKET_DISUSE_LINGER_BIT 31U

/* memorize 查询特殊返回值：opHandle 返回此值表示"正在建链，不回传，sendBuf 所有权转交 memorizeCtx"。
   RaHandle 见此值不调 MsgHeadBuildUpHw、不 free sendBuf、不回传。正值避免跟错误码冲突。 */
#define MEMORIZE_DEFERRED 0x10000

int RaGetSocketListenInfo(const struct SocketListenInfoT conn[], unsigned int num,
    struct SocketListenInfo rsConn[], unsigned int rsNum);

int RaGetSocketListenResult(const struct SocketListenInfo rsConn[], unsigned int rsNum,
    struct SocketListenInfoT conn[], unsigned int num);

int RaGetSocketConnectInfo(const struct SocketConnectInfoT conn[], unsigned int num,
    struct SocketConnectInfo rsConn[], unsigned int rsNum);
#endif // RA_COMM_H
