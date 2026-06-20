/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <ifaddrs.h>
#include "gtest/gtest.h"
#include "hccp_shm_infra.h"

/*
 * ★host_id_ip (A5 host 侧): getifaddrs override — 编入 hccp_test.bin (HOST 进程)。
 * PEER_ONLINE(host-RoCE) RaRdevInitCheckIp 在 HOST 跑, 读 gRsCb->ifaddrList(rs.c:430 由 getifaddrs 填)。
 * 真实 getifaddrs 只枚举 lo/eth0 (127.0.0.1/172.18.0.1), 不含 3D 127.0.{phyid}.2 → localIp 校验
 * -EINVALIDIP(328008) 回归。mock .so 仅 LD_PRELOAD 进 DEVICE (base.h SpawnDeviceProcess), HOST 无 mock,
 * 故此处编入 HOST 可执行体, 可执行体符号优先于 libc (interposition) 覆盖全进程 getifaddrs 调用
 * (含 libtest_ra rs.c:430)。链表尾追加 ST 3D 环回 127.0.{1,5}.{0,1,2}; 真实接口保留 (RsGetIpv6ScopeId
 * 仅过滤 AF_INET6, 不受 AF_INET 追加影响)。DEVICE 侧由 mock .so 同款 getifaddrs mock(LD_PRELOAD)覆盖。
 */
extern "C" int getifaddrs(struct ifaddrs **ifap)
{
    static int (*real_getifaddrs)(struct ifaddrs **) = NULL;
    if (!real_getifaddrs) {
        real_getifaddrs = (int (*)(struct ifaddrs **))dlsym(RTLD_NEXT, "getifaddrs");
    }
    int ret = real_getifaddrs ? real_getifaddrs(ifap) : -1;
    if (ret != 0 || ifap == NULL || *ifap == NULL) {
        return ret;
    }
    struct ifaddrs *tail = *ifap;
    while (tail->ifa_next != NULL) {
        tail = tail->ifa_next;
    }
    static const unsigned int stPhyIds[2] = {1, 5};   /* 当前 RunTests({1,5}) 两卡 */
    for (int p = 0; p < 2; p++) {
        for (unsigned int iface = 0; iface < 3; iface++) {
            struct ifaddrs *node = (struct ifaddrs *)calloc(1, sizeof(struct ifaddrs));
            struct sockaddr_in *sa = (struct sockaddr_in *)calloc(1, sizeof(struct sockaddr_in));
            struct sockaddr_in *mask = (struct sockaddr_in *)calloc(1, sizeof(struct sockaddr_in));
            char *name = (char *)calloc(1, 16);
            if (node == NULL || sa == NULL || mask == NULL || name == NULL) {
                return ret;   /* OOM: 保留真实列表 */
            }
            sa->sin_family = AF_INET;
            sa->sin_addr.s_addr = htonl((127u << 24) | ((uint32_t)stPhyIds[p] << 8) | iface);
            mask->sin_family = AF_INET;
            mask->sin_addr.s_addr = htonl(0xFF000000u);
            snprintf(name, 16, "st%u_%u", stPhyIds[p], iface);
            node->ifa_name = name;
            node->ifa_addr = (struct sockaddr *)sa;
            node->ifa_netmask = (struct sockaddr *)mask;
            node->ifa_flags = (unsigned int)(IFF_UP | IFF_RUNNING);
            node->ifa_next = NULL;
            tail->ifa_next = node;
            tail = node;
        }
    }
    return ret;
}

/*
 * HccpShmEnvironment — 框架级共享内存生命周期钩子 (整次 run 一次)。
 *
 * SetUp(): 预清理上次崩溃遗留的陈旧段 (全 5 KEY)。真正净收益在 ibverbs/lite 两段:
 *          这两段由 TEST_F 期间 dlopen 加载, SetUp 时尚未被本 run 创建, 若存在必为
 *          上次 run 残留的 stale 段 (creator 已死/size 不符) → 删除, 避免下次 attach 脏段。
 *          h2d/urma/buf 此时为 main 进程活段 (DT_NEEDED constructor 已在 main 前建好,
 *          creator=main 存活) → purge 保留 (见 Wave1 §4.4 覆盖矩阵)。
 *
 *          ★ Wave4 (seg_fix) 🔴-1 修复 (方向 C): SetUp 在 purge 后显式 hccp_buf_pool_init(),
 *            使 MAIN 进程 attach 固定 VA 池 0x600000000000 (HCCP_SHM_KEY_BUF)。fork 出的
 *            HOST 子进程继承该 MAP_SHARED 映射 → 可合法解引用 device 回填的池 slot va
 *            (修复 d2dUbSendRecv/d2dUbReadSeg SIGSEGV)。DEVICE 进程仍由 liburma 的
 *            urma_shm_ctor constructor 自行 attach 同段 (幂等)。purge→init 顺序: 先清
 *            stale buf 段 (creator 死则删), 再建/挂新段, 顺带消除 Wave1 §2.5 的 buf 盲区
 *            (MAIN 不再依赖 liburma constructor 在 main 前复用 stale 脏段)。
 *            hccp_buf_pool_init 由 host/libascend_hal.so 提供 (stub/CMakeLists.txt:109
 *            编入 ascend_hal_host_stub, hccp_test.bin 已链), 零 CMake 改动。
 *
 * TearDown(): 确定性销毁全 5 段 (IPC_RMID)。此时所有 host/device 子进程已退出
 *          (fixture TearDown waitpid host, host 内 waitpid device, 见 Wave1 §1.2),
 *          main 进程可能仍 attach h2d/urma/buf → 标记销毁, main 退出时释放。
 *
 * ★ 绝不在用例间删段: 删除只在整 run 末的 Env::TearDown 发生一次, 用例间 5 段全部存活。
 */
class HccpShmEnvironment : public ::testing::Environment {
public:
    void SetUp() override
    {
        hccp_shm_purge_all();   /* 先清 stale 段 (含 buf: creator 死则删) */
        hccp_buf_pool_init();   /* ★ Wave4 🔴-1 方向 C: MAIN attach 固定 VA 池, fork→HOST 继承 */
    }
    void TearDown() override { hccp_shm_destroy_all(); }
};

GTEST_API_ int main(int argc, char **argv)
{
  printf("Running main() from gtest_main.cc\n");
  testing::InitGoogleTest(&argc, argv);
  ::testing::AddGlobalTestEnvironment(new HccpShmEnvironment);
  return RUN_ALL_TESTS();
}
