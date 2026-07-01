/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <sys/prctl.h>
#include <time.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "securec.h"
#include "user_log.h"
#include "dl_hal_function.h"
#include "ra_hdc_async.h"
#include "ra_rs_comm.h"
#include "ra_rs_err.h"
#include "ra_adp.h"
#include "ra_adp_pool.h"
#include "ra_adp_async.h"

struct RaHdcAsyncInfo gHdcAsync[RA_MAX_PHY_ID_NUM] = { 0 };
struct RaHdcInitPara gHdcAsyncInitPara = { 0 };
struct RsPthreadInfo gRaAsyncThreadInfo = { 0 };

/* 攒批打印（deferred 版）：每条诊断先 vsnprintf 进线程局部缓冲，攒满才 hccp_run_info 一次，
   降低热路径 I/O。时间戳在事件发生时用 clock_gettime 抓（in-band）随消息一起攒批输出。
   用于和"每事件立即打印"版本对比建链性能。 */
#define DIAG_BUFSZ 8192
static __thread char g_diagBuf[DIAG_BUFSZ];
static __thread int g_diagLen = 0;
static void DiagFlush(void)
{
    if (g_diagLen > 0) {
        g_diagBuf[DIAG_BUFSZ - 1] = '\0';
        /* 循环逐条打(每条一行), 避免一条太长被 dlog 截断。每条带自己的 dlog 前缀(flush 时刻)，
           事件时刻用 in-band ts(在消息里)。 */
        char *p = g_diagBuf;
        char *nl;
        while ((nl = strchr(p, '\n')) != NULL) {
            *nl = '\0';
            if (*p != '\0') { hccp_run_info("%s", p); }
            p = nl + 1;
        }
        if (*p != '\0') { hccp_run_info("%s", p); }
        g_diagBuf[0] = '\0';
        g_diagLen = 0;
    }
}
static void DiagLog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void DiagLog(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(g_diagBuf + g_diagLen, DIAG_BUFSZ - (size_t)g_diagLen, fmt, ap);
    va_end(ap);
    if (n > 0) {
        g_diagLen += n;
        if (g_diagLen >= DIAG_BUFSZ) {
            g_diagLen = DIAG_BUFSZ - 1;
        }
    }
    if (g_diagLen > DIAG_BUFSZ - 1024) {
        DiagFlush();
    }
}

int RaHwAsyncInit(unsigned int chipId, pid_t pid)
{
    int ret;

    ret = pthread_mutex_init(&gHdcAsyncInitPara.mutex, NULL);
    CHK_PRT_RETURN(ret != 0, hccp_err("g_hdc_async_init_para mutex_init failed ret %d", ret), -ESYSFUNC);

    gHdcAsyncInitPara.chipId = chipId;
    gHdcAsyncInitPara.hostTgid = pid;

    ret = pthread_mutex_init(&gHdcAsync[chipId].sendMutex, NULL);
    if (ret != 0) {
        hccp_err("send_mutex mutex_init failed ret %d", ret);
        pthread_mutex_destroy(&gHdcAsyncInitPara.mutex);
        return -ESYSFUNC;
    }
    RaHdcInitOpSec(&gHdcAsync[chipId].opSec, BUCKET_DEPTH, true);
    return 0;
}

STATIC int RaHdcHandleSendPkt(unsigned int chipId, void *recvBuf, unsigned int recvLen)
{
    unsigned int closeSession = 0;
    void *sendBuf = NULL;
    int sendLen = 0;
    int ret;
    struct MsgHead *recvMsgHead = (struct MsgHead *)recvBuf;
    unsigned int opcode = recvMsgHead->opcode;

    RsSetCtx(chipId);

    /* deferred 版：clock 抓 enter/exit 时间戳(in-band)，攒批打印（不每事件立即打） */
    struct timespec __wt0, __wt1;
    (void)clock_gettime(CLOCK_REALTIME, &__wt0);
    ret = RaHandle(&gHdcAsync[chipId].opSec, recvBuf, recvLen, (char **)&sendBuf, &sendLen, &closeSession);
    (void)clock_gettime(CLOCK_REALTIME, &__wt1);
    long long __wtEn = (long long)__wt0.tv_sec * 1000000000LL + (long long)__wt0.tv_nsec;
    long long __wtEx = (long long)__wt1.tv_sec * 1000000000LL + (long long)__wt1.tv_nsec;
    DiagLog("[WorkerTask] reqId=%u opcode=%u enter=%lldns exit=%lldns\n",
            recvMsgHead->asyncReqId, opcode, __wtEn, __wtEx);

    if (ret != 0) {
        hccp_err("ra_handle failed, ret:%d", ret);
        goto out;
    }

    /* async 路径: SOCK_SEND/SOCK_RECV/WAIT_SOCKET_READY 返回 EAGAIN 时, 不给 host 响应, 而是 re-queue 重试。
       sync 路径(RecvHandleSendPkt)照旧返回 EAGAIN 给 host。
       检查 sendBuf 里的 opResult(MsgHead.ret) 是否为 -EAGAIN。 */
    if (sendBuf != NULL) {
        struct MsgHead *respHead = (struct MsgHead *)sendBuf;
        if ((opcode == RA_RS_SOCKET_SEND || opcode == RA_RS_SOCKET_RECV ||
             opcode == RA_RS_WAIT_SOCKET_READY) && respHead->ret == -EAGAIN) {
            free(sendBuf);
            sendBuf = NULL;
            void *newBuf = malloc(recvLen);
            if (newBuf == NULL) {
                hccp_err("re-queue malloc failed, opcode=%u", opcode);
                goto out;
            }
            (void)memcpy_s(newBuf, recvLen, recvBuf, recvLen);
            RaHdcPoolAddTask(gHdcAsync[chipId].pool, RaHdcHandleSendPkt, chipId, newBuf, recvLen);
            return 0;
        }
    }

    ret = RaHdcAsyncSendPkt(&gHdcAsync[chipId], chipId, sendBuf, sendLen);
    if (ret != 0) {
        hccp_err("send_pkt failed, ret:%d", ret);
        goto err;
    }

err:
    free(sendBuf);
    sendBuf = NULL;
out:
    return ret;
}

STATIC void RaAsyncHandlePkt(unsigned int chipId, void *recvBuf, unsigned int recvLen)
{
    struct MsgHead *recvMsgHead = (struct MsgHead *)recvBuf;
    bool closeSession = false;

    // [RecvTask] 接收线程收到包的时刻（入队 worker 之前）；deferred 版攒批打印
    if (recvLen >= sizeof(struct MsgHead)) {
        struct timespec __rv;
        (void)clock_gettime(CLOCK_REALTIME, &__rv);
        long long __rvNs = (long long)__rv.tv_sec * 1000000000LL + (long long)__rv.tv_nsec;
        DiagLog("[RecvTask] reqId=%u opcode=%u ts=%lldns\n",
                recvMsgHead->asyncReqId, recvMsgHead->opcode, __rvNs);
    }

    // should handle RA_RS_HDC_SESSION_CLOSE on recv thread
    if (recvLen < sizeof(struct MsgHead) || recvMsgHead->opcode == RA_RS_HDC_SESSION_CLOSE) {
        closeSession = true;
    }
    if (closeSession) {
        (void)RaHdcHandleSendPkt(chipId, recvBuf, recvLen);
        RA_PTHREAD_MUTEX_LOCK(&gHdcAsyncInitPara.mutex);
        gHdcAsyncInitPara.connectStatus = HDC_UNCONNECTED;
        RA_PTHREAD_MUTEX_UNLOCK(&gHdcAsyncInitPara.mutex);
        return;
    }

    // handle other opcode: generate task and process the msg with work thread
    RaHdcPoolAddTask(gHdcAsync[chipId].pool, RaHdcHandleSendPkt, chipId, recvBuf, recvLen);
}

STATIC void *RaAsyncPthread(void *arg)
{
    unsigned int chipId = gHdcAsyncInitPara.chipId;
    unsigned int recvLen = 0;
    void *recvBuf = NULL;
    int ret;

    ret = pthread_detach(pthread_self());
    CHK_PRT_RETURN(ret != 0, hccp_err("pthread detach failed ret %d", ret), NULL);

    (void)prctl(PR_SET_NAME, (unsigned long)"hccp_ra_async");

    RA_PTHREAD_MUTEX_LOCK(&gHdcAsyncInitPara.mutex);
    gHdcAsyncInitPara.threadStatus = THREAD_RUNNING;
    RA_PTHREAD_MUTEX_UNLOCK(&gHdcAsyncInitPara.mutex);

    RsGetCurTime(&gRaAsyncThreadInfo.lastCheckTime);
    ret = strncpy_s((char *)gRaAsyncThreadInfo.pthreadName, sizeof(gRaAsyncThreadInfo.pthreadName),
        "ra_async_thread", strlen("ra_async_thread"));
    CHK_PRT_RETURN(ret != 0, hccp_err("strncpy_s pthread name failed, ret[%d]", ret), NULL);

    hccp_run_info("pthread[%s] is alive!", gRaAsyncThreadInfo.pthreadName);
    while (1) {
        if (gHdcAsyncInitPara.threadStatus == THREAD_DESTROYING) {
            break;
        }

        if (gHdcAsyncInitPara.connectStatus != HDC_CONNECTED) {
            usleep(THREAD_SLEEP_TIME);
            continue;
        }
        RsHeartbeatAlivePrint(&gRaAsyncThreadInfo);
        // recv msg from hdc, alloc recv_buf in ra_async_pthread, free in work_pthread
        ret = RaHdcAsyncRecvPkt(&gHdcAsync[chipId], chipId, &recvBuf, &recvLen);
        if (ret != 0) {
            hccp_err("ra_hdc_async_recv_pkt failed, ret:%d chipId:%u", ret, chipId);
            break;
        }

        RaAsyncHandlePkt(chipId, recvBuf, recvLen);
    }

    hccp_info("thread [%d] is out, cleaning resources", getpid());
    DiagFlush();  /* 退出前把攒批缓冲里剩余的诊断打出来 */
    RA_PTHREAD_MUTEX_LOCK(&gHdcAsyncInitPara.mutex);
    gHdcAsyncInitPara.threadStatus = THREAD_HALT;
    RA_PTHREAD_MUTEX_UNLOCK(&gHdcAsyncInitPara.mutex);
    RA_PTHREAD_MUTEX_LOCK(&gHdcAsync[chipId].sendMutex);
    RaHdcCloseSession(&gHdcAsync[chipId].hdcSession);
    RA_PTHREAD_MUTEX_UNLOCK(&gHdcAsync[chipId].sendMutex);
    return NULL;
}

STATIC void RaHwAsyncHdcInit(void *arg)
{
    unsigned int chipId = gHdcAsyncInitPara.chipId;
    pthread_t tidp;
    int ret;

    ret = pthread_detach(pthread_self());
    if (ret != 0) {
        hccp_err("pthread detach failed chip_id(%u), ret %d", chipId, ret);
        return;
    }

    (void)prctl(PR_SET_NAME, (unsigned long)"hccp_hw_async");

    hccp_info("chip_id(%u)", chipId);
    gHdcAsyncInitPara.hdcFlag = 1;

    ret = pthread_create(&tidp, NULL, (void *)RaAsyncPthread, NULL);
    if (ret != 0) {
        hccp_err("Create pthread failed, chipId(%u), ret(%d) ", chipId, ret);
        return;
    }

    while (1) {
        if (gHdcAsyncInitPara.connectStatus != HDC_UNCONNECTED) {
            usleep(HDC_ACCEPT_SLEEP_TIME);
            continue;
        }
        ret = RaHdcSessionAccept(chipId, &gHdcAsync[chipId].hdcSession, (int)gHdcAsyncInitPara.hostTgid);
        if (ret != 0) {
            gHdcAsyncInitPara.hdcFlag = 0;
            return;
        }
        // should continue to accept: host_tgid != g_hdc_async_init_para.host_tgid
        if (ret == 0 && gHdcAsync[chipId].hdcSession == NULL) {
            continue;
        }

        RA_PTHREAD_MUTEX_LOCK(&gHdcAsyncInitPara.mutex);
        gHdcAsyncInitPara.connectStatus = HDC_CONNECTED;
        RA_PTHREAD_MUTEX_UNLOCK(&gHdcAsyncInitPara.mutex);
        return;
    }
}

void RaHwAsyncDeinit(void)
{
   pthread_mutex_destroy(&gHdcAsync[gHdcAsyncInitPara.chipId].sendMutex);
   pthread_mutex_destroy(&gHdcAsyncInitPara.mutex);
}

int RaRsAsyncHdcSessionConnect(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen)
{
    union OpAsyncHdcConnectData *asyncData = NULL;
    int timeout = RA_THREAD_TRY_TIME;
    unsigned int phyId = 0;
    pthread_t tidp;
    int ret;

    HCCP_CHECK_PARAM_LEN_RET_HOST(sizeof(union OpAsyncHdcConnectData), sizeof(struct MsgHead), rcvBufLen,
        opResult);
    asyncData = (union OpAsyncHdcConnectData *)(inBuf + sizeof(struct MsgHead));
    HCCP_CHECK_PARAM_LEN_RET_HOST(asyncData->txData.queueSize, 0, MAX_POOL_QUEUE_SIZE, opResult);
    HCCP_CHECK_PARAM_LEN_RET_HOST(asyncData->txData.threadNum, 0, MAX_POOL_THREAD_NUM, opResult);

    phyId = gHdcAsyncInitPara.chipId;
    gHdcAsync[phyId].pool = RaHdcPoolCreate(asyncData->txData.queueSize, asyncData->txData.threadNum);
    if (gHdcAsync[phyId].pool == NULL) {
        hccp_err("ra_hdc_pool_create failed, queueSize:%u threadNum:%u phyId:%u",
            asyncData->txData.queueSize, asyncData->txData.threadNum, asyncData->txData.phyId);
        *opResult = -ESYSFUNC;
        return 0;
    }

    ret = pthread_create(&tidp, NULL, (void *)RaHwAsyncHdcInit, NULL);
    if (ret != 0) {
        hccp_err("Create pthread failed, ret(%d)", ret);
        *opResult = -ESYSFUNC;
        RaHdcPoolDestroy(gHdcAsync[phyId].pool);
        gHdcAsync[phyId].pool = NULL;
        return 0;
    }

    // will block until time out: RA_THREAD_TRY_TIME * RA_THREAD_SLEEP_TIME us
    while (gHdcAsyncInitPara.hdcFlag != 1 && timeout > 0) {
        usleep(RA_THREAD_SLEEP_TIME);
        timeout--;
    }

    if (gHdcAsyncInitPara.hdcFlag == 0 || timeout <= 0) {
        hccp_err("HDC server thread create timeout, flag %d, timeout %d", gHdcAsyncInitPara.hdcFlag, timeout);
        *opResult = -ESRCH;
        RaHdcPoolDestroy(gHdcAsync[phyId].pool);
        gHdcAsync[phyId].pool = NULL;
        return 0;
    }

    *opResult = 0;
    return 0;
}

int RaRsAsyncHdcSessionClose(char *inBuf, char *outBuf, int *outLen, int *opResult, int rcvBufLen)
{
    int tryAgain = HDC_TRY_TIME;
    unsigned int phyId = 0;

    HCCP_CHECK_PARAM_LEN_RET_HOST(sizeof(union OpAsyncHdcCloseData), sizeof(struct MsgHead), rcvBufLen,
        opResult);

    RA_PTHREAD_MUTEX_LOCK(&gHdcAsyncInitPara.mutex);
    gHdcAsyncInitPara.threadStatus = THREAD_DESTROYING;
    RA_PTHREAD_MUTEX_UNLOCK(&gHdcAsyncInitPara.mutex);

    while ((gHdcAsyncInitPara.threadStatus != THREAD_HALT) && tryAgain != 0) {
        usleep(HDC_USLEEP_TIME);
        tryAgain--;
    }

    if (tryAgain <= 0) {
        hccp_warn("hdc async message thread quit timeout");
    }

    phyId = gHdcAsyncInitPara.chipId;
    RaHdcPoolDestroy(gHdcAsync[phyId].pool);
    gHdcAsync[phyId].pool = NULL;
    *opResult = 0;
    return 0;
}
