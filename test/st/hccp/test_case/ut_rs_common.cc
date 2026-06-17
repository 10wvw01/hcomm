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
#include <unordered_map>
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