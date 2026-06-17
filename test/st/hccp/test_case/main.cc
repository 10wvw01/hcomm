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
#include "gtest/gtest.h"
#include "hccp_shm_infra.h"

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
