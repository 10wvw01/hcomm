/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

/*
 * hccp_test_helpers — ST 用例共用 fixture/helper (task#16: 抽共用样板减开发成本)。
 *
 * 抽取自 ut_rs_common.cc 6 个会合用例 (d2dSocket/d2dRdma/d2dHostRoceWrite/Read/
 * d2dUbSendRecv/d2dUbReadSeg) 中逐行重复的会合建立段 + 收发兜底 + 交换/barrier 样板。
 * ★纯重构行为等价: 抽取后用例语义/效果不变, 仅样板上提 (新用例只写数据面差异)。
 *
 * 落点: 共用头 (非框架级 HccpSystemTestBase 改造), 供 test_case TU 直接 include。
 * ctx 创建/qp 建链/buf 注册-import/cleanup 样板经评估不抽 (各用例 MR 语义/WRITE-READ/
 * 清理路径差异大, 强抽易引入行为分叉, 见 design_docs/impl_v1.0.md §3 评估)。
 */
#ifndef HCCP_TEST_HELPERS_H
#define HCCP_TEST_HELPERS_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "hccp_sys_test_common.h"   /* TEST_LOG_ERROR / TEST_LOG_INFO */
#include "hccp.h"                   /* SocketInfoT/SocketInitInfoT 及 RaSocket* 北向接口 */
#include "hccp_ctx.h"               /* struct QpKey / struct MemKey (UbRendezvous 载荷) */

/* ===================== RaSocket 收发兜底重试 (上提自 ut_rs_common.cc) =====================
 * 设备端 socket 非阻塞 (O_NONBLOCK + MSG_DONTWAIT), 无数据时 recv 返回 EAGAIN 映射非 0。
 * RaSocketSend/Recv 成功返回 0 并填字节数(必 >0), 失败返回非 0 错误码。对非 0 重试至
 * 超时(~5s), 兼顾瞬时 EAGAIN(等对端数据)与致命错误(超时后以最后错误码失败)。
 * 每次成功收发(有进度)重置重试计数, 避免长流被误判超时。原为 ut_rs_common.cc file-scope
 * static, 上提到此共用头供会合/交换/barrier helper 与各用例数据面共用 (单一来源)。 */
static inline int RaSocketSendAll(const void *fd, const void *data, unsigned long long size)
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

static inline int RaSocketRecvAll(const void *fd, void *data, unsigned long long size)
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

/* ===================== UbRendezvous 交换载荷 (去重 2 次定义, task#16 项③) =====================
 * 原 d2dUbSendRecv (ut_rs_common.cc:1249) 与 d2dUbReadSeg (:1500) 各局部定义一份
 * `struct UbRendezvous { struct QpKey qpKey; struct MemKey memKey; };`。移此共用头单一定义,
 * 两 UB 用例改引用。布局不变 (QpKey@0 + MemKey 紧随), 字节等价。 */
struct UbRendezvous {
    struct QpKey qpKey;
    struct MemKey memKey;
};

/* ===================== 泛型交换 ExchangePeer<T> (task#16 项②) =====================
 * 统一 QpKey/MemKey/UbRendezvous 等单结构载荷的 "发本端 mine + 收对端 peer" 交换
 * (原各用例局部 struct + 手写 RaSocketSendAll/RecvAll 两行)。设备端 socket 非阻塞,
 * 兜底重试由 RaSocketSendAll/RecvAll 承担。发失败则不收 (返回错误码)。
 * 用于 d2dUbSendRecv/d2dUbReadSeg 的 UbRendezvous 交换 (1 结构块, 字节等价原两行手写)。 */
template <typename T>
static inline int ExchangePeer(const void *fd, const T &mine, T *peer)
{
    int ret = RaSocketSendAll(fd, &mine, sizeof(mine));
    if (ret == 0) {
        ret = RaSocketRecvAll(fd, peer, sizeof(*peer));
    }
    return ret;
}

/* ===================== SocketBarrier (task#16: barrier 4 处上提) =====================
 * host-RoCE/UB 用例的同步 barrier: 发 1B done, 收 1B peerDone, 确保两端到达同步点。
 * 原 d2dHostRoceWrite/Read/d2dUbSendRecv/d2dUbReadSeg 各内联一份 uint8 done/peerDone 交换,
 * 现统一调用。字节等价 (1B 发 + 1B 收, 兜底重试由 RaSocketSendAll/RecvAll 承担)。 */
static inline int SocketBarrier(const void *fd)
{
    uint8_t done = 1;
    uint8_t peerDone = 0;
    int ret = RaSocketSendAll(fd, &done, sizeof(done));
    if (ret == 0) {
        ret = RaSocketRecvAll(fd, &peerDone, sizeof(peerDone));
    }
    return ret;
}

/* ===================== EstablishRendezvous (task#16 项①, 核心去重) =====================
 * 封装 6 会合用例逐行重复的会合建立段: RaSocketInitV1 + listen(phy1)/connect(phy5) +
 * whiteList + batchConnect + GetSockets 轮询。参数化 port/tag/nicPosition/socketInit/zeroInit。
 *
 * 参数:
 *   phyid        : 物理设备 id (1=server/listen, 5=client/connect, 与既有用例一致)
 *   nicPosition  : RaSocketInitV1 的 mode 入参 (取自 config_map[phyid].config.nicPosition)
 *   socketInit   : RaSocketInitV1 的 socketInit 入参 (取自 config_map[phyid].socketInit)
 *   port         : 会合端口 (各用例区别: 15666/15667/15668/15671/15672)
 *   tag          : whiteList/conn/sock 的 tag 串
 *   zeroInit     : 是否 memset 各 socket 结构 (UB 用例原 memset, Socket/Rdma/Roce 原不 memset;
 *                  保留各用例原状以逐字段等价, 未设字段保持原 garbage/zero 语义不变)
 *   outSocketHandle : 出参, RaSocketInitV1 回填的 socket 句柄 (用例须持有至测试末, 同原局部变量)
 *   outSock      : 出参, RaGetSockets 回填的已建连 SocketInfoT (含 fdHandle)
 * 返回: 0 成功; 非 0 失败 (已 TEST_LOG_ERROR 记录, 调用方按各自错误路径 goto err/err_deinit 或 return)。
 *
 * ★行为等价说明: GetSockets 轮询取 UB 用例的健壮形态 (循环内 ret!=0 即 break, 避免原
 *   d2dSocket/d2dRdma 的 busy-spin-on-error)。happy-path (PASS) 下 num>0 退出、ret==0, 与原完全
 *   一致; 仅 error-path 由 "继续/忙等" 归一为 "break+返回错误", 严格更安全 (见 impl_v1.0.md §2)。 */
static inline int EstablishRendezvous(int phyid, int nicPosition,
                                      const struct SocketInitInfoT &socketInit,
                                      unsigned short port, const char *tag, bool zeroInit,
                                      void **outSocketHandle, struct SocketInfoT *outSock)
{
    void *socketHandle = NULL;
    int ret = RaSocketInitV1(nicPosition, socketInit, &socketHandle);
    if (ret != 0) {
        TEST_LOG_ERROR(phyid, "RaSocketInitV1 failed ret=%d", ret);
        return ret;
    }

    struct SocketListenInfoT serverSocket;
    struct SocketWlistInfoT whiteList;
    struct SocketConnectInfoT conn;
    struct SocketInfoT sock;
    if (zeroInit) {
        memset(&serverSocket, 0, sizeof(serverSocket));
        memset(&whiteList, 0, sizeof(whiteList));
        memset(&conn, 0, sizeof(conn));
        memset(&sock, 0, sizeof(sock));
    }

    serverSocket.socketHandle = socketHandle;
    serverSocket.port = port;
    if (phyid == 1) {
        ret = RaSocketListenStart(&serverSocket, 1);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaSocketListenStart failed ret=%d", ret);
            return ret;
        }
    }

    /* ★host_id_ip (3D 纠正 a1 旧改 127.{peer}.0.1 / RoCE 127.0.0.1): remoteIp 指对端 phyId 的 3D IP。
     * 3D 编排 127.{host_id=0}.{hostphyid=peerPhyId}.{iface}, peer=(phyid==1)?5:1 (与用例 phy1↔phy5 一致)。
     *   OFFLINE(nicPosition==1, RaSocket iface=0): 对端 127.0.{peer}.0。
     *   PEER_ONLINE(nicPosition==0, host-RoCE iface=2): 对端 127.0.{peer}.2 (RsPeerGetIfaddrs mock 使
     *     RaRdevInitCheckIp 通过; 真实建链各异 IP, 白名单 remoteIp 过滤真正生效)。
     *   具名各异 IP 使 (IP,port) 各异 → 解端口冲突; vnic↔nodeid 变换层对 127/8 透传
     *   (RsSocketVnic2nodeid 对非 gVnics 的 >128 IP 原样返回, rs_socket.c:69-90)。 */
    int peerPhyId = (phyid == 1) ? 5 : 1;
    uint32_t remoteIpVal = (nicPosition == NETWORK_PEER_ONLINE)
        ? htonl((127u << 24) | ((uint32_t)peerPhyId << 8) | 2u)   /* 127.0.{peer}.2, host-RoCE iface=2 */
        : htonl((127u << 24) | ((uint32_t)peerPhyId << 8) | 0u);  /* 127.0.{peer}.0, RaSocket iface=0 */

    whiteList.remoteIp.addr.s_addr = remoteIpVal;
    whiteList.connLimit = 1;
    snprintf(whiteList.tag, sizeof(whiteList.tag), "%s", tag);
    ret = RaSocketWhiteListAdd(socketHandle, &whiteList, 1);
    if (ret != 0) {
        TEST_LOG_ERROR(phyid, "RaSocketWhiteListAdd failed ret=%d", ret);
        return ret;
    }

    conn.socketHandle = socketHandle;
    conn.port = port;
    snprintf(conn.tag, sizeof(conn.tag), "%s", tag);
    conn.remoteIp.addr.s_addr = remoteIpVal;

    sock.socketHandle = socketHandle;
    sock.remoteIp.addr.s_addr = remoteIpVal;
    sock.fdHandle = NULL;
    snprintf(sock.tag, sizeof(sock.tag), "%s", tag);

    unsigned int num = 0;
    if (phyid == 5) {
        ret = RaSocketBatchConnect(&conn, 1);
        if (ret != 0) {
            TEST_LOG_ERROR(phyid, "RaSocketBatchConnect failed ret=%d", ret);
            return ret;
        }
        while (num <= 0) {
            ret = RaGetSockets(1, &sock, 1, &num);
            if (ret != 0) break;
        }
    } else {
        while (num <= 0) {
            ret = RaGetSockets(0, &sock, 1, &num);
            if (ret != 0) break;
            usleep(100000);
        }
    }
    if (ret != 0) {
        TEST_LOG_ERROR(phyid, "RaGetSockets failed ret=%d", ret);
        return ret;
    }

    *outSocketHandle = socketHandle;
    *outSock = sock;
    return 0;
}

#endif /* HCCP_TEST_HELPERS_H */
