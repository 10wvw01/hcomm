/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hccp_system_test_base.h"
#include "hccp.h"
#include "hccp_ctx.h"               /* RaCtx* 北向接口 + CtxInitCfg/CqInfoT/MrRegInfoT/QpCreateAttr/QpImportInfoT/MrImportInfoT 等 */
#include "hccp_ctx_data_plane.h"    /* RaBatchSendWr / RaCtxUpdateCi + SendWrData/SendWrResp/WrSgeList/RaUbOpcode */
#include "hccp_tp.h"                /* TransportModeT (CONN_RM) */
#include "hccp_shm_infra.h"         /* hccp_shm_alloc/free (固定 VA 池 = 仿真 device 分配器, Wave2 seg_d1_fix approach-B) */
// urma_api.h 含 zero-size 灵活数组成员(seg_list[0]), test_case 以 -pedantic -Werror 编译,
// 需在引入头时局部关闭 -Wpedantic, 避免头本身触发 ISO C++ 禁止零长数组错误。
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#include <urma/urma_api.h>
#pragma GCC diagnostic pop
#include <unordered_map>

/* urma 桩共享内存收发缓冲区分配: host/device 经固定 VA 共享, 使跨进程 memcpy 合法。
 * 详见 stub/urma.c hccp_test_alloc_shm_buf。 */
extern "C" void *hccp_test_alloc_shm_buf(void);

/* RaSocket 收发兜底重试: 设备端 socket 为非阻塞(O_NONBLOCK + MSG_DONTWAIT), 无数据时 recv 返回
   EAGAIN 映射错误码(非 0)。RaSocketSend/Recv 成功返回 0 并填字节数(必 >0), 失败返回非 0 错误码。
   对非 0 重试至超时(~5s), 兼顾瞬时 EAGAIN(等对端数据)与致命错误(超时后以最后错误码失败)。
   每次成功收发(有进度)重置重试计数, 避免长流被误判超时。*/
static int RaSocketSendAll(const void *fd, const void *data, unsigned long long size)
{
    unsigned long long left = size, s = 0;
    const char *p = (const char *)data;
    for (int retry = 0; left > 0; ) {
        int ret = RaSocketSend(fd, p, left, &s);
        if (ret == 0) { left -= s; p += s; retry = 0; continue; }
        if (++retry > 5000) return ret;   /* ~5s 超时 */
        usleep(1000);
    }
    return 0;
}

static int RaSocketRecvAll(const void *fd, void *data, unsigned long long size)
{
    unsigned long long left = size, s = 0;
    char *p = (char *)data;
    for (int retry = 0; left > 0; ) {
        int ret = RaSocketRecv(fd, p, left, &s);
        if (ret == 0) { left -= s; p += s; retry = 0; continue; }
        if (++retry > 5000) return ret;   /* ~5s 超时 */
        usleep(1000);
    }
    return 0;
}

class HccpSystemTest : public HccpSystemTestBase {

};

TEST_F(HccpSystemTest, HelloWord)
{
    const std::vector<int> test_phyids = {60};

    RunTests(test_phyids, [](int phyid)->int {
        TEST_LOG_INFO(phyid, "hello world!");
        return 0;
    });
}

TEST_F(HccpSystemTest, MultiHostTlsTest)
{
    const std::vector<int> test_phyids = {1,5};

    RunTests(test_phyids, [](int phyid)->int {
        TEST_LOG_INFO(phyid, "Running RaInit...");
        RaInitConfig config;
        config.phyId = phyid;
        config.nicPosition = 1;
        config.hdcType = 18;
        config.enableHdcAsync = false;
        int ret = RaInit(&config);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaInit failed ret=%d", ret);
            return ret;
        }
        bool tls_enable = false;
        RaInfo info{.mode = 1, .phyId = phyid};

        TEST_LOG_INFO(phyid, "Running RaGetTlsEnable...");
        ret = RaGetTlsEnable(&info, &tls_enable);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaGetTlsEnable failed ret=%d", ret);
            RaDeinit(&config);
        }
        ret = RaDeinit(&config);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaDeinit failed ret=%d", ret);
            return ret;
        }

        TEST_LOG_INFO(phyid, "TLS enable result: %d", tls_enable);
        return ret;
    });
}


TEST_F(HccpSystemTest, d2dSocketSendRecv)
{
    struct TestConfig {
        struct RaInitConfig config;
        struct SocketInitInfoT socketInit;
    };

    std::unordered_map<int, TestConfig> config_map = {
        std::pair<int, TestConfig>{1, {{1, 1, 18, false},{{1, AF_INET, 16777343}, 4}}},
        std::pair<int, TestConfig>{5, {{5, 1, 18, false},{{5, AF_INET, 16777343}, 4}}}
    };

    const std::vector<int> test_phyids = {1,5};

    RunTests(test_phyids, [&](int phyid)->int {
        TEST_LOG_INFO(phyid, "Running RaInit...");
        char sendBufServer[] = "Hello HCCP sever!";
        char sendBufClient[] = "Hello HCCP client!";
        char recvBuf[256] = {0};  // 接收缓冲区清零（关键）

        unsigned long long bufLenServer = sizeof(sendBufServer);
        unsigned long long bufLenClient = sizeof(sendBufClient);
        unsigned long long leftSize = 0;
        unsigned long long sentSize = 0;
        unsigned long long recvSize = 0;
                unsigned int num = 0;
        char *buf = NULL;
        int ret = RaInit(&(config_map[phyid].config));
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaInit failed ret=%d", ret);
            return ret;
        }
        void *socketHandle = NULL;

        ret = RaSocketInitV1(config_map[phyid].config.nicPosition, config_map[phyid].socketInit, &socketHandle);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaSocketInitV1 failed ret=%d", ret);
            goto err;
        }

        struct SocketListenInfoT serverSocket;
        serverSocket.socketHandle = socketHandle;
        serverSocket.port = 15666;
        if(phyid == 1) {
            ret = RaSocketListenStart(&serverSocket, 1);
            if (ret != 0) {
                TEST_LOG_ERROR(phyid, "RaSocketInitV1 failed ret=%d", ret);
                goto err;
            }
        }

        struct SocketWlistInfoT whiteList;
        whiteList.remoteIp.addr.s_addr = 16777343;
        whiteList.connLimit = 1;
        sprintf(whiteList.tag, "HELLO WORD!");
        ret = RaSocketWhiteListAdd(socketHandle, &whiteList, 1);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaSocketWhiteListAdd failed ret=%d", ret);
            goto err;
        }

        struct SocketConnectInfoT conn;
        conn.socketHandle = socketHandle;
        conn.port = 15666;
        sprintf(conn.tag, "HELLO WORD!");
        conn.remoteIp.addr.s_addr = 16777343;
        

        struct SocketInfoT sock;
        sock.socketHandle = socketHandle;
        sock.remoteIp.addr.s_addr = 16777343;
        sock.fdHandle = NULL;
        sprintf(sock.tag, "HELLO WORD!");
        
        if(phyid == 5) {
            ret = RaSocketBatchConnect(&conn, 1);
            if (ret != 0) {
                TEST_LOG_ERROR(phyid, "RaSocketBatchConnect failed ret=%d", ret);
                goto err;
            }
            while(num<=0) {
                ret = RaGetSockets(1, &sock, 1, &num);
            }
            if (ret != 0) {
                TEST_LOG_ERROR(phyid, "RaGetSockets failed ret=%d", ret);
                goto err;
            }
        }
        if(phyid==1) {
            while(num<=0) {
                ret = RaGetSockets(0, &sock, 1, &num);
                usleep(100000);
            }
            if (ret != 0) {
                TEST_LOG_ERROR(phyid, "RaGetSockets failed ret=%d", ret);
                goto err;
            }
        }

        if(phyid == 1) { // ======== 服务端逻辑 ========
            // 1. 循环发送：把 sendBuf 完整发出去
            leftSize = bufLenServer;
            buf = sendBufServer;
            if(sock.fdHandle == NULL) {
            }
            while(leftSize > 0) {
                RaSocketSend(sock.fdHandle, buf, leftSize, &sentSize);
                leftSize -= sentSize;
                buf += sentSize;
            }
            printf("[Server] 发送数据：%s\n", sendBufServer);
            // 2. 循环接收：接收客户端发回来的数据（存入 recvBuf）
            leftSize = bufLenClient;  // 期望接收和发送一样长的数据
            buf = recvBuf;      // 指向接收缓冲区
            while(leftSize > 0) {
                RaSocketRecv(sock.fdHandle, buf, leftSize, &recvSize);
                leftSize -= recvSize;
                buf += recvSize;
            }
            // 打印收到的内容
            printf("[Server] 收到客户端数据：%s\n", recvBuf);
        }

        if(phyid == 5) { // ======== 客户端逻辑 ========
            // 1. 循环接收：先接收服务端发来的数据
            leftSize = bufLenServer;
            buf = recvBuf;
            if(sock.fdHandle == NULL) {
            }
            while(leftSize > 0) {
                RaSocketRecv(sock.fdHandle, buf, leftSize, &recvSize);
                leftSize -= recvSize;
                buf += recvSize;
            }
            printf("[Client] 收到服务端数据：%s\n", recvBuf);

            // 2. 循环发送：把自己的 sendBuf 发回给服务端（互相收发）
            leftSize = bufLenClient;
            buf = sendBufClient;
            while(leftSize > 0) {
                RaSocketSend(sock.fdHandle, buf, leftSize, &sentSize);
                leftSize -= sentSize;
                buf += sentSize;
            }
            printf("[Client] 发送数据：%s\n", sendBufClient);
        }
        ret = RaDeinit(&(config_map[phyid].config));
        return ret;

    err:
        RaDeinit(&(config_map[phyid].config));
        return ret;
    });
}

TEST_F(HccpSystemTest, d2dRdmaSendRecv)
{
    struct TestConfig {
        struct RaInitConfig config;
        struct SocketInitInfoT socketInit;
    };

    std::unordered_map<int, TestConfig> config_map = {
        std::pair<int, TestConfig>{1, {{1, 1, 18, false},{{1, AF_INET, 16777343}, 4}}},
        std::pair<int, TestConfig>{5, {{5, 1, 18, false},{{5, AF_INET, 16777343}, 4}}}
    };

    const std::vector<int> test_phyids = {1, 5};

    RunTests(test_phyids, [&](int phyid)->int {
        setvbuf(stdout, NULL, _IONBF, 0);  // fork 子进程 stdout 为管道, 取消缓冲防止 _exit 丢日志
        TEST_LOG_INFO(phyid, "Running RaInit...");
        char sendBufServer[] = "Hello HCCP sever!";
        char sendBufClient[] = "Hello HCCP client!";
        char recvBuf[256] = {0};  // 接收缓冲区清零（关键）

        unsigned long long bufLenServer = sizeof(sendBufServer);
        unsigned long long bufLenClient = sizeof(sendBufClient);
        unsigned long long leftSize = 0;
        unsigned long long sentSize = 0;
        unsigned long long recvSize = 0;
                unsigned int num = 0;
        char *buf = NULL;
        int ret = RaInit(&(config_map[phyid].config));
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaInit failed ret=%d", ret);
            return ret;
        }
        void *socketHandle = NULL;

        ret = RaSocketInitV1(config_map[phyid].config.nicPosition, config_map[phyid].socketInit, &socketHandle);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaSocketInitV1 failed ret=%d", ret);
            // goto err;
        }

        struct SocketListenInfoT serverSocket;
        serverSocket.socketHandle = socketHandle;
        serverSocket.port = 15666;
        if(phyid == 1) {
            ret = RaSocketListenStart(&serverSocket, 1);
            if (ret != 0) {
                TEST_LOG_ERROR(phyid, "RaSocketInitV1 failed ret=%d", ret);
                // goto err;
            }
        }

        struct SocketWlistInfoT whiteList;
        whiteList.remoteIp.addr.s_addr = 16777343;
        whiteList.connLimit = 1;
        sprintf(whiteList.tag, "HELLO WORD!");
        ret = RaSocketWhiteListAdd(socketHandle, &whiteList, 1);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaSocketWhiteListAdd failed ret=%d", ret);
            // goto err;
        }

        struct SocketConnectInfoT conn;
        conn.socketHandle = socketHandle;
        conn.port = 15666;
        sprintf(conn.tag, "HELLO WORD!");
        conn.remoteIp.addr.s_addr = 16777343;
        

        struct SocketInfoT sock;
        sock.socketHandle = socketHandle;
        sock.remoteIp.addr.s_addr = 16777343;
        sock.fdHandle = NULL;
        sprintf(sock.tag, "HELLO WORD!");
        
        if(phyid == 5) {
            ret = RaSocketBatchConnect(&conn, 1);
            if (ret != 0) {
                TEST_LOG_ERROR(phyid, "RaSocketBatchConnect failed ret=%d", ret);
                // goto err;
            }
            while(num<=0) {
                ret = RaGetSockets(1, &sock, 1, &num);
            }
            if (ret != 0) {
                TEST_LOG_ERROR(phyid, "RaGetSockets failed ret=%d", ret);
                // goto err;
            }
        }
        if(phyid==1) {
            while(num<=0) {
                ret = RaGetSockets(0, &sock, 1, &num);
                usleep(100000);
            }
            if (ret != 0) {
                TEST_LOG_ERROR(phyid, "RaGetSockets failed ret=%d", ret);
                // goto err;
            }
        }

        if(phyid == 1) { // ======== 服务端逻辑 ========
            // 1. 循环发送：把 sendBuf 完整发出去
            leftSize = bufLenServer;
            buf = sendBufServer;
            if(sock.fdHandle == NULL) {
            }
            while(leftSize > 0) {
                RaSocketSend(sock.fdHandle, buf, leftSize, &sentSize);
                leftSize -= sentSize;
                buf += sentSize;
            }
            printf("[Server] 发送数据：%s\n", sendBufServer);
            // 2. 循环接收：接收客户端发回来的数据（存入 recvBuf）
            leftSize = bufLenClient;  // 期望接收和发送一样长的数据
            buf = recvBuf;      // 指向接收缓冲区
            while(leftSize > 0) {
                RaSocketRecv(sock.fdHandle, buf, leftSize, &recvSize);
                leftSize -= recvSize;
                buf += recvSize;
            }
            // 打印收到的内容
            printf("[Server] 收到客户端数据：%s\n", recvBuf);
        }

        if(phyid == 5) { // ======== 客户端逻辑 ========
            // 1. 循环接收：先接收服务端发来的数据
            leftSize = bufLenServer;
            buf = recvBuf;
            if(sock.fdHandle == NULL) {
            }
            while(leftSize > 0) {
                RaSocketRecv(sock.fdHandle, buf, leftSize, &recvSize);
                leftSize -= recvSize;
                buf += recvSize;
            }
            printf("[Client] 收到服务端数据：%s\n", recvBuf);

            // 2. 循环发送：把自己的 sendBuf 发回给服务端（互相收发）
            leftSize = bufLenClient;
            buf = sendBufClient;
            while(leftSize > 0) {
                RaSocketSend(sock.fdHandle, buf, leftSize, &sentSize);
                leftSize -= sentSize;
                buf += sentSize;
            }
            printf("[Client] 发送数据：%s\n", sendBufClient);
        }

        int mode = 1;
        unsigned int notifyType = 1;
        rdev rdevInfo;
        void *rdmaHandle = NULL;
        rdevInfo.family = AF_INET;
        rdevInfo.localIp.addr.s_addr = 16777343;
        rdevInfo.phyId = phyid;
        ret = RaRdevInit(mode, notifyType, rdevInfo, &rdmaHandle);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaRdevInit failed ret=%d", ret);
            RaDeinit(&(config_map[phyid].config));
            return ret;
        }
        void *qpHandle = NULL;
        unsigned long long notify_size = 0;
        unsigned long long notify_base_va = 0;
        /* qpMode=RA_RS_OP_QP_MODE(2): verbs 收发(RaSendWrVerbs/RaRecvWrVerbs/RaPollCq)仅 op 模式走 lite 数据面 */
        ret = RaQpCreate(rdmaHandle, 0, 2, &qpHandle);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaQpCreate failed ret=%d", ret);
            RaDeinit(&(config_map[phyid].config));
            return ret;
        }
        ret = RaGetNotifyBaseAddr(rdmaHandle, &notify_base_va, &notify_size);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaGetNotifyBaseAddr failed ret=%d", ret);
            RaDeinit(&(config_map[phyid].config));
            return ret;
        }
        struct MrInfoT mrInfo = {0};
        struct MrInfoT mrInfo_notify = {0};
        unsigned int mLen = 256;
        void *p_data = malloc(mLen);
        mrInfo = {
            .addr = p_data,
            .size = mLen,
        };
        void *p_notify = malloc(mLen);
        mrInfo_notify = {
            .addr = p_notify,
            .size = mLen,
        };
        ret = RaMrReg(qpHandle, &mrInfo);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaMrReg failed ret=%d", ret);
            RaDeinit(&(config_map[phyid].config));
            return ret;
        }
        ret = RaQpConnectAsync(qpHandle, sock.fdHandle);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaMrReg failed ret=%d", ret);
            RaDeinit(&(config_map[phyid].config));
            return ret;
        }
        int qp_status = -1;
        usleep(1000000);
        do {
            ret = RaGetQpStatus(qpHandle, &qp_status);
            if(qp_status != -1) break;
            usleep(100000);
        }while(1);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaGetQpStatus failed ret=%d", ret);
            RaDeinit(&(config_map[phyid].config));
            return ret;
        }
        TEST_LOG_INFO(phyid, "QP connected, qp_status=%d pid=%d", qp_status, getpid());

        /* ============ RDMA 收发段 (双向: 两进程互发) ============ */
        char rdmaSend[64];
        char rdmaRecv[64] = {0};
        snprintf(rdmaSend, sizeof(rdmaSend), "RDMA from phyId %d", phyid);
        unsigned long long sendLen = (unsigned long long)(strlen(rdmaSend) + 1);

        /* 收发缓冲各注册 MR (RaMrReg 回填 lkey/rkey) */
        struct MrInfoT sendMr = {0};
        struct MrInfoT recvMr = {0};
        sendMr.addr = rdmaSend;
        sendMr.size = sizeof(rdmaSend);
        recvMr.addr = rdmaRecv;
        recvMr.size = sizeof(rdmaRecv);
        ret = RaMrReg(qpHandle, &sendMr);
        TEST_LOG_INFO(phyid, "RaMrReg send ret=%d lkey=%u rkey=%u", ret, sendMr.lkey, sendMr.rkey);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaMrReg send failed ret=%d", ret);
            RaDeinit(&(config_map[phyid].config));
            return ret;
        }
        ret = RaMrReg(qpHandle, &recvMr);
        TEST_LOG_INFO(phyid, "RaMrReg recv ret=%d lkey=%u rkey=%u", ret, recvMr.lkey, recvMr.rkey);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaMrReg recv failed ret=%d", ret);
            RaDeinit(&(config_map[phyid].config));
            return ret;
        }

        /* ① 收方先预投 1 个 recv WR */
        struct SgList recvSg;
        recvSg.addr = (uint64_t)(uintptr_t)rdmaRecv;
        recvSg.len = sizeof(rdmaRecv);
        recvSg.lkey = recvMr.lkey;
        struct RecvWrVerbs recvWr;
        recvWr.wrId = 0xA1;
        recvWr.sgList = &recvSg;
        recvWr.numSge = 1;
        ret = RaRecvWrVerbs(qpHandle, &recvWr);
        TEST_LOG_INFO(phyid, "RaRecvWrVerbs ret=%d", ret);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaRecvWrVerbs failed ret=%d (lite 数据面未启用?)", ret);
            RaDeinit(&(config_map[phyid].config));
            return ret;
        }

        /* ② 发方发送本进程数据 (opcode=RA_WR_SEND=2, sendFlags=RA_SEND_SIGNALED=2) */
        struct SgList sendSg;
        sendSg.addr = (uint64_t)(uintptr_t)rdmaSend;
        sendSg.len = (uint32_t)sendLen;
        sendSg.lkey = sendMr.lkey;
        struct SendWrVerbs sendWr;
        memset(&sendWr, 0, sizeof(sendWr));
        sendWr.wrId = 0xB2;
        sendWr.sgList = &sendSg;
        sendWr.numSge = 1;
        sendWr.opcode = 2;       /* RA_WR_SEND */
        sendWr.sendFlags = 2;    /* RA_SEND_SIGNALED */
        sendWr.immData = 0;
        sendWr.remoteAddr = 0;
        sendWr.rkey = 0;
        struct SendWrRsp sendRsp;
        memset(&sendRsp, 0, sizeof(sendRsp));
        ret = RaSendWrVerbs(qpHandle, &sendWr, &sendRsp);
        TEST_LOG_INFO(phyid, "RaSendWrVerbs ret=%d", ret);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaSendWrVerbs failed ret=%d (lite 数据面未启用?)", ret);
            RaDeinit(&(config_map[phyid].config));
            return ret;
        }

        /* ③ 轮询 send CQ 直到 SEND 完成 (有界重试, 避免双进程挂起) */
        /* wc 实参为 rdma_lite_wc_v2: status@8(4B), opcode@12(4B), byte_len@20(4B) */
        unsigned char swc[64] = {0};
        int n = 0;
        for (int i = 0; i < 5000; i++) {
            n = RaPollCq(qpHandle, true, 1, swc);
            if (n > 0) break;
            usleep(1000);
        }
        uint32_t sOpcode = *(uint32_t *)(swc + 12);
        uint32_t sStatus = *(uint32_t *)(swc + 8);
        TEST_LOG_INFO(phyid, "poll sendCq n=%d opcode=%u status=%u", n, sOpcode, sStatus);
        if (n <= 0) {
            TEST_LOG_ERROR(phyid, "poll sendCq timeout (无 SEND 完成)");
            RaDeinit(&(config_map[phyid].config));
            return -1;
        }

        /* ④ 轮询 recv CQ 直到 RECV 完成 (有界重试) */
        unsigned char rwc[64] = {0};
        n = 0;
        for (int i = 0; i < 5000; i++) {
            n = RaPollCq(qpHandle, false, 1, rwc);
            if (n > 0) break;
            usleep(1000);
        }
        uint32_t rOpcode = *(uint32_t *)(rwc + 12);
        uint32_t rStatus = *(uint32_t *)(rwc + 8);
        uint32_t rByteLen = *(uint32_t *)(rwc + 20);
        TEST_LOG_INFO(phyid, "poll recvCq n=%d opcode=%u status=%u byte_len=%u", n, rOpcode, rStatus, rByteLen);
        if (n <= 0) {
            TEST_LOG_ERROR(phyid, "poll recvCq timeout (无 RECV 完成)");
            RaDeinit(&(config_map[phyid].config));
            return -1;
        }

        /* ⑤ memcmp 校验: 收方数据应与对端发送数据一致 */
        const char *expected = (phyid == 1) ? "RDMA from phyId 5" : "RDMA from phyId 1";
        if (memcmp(rdmaRecv, expected, strlen(expected) + 1) != 0) {
            TEST_LOG_ERROR(phyid, "RDMA memcmp FAIL exp=%s act=%s", expected, rdmaRecv);
            RaDeinit(&(config_map[phyid].config));
            return -1;
        }
        TEST_LOG_INFO(phyid, "RDMA memcmp PASS: recv=%s", rdmaRecv);

        ret = RaDeinit(&(config_map[phyid].config));
        return ret;

    err:
        RaDeinit(&(config_map[phyid].config));
        return ret;
    });
}


/*
 * d2dUbSendRecv — UB 收发首用例(v2, 走 RaCtx* 北向接口)
 *
 * 纠正上一版 d2dUrmaSendRecv 直接调 urma_* 的错误: 本用例走 hccp RaCtx* 北向接口,
 * 由 rdma_agent 经 HDC 路径路由到 liburma.so 桩南向(urma_user_ctl/jetty 族)。
 * 双向 phyid 1/5 各发一轮, memcmp 校验, 风格对标 d2dRdmaSendRecv(RunTests + RaSocket 会合)。
 *
 * 调用序列(对标 Wave1 契约 §4.4, HDC 路径):
 *   RaInit(初始化HDC通道, 必须! 否则 RaCtx* 调不到 device)
 *   → RaCtxInit(NETWORK_OFFLINE → 选 gRaHdcCtxOps)
 *   → RaCtxCqCreate(send/recv cq) → RaCtxLmemRegister(send/recv buf)
 *   → RaCtxQpCreate(jettyId=1000+phyid) → [RaSocket 交换 QpKey/MemKey]
 *   → RaCtxQpImport → RaCtxQpBind → RaCtxRmemImport
 *   → RaBatchSendWr(WRITE) → RaCtxUpdateCi → [barrier + drain] → memcmp → RaDeinit
 *
 * 严禁直接调 urma 南向原语(验收 grep 核查: 用例不得出现 urma_ 前缀的 init/create/send/recv/poll 直接调用)。
 */
TEST_F(HccpSystemTest, d2dUbSendRecv)
{
    struct TestConfig {
        struct RaInitConfig config;
        struct SocketInitInfoT socketInit;
    };

    std::unordered_map<int, TestConfig> config_map = {
        std::pair<int, TestConfig>{1, {{1, 1, 18, false}, {{1, AF_INET, 16777343}, 4}}},
        std::pair<int, TestConfig>{5, {{5, 1, 18, false}, {{5, AF_INET, 16777343}, 4}}}
    };

    const std::vector<int> test_phyids = {1, 5};
    const unsigned short rendezvousPort = 15667;  // 区别于 d2dRdmaSendRecv 的 15666

    RunTests(test_phyids, [&](int phyid)->int {
        setvbuf(stdout, NULL, _IONBF, 0);  // fork 子进程 stdout 为管道, 取消缓冲防 _exit 丢日志
        TEST_LOG_INFO(phyid, "d2dUbSendRecv start, pid=%d", getpid());

        /* 资源句柄前置声明(均置 NULL/0), 配合 goto 闭环链, 避免跨越带初值声明(C++ 合法性) */
        int ret = 0;
        void *socketHandle = NULL;
        struct SocketInfoT sock;
        memset(&sock, 0, sizeof(sock));
        void *ctxHandle = NULL;
        void *sendCq = NULL;
        void *recvCq = NULL;
        void *sendLmemHandle = NULL;
        void *recvLmemHandle = NULL;
        void *qpHandle = NULL;
        void *remQpHandle = NULL;
        void *rmemHandle = NULL;
        unsigned int num = 0;
        unsigned int completeNum = 0;
        const char *expected = NULL;

        /* ★ Wave2 (seg_d1_fix) approach-B: 块① seg buffer 由用例自行从仿真 device 分配器
         * (固定 VA 池 hccp_shm_alloc) 分配, 经 RaCtxLmemRegister (urma_register_seg →
         * hccp_seg_register) 登记; register 尊重 caller va (seg_cfg->va=mem.addr), 不再内部 alloc
         * (消除 D1)。sendBuf/recvBuf == in.mem.addr == register 后 ubva.va (host/device 同址固定 VA 池)。
         * cleanup (含 err_deinit 错误路径) 由用例 hccp_shm_free 回收池槽位; unregister 不 free。 */
        char *sendBuf = NULL;
        char *recvBuf = NULL;
        unsigned long long sendLen = 0;

        /* ===== 0. RaInit(初始化 HDC 通道, 必须! 否则 RaCtx* 调不到 device) =====
         * 设备 HDC 监听先于 RsInit(gRsCb 赋值) 完成: host fork 设备后立即 RaInit→RaHdcSendPid,
         * 若早于设备 RsInit 到达, rsGetLocalDevIDByHostDevID 因 gRsCb==NULL 返回 -19 → RaInit 失败。
         * 重试(间以 RaDeinit 清理半建 HDC 会话 + 延时)等设备 RsInit 就绪。 */
        for (int raInitRetry = 0; raInitRetry < 30; raInitRetry++) {
            ret = RaInit(&(config_map[phyid].config));
            if (ret == 0) {
                break;
            }
            RaDeinit(&(config_map[phyid].config));
            usleep(100000);  /* 100ms, 最多 30×100ms=3s 等设备就绪 */
        }
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaInit failed ret=%d", ret);
            return ret;
        }

        /* ===== 1. RaSocket 会合通道(交换 QpKey/MemKey + 同步 barrier) ===== */
        ret = RaSocketInitV1(config_map[phyid].config.nicPosition, config_map[phyid].socketInit, &socketHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaSocketInitV1 failed ret=%d", ret); goto err_deinit; }

        struct SocketListenInfoT serverSocket;
        memset(&serverSocket, 0, sizeof(serverSocket));
        serverSocket.socketHandle = socketHandle;
        serverSocket.port = rendezvousPort;
        if (phyid == 1) {
            ret = RaSocketListenStart(&serverSocket, 1);
            if (ret != 0) { TEST_LOG_ERROR(phyid, "RaSocketListenStart failed ret=%d", ret); goto err_deinit; }
        }

        struct SocketWlistInfoT whiteList;
        memset(&whiteList, 0, sizeof(whiteList));
        whiteList.remoteIp.addr.s_addr = 16777343;
        whiteList.connLimit = 1;
        sprintf(whiteList.tag, "UB RENDEZVOUS");
        ret = RaSocketWhiteListAdd(socketHandle, &whiteList, 1);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaSocketWhiteListAdd failed ret=%d", ret); goto err_deinit; }

        struct SocketConnectInfoT conn;
        memset(&conn, 0, sizeof(conn));
        conn.socketHandle = socketHandle;
        conn.port = rendezvousPort;
        sprintf(conn.tag, "UB RENDEZVOUS");
        conn.remoteIp.addr.s_addr = 16777343;

        sock.socketHandle = socketHandle;
        sock.remoteIp.addr.s_addr = 16777343;
        sock.fdHandle = NULL;
        sprintf(sock.tag, "UB RENDEZVOUS");

        num = 0;
        if (phyid == 5) {
            ret = RaSocketBatchConnect(&conn, 1);
            if (ret != 0) { TEST_LOG_ERROR(phyid, "RaSocketBatchConnect failed ret=%d", ret); goto err_deinit; }
            while (num <= 0) { ret = RaGetSockets(1, &sock, 1, &num); if (ret != 0) break; }
        } else {
            while (num <= 0) { ret = RaGetSockets(0, &sock, 1, &num); if (ret != 0) break; usleep(100000); }
        }
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaGetSockets failed ret=%d", ret); goto err_deinit; }
        TEST_LOG_INFO(phyid, "socket rendezvous established, fdHandle=%p", sock.fdHandle);

        /* ===== 2. RaCtxInit(NETWORK_OFFLINE → 选 gRaHdcCtxOps, HDC 路径) ===== */
        struct CtxInitCfg ctxCfg;
        memset(&ctxCfg, 0, sizeof(ctxCfg));
        ctxCfg.mode = NETWORK_OFFLINE;
        struct CtxInitAttr ctxAttr;
        memset(&ctxAttr, 0, sizeof(ctxAttr));
        ctxAttr.phyId = (unsigned int)phyid;
        ret = RaCtxInit(&ctxCfg, &ctxAttr, &ctxHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxInit failed ret=%d", ret); goto err_deinit; }

        /* ===== 3. RaCtxCqCreate(send_cq / recv_cq → 底层 jfc 创建) ===== */
        struct CqInfoT sendCqInfo;
        memset(&sendCqInfo, 0, sizeof(sendCqInfo));
        sendCqInfo.in.depth = 64;
        sendCqInfo.in.ub.mode = JFC_MODE_NORMAL;
        ret = RaCtxCqCreate(ctxHandle, &sendCqInfo, &sendCq);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxCqCreate send failed ret=%d", ret); goto err_deinit; }

        struct CqInfoT recvCqInfo;
        memset(&recvCqInfo, 0, sizeof(recvCqInfo));
        recvCqInfo.in.depth = 64;
        recvCqInfo.in.ub.mode = JFC_MODE_NORMAL;
        ret = RaCtxCqCreate(ctxHandle, &recvCqInfo, &recvCq);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxCqCreate recv failed ret=%d", ret); goto err_deinit; }

        /* ===== 4. RaCtxLmemRegister(send/recv buf → urma_register_seg, 得 MemKey/lmemHandle) =====
         * 先注册 send, 后注册 recv: recv 为本 ctx 最后注册的 seg, 桩 create_jetty 据此预投 recv WR。
         * ★ Wave2 seg_d1_fix approach-B: 用例自行 hccp_shm_alloc 取池缓冲 (仿真 device 分配器),
         *   in.mem.addr = caller va; register 尊重该 va (ubva.va == in.mem.addr), 不再内部 alloc。 */
        struct MrRegInfoT sendMr;
        memset(&sendMr, 0, sizeof(sendMr));
        sendMr.in.mem.addr = (uint64_t)(uintptr_t)hccp_shm_alloc(256);  /* caller 从池 alloc (approach-B) */
        sendMr.in.mem.size = 256;
        if (sendMr.in.mem.addr == 0) { TEST_LOG_ERROR(phyid, "hccp_shm_alloc send buf failed"); goto err_deinit; }
        ret = RaCtxLmemRegister(ctxHandle, &sendMr, &sendLmemHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxLmemRegister send failed ret=%d", ret); goto err_deinit; }
        sendBuf = (char *)(uintptr_t)sendMr.in.mem.addr;   /* == register 后 ubva.va (尊 caller va) */
        memset(sendBuf, 0, 256);
        snprintf(sendBuf, 256, "UB from phyId %d", phyid);
        sendLen = (unsigned long long)(strlen(sendBuf) + 1);

        struct MrRegInfoT recvMr;
        memset(&recvMr, 0, sizeof(recvMr));
        recvMr.in.mem.addr = (uint64_t)(uintptr_t)hccp_shm_alloc(256);  /* caller 从池 alloc (approach-B) */
        recvMr.in.mem.size = 256;
        if (recvMr.in.mem.addr == 0) { TEST_LOG_ERROR(phyid, "hccp_shm_alloc recv buf failed"); goto err_deinit; }
        ret = RaCtxLmemRegister(ctxHandle, &recvMr, &recvLmemHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxLmemRegister recv failed ret=%d", ret); goto err_deinit; }
        recvBuf = (char *)(uintptr_t)recvMr.in.mem.addr;   /* == register 后 ubva.va (尊 caller va) */
        memset(recvBuf, 0, 256);

        /* ===== 5. RaCtxQpCreate(jettyId=1000+phyid, JETTY_MODE_URMA_NORMAL → 底层 jfr + jetty 创建) ===== */
        struct QpCreateAttr qpAttr;
        memset(&qpAttr, 0, sizeof(qpAttr));
        qpAttr.scqHandle = sendCq;
        qpAttr.rcqHandle = recvCq;
        qpAttr.srqHandle = NULL;
        qpAttr.sqDepth = 64;
        qpAttr.rqDepth = 64;
        qpAttr.transportMode = CONN_RM;            /* UB Reliable Message */
        qpAttr.ub.mode = JETTY_MODE_URMA_NORMAL;
        qpAttr.ub.jettyId = 1000u + (uint32_t)phyid;  /* 约定配对 (对标 d2dUrmaSendRecv) */
        struct QpCreateInfo qpInfo;
        memset(&qpInfo, 0, sizeof(qpInfo));
        ret = RaCtxQpCreate(ctxHandle, &qpAttr, &qpInfo, &qpHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxQpCreate failed ret=%d", ret); goto err_deinit; }
        TEST_LOG_INFO(phyid, "QpCreate succ jettyId=%u", qpInfo.ub.id);

        /* ===== 6. 经 RaSocket 交换 QpKey + recv MemKey (约定 jetty-id 已绕过 GetJettyContext) ===== */
        struct UbRendezvous { struct QpKey qpKey; struct MemKey memKey; };
        struct UbRendezvous mine, peer;
        memset(&mine, 0, sizeof(mine));
        memset(&peer, 0, sizeof(peer));
        mine.qpKey = qpInfo.key;
        mine.memKey = recvMr.out.key;
        /* 设备端 socket 非阻塞, 收发可能 EAGAIN → RaSocketSendAll/RecvAll 兜底重试 */
        ret = RaSocketSendAll(sock.fdHandle, &mine, sizeof(mine));
        if (ret == 0) ret = RaSocketRecvAll(sock.fdHandle, &peer, sizeof(peer));
        if (ret != 0) { TEST_LOG_ERROR(phyid, "rendezvous exchange failed ret=%d", ret); goto err_deinit; }

        /* ===== 7. RaCtxQpImport(对端 QpKey) → RaCtxQpBind → RaCtxRmemImport(对端 recv MemKey) ===== */
        struct QpImportInfoT qpImport;
        memset(&qpImport, 0, sizeof(qpImport));
        qpImport.in.key = peer.qpKey;
        qpImport.in.ub.mode = JETTY_IMPORT_MODE_NORMAL;
        qpImport.in.ub.type = TARGET_TYPE_JETTY;
        ret = RaCtxQpImport(ctxHandle, &qpImport, &remQpHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxQpImport failed ret=%d", ret); goto err_deinit; }

        ret = RaCtxQpBind(qpHandle, remQpHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxQpBind failed ret=%d", ret); goto err_deinit; }

        struct MrImportInfoT rmemImport;
        memset(&rmemImport, 0, sizeof(rmemImport));
        rmemImport.in.key = peer.memKey;
        ret = RaCtxRmemImport(ctxHandle, &rmemImport, &rmemHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxRmemImport failed ret=%d", ret); goto err_deinit; }

        /* ===== 8. RaBatchSendWr(WRITE: src=sendBuf via lmemHandle, dst=对端 recvBuf via rmemHandle) ===== */
        struct WrSgeList sendSge;
        memset(&sendSge, 0, sizeof(sendSge));
        sendSge.addr = (uint64_t)(uintptr_t)sendBuf;
        sendSge.len = (uint32_t)sendLen;
        sendSge.lmemHandle = sendLmemHandle;
        struct SendWrData wrData;
        memset(&wrData, 0, sizeof(wrData));
        wrData.sges = &sendSge;
        wrData.numSge = 1;
        wrData.remoteAddr = 0;
        wrData.rmemHandle = rmemHandle;
        wrData.ub.opcode = RA_UB_OPC_WRITE;        /* UB ctx 走 WRITE (RaUbOpcode) */
        wrData.ub.userCtx = 0xB2;
        wrData.ub.flags.value = 0;
        wrData.ub.remQpHandle = remQpHandle;       /* RM(UB) 必填: RaCtxBatchSendWrCheck 校验非 NULL */
        struct SendWrResp wrResp;
        memset(&wrResp, 0, sizeof(wrResp));
        completeNum = 0;
        ret = RaBatchSendWr(qpHandle, &wrData, &wrResp, 1, &completeNum);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaBatchSendWr failed ret=%d", ret); goto err_deinit; }
        TEST_LOG_INFO(phyid, "RaBatchSendWr succ completeNum=%u", completeNum);

        /* ===== 9. RaCtxUpdateCi(回收 SQ 槽; 桩内 no-op, 兼触发本 jetty 收面 drain) ===== */
        ret = RaCtxUpdateCi(qpHandle, 1);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxUpdateCi failed ret=%d", ret); goto err_deinit; }

        /* ===== 10. socket barrier: 等对端已发出(确保共享环形队列有数据可 drain) ===== */
        {
            uint8_t done = 1, peerDone = 0;
            ret = RaSocketSendAll(sock.fdHandle, &done, 1);
            if (ret == 0) ret = RaSocketRecvAll(sock.fdHandle, &peerDone, 1);
        }
        if (ret != 0) { TEST_LOG_ERROR(phyid, "barrier failed ret=%d", ret); goto err_deinit; }

        /* ===== 11. drain + memcmp: RaCtxUpdateCi 再触发收面 drain, 交付对端数据到 recvBuf ===== */
        ret = RaCtxUpdateCi(qpHandle, 2);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxUpdateCi drain failed ret=%d", ret); goto err_deinit; }
        /* 兜底轮询(共享内存仿真可能稍延迟), 期间持续 drain */
        for (int i = 0; i < 200 && recvBuf[0] == 0; i++) {
            usleep(1000);
            (void)RaCtxUpdateCi(qpHandle, (uint16_t)(2 + i));
        }

        expected = (phyid == 1) ? "UB from phyId 5" : "UB from phyId 1";
        if (memcmp(recvBuf, expected, strlen(expected) + 1) != 0) {
            TEST_LOG_ERROR(phyid, "UB memcmp FAIL exp=%s act=%s", expected, recvBuf);
            ret = -1;
            goto err_deinit;
        }
        TEST_LOG_INFO(phyid, "UB memcmp PASS: recv=%s", recvBuf);

        ret = 0;
    err_deinit:
        hccp_shm_free(sendBuf);   /* 用例自 free 池槽位 (approach-B); NULL 安全 no-op; unregister 不 free */
        hccp_shm_free(recvBuf);
        RaDeinit(&(config_map[phyid].config));
        return ret;
    });
}

/* ★ Wave2 (seg_direct_rw): d2dUbReadSeg — 块① READ 段直读用例。
 * READ 经 hccp_seg_read 从对端 va (固定 VA 池槽位) memcpy 到本端, 对端被动, 不经队列/不 drain。
 * 缓冲由用例自行 hccp_shm_alloc 取池 (仿真 device 分配器), register 尊重 caller va (消除 D1)。北向 RaCtx* 不变 (opaque)。
 * 数据流: 本端注册 data seg (写 "READ from phyId X") + result seg; 经 RaSocket 交换 data MemKey;
 * 对端 import data seg → rmemHandle; post READ(dst=result seg, src=对端 data seg) → result seg 得对端数据。
 * 严禁直接调 urma 南向原语 (验收 grep 核查: 用例不得出现 urma_ 前缀直接调用)。 */
TEST_F(HccpSystemTest, d2dUbReadSeg)
{
    struct TestConfig {
        struct RaInitConfig config;
        struct SocketInitInfoT socketInit;
    };

    std::unordered_map<int, TestConfig> config_map = {
        std::pair<int, TestConfig>{1, {{1, 1, 18, false}, {{1, AF_INET, 16777343}, 4}}},
        std::pair<int, TestConfig>{5, {{5, 1, 18, false}, {{5, AF_INET, 16777343}, 4}}}
    };

    const std::vector<int> test_phyids = {1, 5};
    const unsigned short rendezvousPort = 15668;  // 区别于 d2dUbSendRecv(15667)/d2dRdmaSendRecv(15666)

    RunTests(test_phyids, [&](int phyid)->int {
        setvbuf(stdout, NULL, _IONBF, 0);
        TEST_LOG_INFO(phyid, "d2dUbReadSeg start, pid=%d", getpid());

        int ret = 0;
        void *socketHandle = NULL;
        struct SocketInfoT sock;
        memset(&sock, 0, sizeof(sock));
        void *ctxHandle = NULL;
        void *sendCq = NULL;
        void *recvCq = NULL;
        void *dataLmemHandle = NULL;     /* 本端 data seg (对端读源) */
        void *resultLmemHandle = NULL;   /* 本端 result seg (本端读落地) */
        void *qpHandle = NULL;
        void *remQpHandle = NULL;
        void *rmemHandle = NULL;         /* 对端 data seg (本端读源) */
        unsigned int num = 0;
        unsigned int completeNum = 0;
        const char *expected = NULL;

        /* ★ Wave2 seg_d1_fix approach-B: data/result seg buffer 由用例 hccp_shm_alloc 取池,
         * register 尊重 caller va (ubva.va == in.mem.addr), 不再内部 alloc (消除 D1)。 */
        char *dataBuf = NULL;            /* 本端 data seg va (写 "READ from phyId X", 对端读源) */
        char *resultBuf = NULL;          /* 本端 result seg va (本端 READ 落地, memcmp 对象) */
        unsigned long long readLen = 0;

        for (int raInitRetry = 0; raInitRetry < 30; raInitRetry++) {
            ret = RaInit(&(config_map[phyid].config));
            if (ret == 0) break;
            RaDeinit(&(config_map[phyid].config));
            usleep(100000);
        }
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaInit failed ret=%d", ret); return ret; }

        ret = RaSocketInitV1(config_map[phyid].config.nicPosition, config_map[phyid].socketInit, &socketHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaSocketInitV1 failed ret=%d", ret); goto err_deinit; }

        struct SocketListenInfoT serverSocket;
        memset(&serverSocket, 0, sizeof(serverSocket));
        serverSocket.socketHandle = socketHandle;
        serverSocket.port = rendezvousPort;
        if (phyid == 1) {
            ret = RaSocketListenStart(&serverSocket, 1);
            if (ret != 0) { TEST_LOG_ERROR(phyid, "RaSocketListenStart failed ret=%d", ret); goto err_deinit; }
        }

        struct SocketWlistInfoT whiteList;
        memset(&whiteList, 0, sizeof(whiteList));
        whiteList.remoteIp.addr.s_addr = 16777343;
        whiteList.connLimit = 1;
        sprintf(whiteList.tag, "UB READ RDV");
        ret = RaSocketWhiteListAdd(socketHandle, &whiteList, 1);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaSocketWhiteListAdd failed ret=%d", ret); goto err_deinit; }

        struct SocketConnectInfoT conn;
        memset(&conn, 0, sizeof(conn));
        conn.socketHandle = socketHandle;
        conn.port = rendezvousPort;
        sprintf(conn.tag, "UB READ RDV");
        conn.remoteIp.addr.s_addr = 16777343;

        sock.socketHandle = socketHandle;
        sock.remoteIp.addr.s_addr = 16777343;
        sock.fdHandle = NULL;
        sprintf(sock.tag, "UB READ RDV");

        num = 0;
        if (phyid == 5) {
            ret = RaSocketBatchConnect(&conn, 1);
            if (ret != 0) { TEST_LOG_ERROR(phyid, "RaSocketBatchConnect failed ret=%d", ret); goto err_deinit; }
            while (num <= 0) { ret = RaGetSockets(1, &sock, 1, &num); if (ret != 0) break; }
        } else {
            while (num <= 0) { ret = RaGetSockets(0, &sock, 1, &num); if (ret != 0) break; usleep(100000); }
        }
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaGetSockets failed ret=%d", ret); goto err_deinit; }

        struct CtxInitCfg ctxCfg;
        memset(&ctxCfg, 0, sizeof(ctxCfg));
        ctxCfg.mode = NETWORK_OFFLINE;
        struct CtxInitAttr ctxAttr;
        memset(&ctxAttr, 0, sizeof(ctxAttr));
        ctxAttr.phyId = (unsigned int)phyid;
        ret = RaCtxInit(&ctxCfg, &ctxAttr, &ctxHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxInit failed ret=%d", ret); goto err_deinit; }

        struct CqInfoT sendCqInfo;
        memset(&sendCqInfo, 0, sizeof(sendCqInfo));
        sendCqInfo.in.depth = 64;
        sendCqInfo.in.ub.mode = JFC_MODE_NORMAL;
        ret = RaCtxCqCreate(ctxHandle, &sendCqInfo, &sendCq);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxCqCreate send failed ret=%d", ret); goto err_deinit; }

        struct CqInfoT recvCqInfo;
        memset(&recvCqInfo, 0, sizeof(recvCqInfo));
        recvCqInfo.in.depth = 64;
        recvCqInfo.in.ub.mode = JFC_MODE_NORMAL;
        ret = RaCtxCqCreate(ctxHandle, &recvCqInfo, &recvCq);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxCqCreate recv failed ret=%d", ret); goto err_deinit; }

        /* 注册 result seg (本端 READ 落地) + data seg (本端数据, 对端读源; 最后注册供 jetty 预投 recv)。
         * ★ Wave2 seg_d1_fix approach-B: 用例自行 hccp_shm_alloc 取池缓冲, register 尊重 caller va
         *   (ubva.va == in.mem.addr), 不再内部 alloc。data seg 写入供对端读的已知数据。 */
        struct MrRegInfoT resultMr;
        memset(&resultMr, 0, sizeof(resultMr));
        resultMr.in.mem.addr = (uint64_t)(uintptr_t)hccp_shm_alloc(256);  /* caller 从池 alloc (approach-B) */
        resultMr.in.mem.size = 256;
        if (resultMr.in.mem.addr == 0) { TEST_LOG_ERROR(phyid, "hccp_shm_alloc result buf failed"); goto err_deinit; }
        ret = RaCtxLmemRegister(ctxHandle, &resultMr, &resultLmemHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxLmemRegister result failed ret=%d", ret); goto err_deinit; }
        resultBuf = (char *)(uintptr_t)resultMr.in.mem.addr;   /* == register 后 ubva.va (尊 caller va) */
        memset(resultBuf, 0, 256);

        struct MrRegInfoT dataMr;
        memset(&dataMr, 0, sizeof(dataMr));
        dataMr.in.mem.addr = (uint64_t)(uintptr_t)hccp_shm_alloc(256);  /* caller 从池 alloc (approach-B) */
        dataMr.in.mem.size = 256;
        if (dataMr.in.mem.addr == 0) { TEST_LOG_ERROR(phyid, "hccp_shm_alloc data buf failed"); goto err_deinit; }
        ret = RaCtxLmemRegister(ctxHandle, &dataMr, &dataLmemHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxLmemRegister data failed ret=%d", ret); goto err_deinit; }
        dataBuf = (char *)(uintptr_t)dataMr.in.mem.addr;   /* == register 后 ubva.va (尊 caller va) */
        memset(dataBuf, 0, 256);
        snprintf(dataBuf, 256, "READ from phyId %d", phyid);
        readLen = (unsigned long long)(strlen(dataBuf) + 1);

        struct QpCreateAttr qpAttr;
        memset(&qpAttr, 0, sizeof(qpAttr));
        qpAttr.scqHandle = sendCq;
        qpAttr.rcqHandle = recvCq;
        qpAttr.srqHandle = NULL;
        qpAttr.sqDepth = 64;
        qpAttr.rqDepth = 64;
        qpAttr.transportMode = CONN_RM;
        qpAttr.ub.mode = JETTY_MODE_URMA_NORMAL;
        qpAttr.ub.jettyId = 1000u + (uint32_t)phyid;
        struct QpCreateInfo qpInfo;
        memset(&qpInfo, 0, sizeof(qpInfo));
        ret = RaCtxQpCreate(ctxHandle, &qpAttr, &qpInfo, &qpHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxQpCreate failed ret=%d", ret); goto err_deinit; }

        /* 交换 QpKey + data seg MemKey (对端据此 import 本端 data seg 作读源) */
        struct UbRendezvous { struct QpKey qpKey; struct MemKey memKey; };
        struct UbRendezvous mine, peer;
        memset(&mine, 0, sizeof(mine));
        memset(&peer, 0, sizeof(peer));
        mine.qpKey = qpInfo.key;
        mine.memKey = dataMr.out.key;     /* 本端 data seg (对端读源) */
        ret = RaSocketSendAll(sock.fdHandle, &mine, sizeof(mine));
        if (ret == 0) ret = RaSocketRecvAll(sock.fdHandle, &peer, sizeof(peer));
        if (ret != 0) { TEST_LOG_ERROR(phyid, "rendezvous exchange failed ret=%d", ret); goto err_deinit; }

        struct QpImportInfoT qpImport;
        memset(&qpImport, 0, sizeof(qpImport));
        qpImport.in.key = peer.qpKey;
        qpImport.in.ub.mode = JETTY_IMPORT_MODE_NORMAL;
        qpImport.in.ub.type = TARGET_TYPE_JETTY;
        ret = RaCtxQpImport(ctxHandle, &qpImport, &remQpHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxQpImport failed ret=%d", ret); goto err_deinit; }

        ret = RaCtxQpBind(qpHandle, remQpHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxQpBind failed ret=%d", ret); goto err_deinit; }

        struct MrImportInfoT rmemImport;
        memset(&rmemImport, 0, sizeof(rmemImport));
        rmemImport.in.key = peer.memKey;   /* 对端 data seg (本端读源) */
        ret = RaCtxRmemImport(ctxHandle, &rmemImport, &rmemHandle);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaCtxRmemImport failed ret=%d", ret); goto err_deinit; }

        /* barrier: 确保双方均已把数据写入 data seg 后再 READ (READ 需对端数据已就位) */
        {
            uint8_t done = 1, peerDone = 0;
            ret = RaSocketSendAll(sock.fdHandle, &done, 1);
            if (ret == 0) ret = RaSocketRecvAll(sock.fdHandle, &peerDone, 1);
        }
        if (ret != 0) { TEST_LOG_ERROR(phyid, "pre-read barrier failed ret=%d", ret); goto err_deinit; }

        /* RaBatchSendWr(READ: dst=resultBuf via resultLmemHandle, src=对端 data seg via rmemHandle) */
        struct WrSgeList readSge;
        memset(&readSge, 0, sizeof(readSge));
        readSge.addr = (uint64_t)(uintptr_t)resultBuf;   /* 本端 result seg (READ 落地) */
        readSge.len = (uint32_t)readLen;
        readSge.lmemHandle = resultLmemHandle;
        struct SendWrData wrData;
        memset(&wrData, 0, sizeof(wrData));
        wrData.sges = &readSge;
        wrData.numSge = 1;
        wrData.remoteAddr = 0;
        wrData.rmemHandle = rmemHandle;                  /* 对端 data seg (读源) */
        wrData.ub.opcode = RA_UB_OPC_READ;               /* UB ctx 走 READ */
        wrData.ub.userCtx = 0xB3;
        wrData.ub.flags.value = 0;
        wrData.ub.remQpHandle = remQpHandle;
        struct SendWrResp wrResp;
        memset(&wrResp, 0, sizeof(wrResp));
        completeNum = 0;
        ret = RaBatchSendWr(qpHandle, &wrData, &wrResp, 1, &completeNum);
        if (ret != 0) { TEST_LOG_ERROR(phyid, "RaBatchSendWr READ failed ret=%d", ret); goto err_deinit; }
        TEST_LOG_INFO(phyid, "RaBatchSendWr READ succ completeNum=%u", completeNum);

        /* READ 直读在 POST_WR 内同步 memcpy (对端 data seg → 本端 resultBuf), 兜底轮询防延迟 */
        for (int i = 0; i < 200 && resultBuf[0] == 0; i++) {
            usleep(1000);
            (void)RaCtxUpdateCi(qpHandle, (uint16_t)(2 + i));
        }

        expected = (phyid == 1) ? "READ from phyId 5" : "READ from phyId 1";
        if (memcmp(resultBuf, expected, strlen(expected) + 1) != 0) {
            TEST_LOG_ERROR(phyid, "UB READ memcmp FAIL exp=%s act=%s", expected, resultBuf);
            ret = -1;
            goto err_deinit;
        }
        TEST_LOG_INFO(phyid, "UB READ memcmp PASS: result=%s", resultBuf);

        ret = 0;
    err_deinit:
        hccp_shm_free(dataBuf);     /* 用例自 free 池槽位 (approach-B); NULL 安全 no-op; unregister 不 free */
        hccp_shm_free(resultBuf);
        RaDeinit(&(config_map[phyid].config));
        return ret;
    });
}
