/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef RA_ADP_ASYNC_H
#define RA_ADP_ASYNC_H

#include <stdbool.h>
#include <sys/time.h>
#include <pthread.h>
#include <unistd.h>
#include "ascend_hal.h"

/* ===== 可扩展控制中心：新增队列类型只需改这里 ===== */

/* 队列类型枚举（RA_QUEUE_TYPE_NUM 自动随枚举增长） */
enum RaQueueType {
    RA_QUEUE_SOCKET = 0,   /* Socket 队列 */
    RA_QUEUE_RDMA = 1,     /* UB/RDMA 队列 */
    RA_QUEUE_TYPE_NUM,     /* 自动 = 2，新增类型时自动增长 */
};

/* 每个 pool 的 worker 数（所有 pool 统一） */
#define RA_WORKER_NUM_PER_POOL 1U

/* ================================================== */

struct RaHdcOpSec {
    pthread_mutex_t mutex;  /* ONLY locked/unlocked in RaGetOpRight().
                               NEVER extend to handler or RaHdcAsyncSendPkt. */
    struct timeval tLast;
    unsigned long long tokenNum;
    unsigned int cfgOpNum;
    bool isAsyncOp;
    unsigned int lastOpcode;
    unsigned int lastOpcodeCnt;
};

struct RaHdcAsyncInfo {
    HDC_SESSION hdcSession;
    pthread_mutex_t sendMutex;
    struct RaHdcOpSec opSec;
    struct RaHdcThreadPool *pools[RA_QUEUE_TYPE_NUM];  /* pool 数组，随枚举自动扩展 */
};

extern struct RaHdcAsyncInfo gHdcAsync[RA_MAX_PHY_ID_NUM];

/* gHdcAsyncInitPara 在 ra_adp_async.c 定义，存当前 chipId（device 侧全局唯一）。
   struct RaHdcInitPara 定义在 ra_adp.h（本头被其 include），此处仅 extern 声明变量。 */
struct RaHdcInitPara;
extern struct RaHdcInitPara gHdcAsyncInitPara;

int RaHwAsyncInit(unsigned int chipId, pid_t pid);
void RaHwAsyncDeinit(void);
int RaRsAsyncHdcSessionConnect(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen);
int RaRsAsyncHdcSessionClose(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen);

/* memorize 回传回调：rdma_service 层建链完成时经此回调填结果+回传 host。
   从 sendBuf 解析 tag/role → RsGetSockets 取 fd/status 填 rxData → 填 MsgHead.ret → RaHdcAsyncSendPkt 回传 */
int RaMemorizeSendCallback(void *asyncInfo, unsigned int chipId, void *sendBuf, unsigned int sendLen);
#endif // RA_ADP_ASYNC_H
