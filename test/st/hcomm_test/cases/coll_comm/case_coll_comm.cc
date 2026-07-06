/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
// coll_comm(Hccl*) 层用例：comminit / alloc_thread / channel_create / host_write_read / stress。
// 迁移自 hcomm-dev test/hlt/hcomm_test.cpp。true=PASS（修正 C2）。
// -----------------------------------------------------------------------------------------------------------
#include "hcomm_test_framework.h"
#include "barrier.h"
#include "data_verifier.h"

#include <cstdio>

using namespace hcomm_test;

// ---- comminit: 3× init/destroy ----
static bool case_comminit(const Config &cfg)
{
    TestBase t(cfg);
    for (int i = 0; i < 3; i++) {
        if (!t.InitAcl()) {
            return false;
        }
        HcclComm comm = t.InitComm();
        if (comm == nullptr) {
            t.FiniAcl();
            return false;
        }
        t.DestroyComm(comm);
        t.FiniAcl();
    }
    return true;
}
REGISTER_HCOMM_TEST(comminit, "coll_comm", "comm", "smoke", 1, 60, case_comminit);

// ---- alloc_thread_aicpu: AICPU_TS HcclThreadAcquire ×3 ----
static bool case_alloc_thread_aicpu(const Config &cfg)
{
    TestBase t(cfg);
    if (!t.InitAcl()) {
        return false;
    }
    HcclComm comm = t.InitComm();
    if (comm == nullptr) {
        t.FiniAcl();
        return false;
    }
    for (int i = 0; i < 3; i++) {
        ThreadHandle th = t.AllocThread(comm, COMM_ENGINE_AICPU_TS, 1, 2);  // C3 修正：threadNum 参数化
        if (th == 0) {
            t.DestroyComm(comm);
            t.FiniAcl();
            return false;
        }
    }
    t.DestroyComm(comm);
    t.FiniAcl();
    return true;
}
REGISTER_HCOMM_TEST(alloc_thread_aicpu, "coll_comm", "thread", "smoke", 1, 60, case_alloc_thread_aicpu);

// ---- alloc_thread_host: CPU_TS HcclThreadAcquire ×3 ----
static bool case_alloc_thread_host(const Config &cfg)
{
    TestBase t(cfg);
    if (!t.InitAcl()) {
        return false;
    }
    HcclComm comm = t.InitComm();
    if (comm == nullptr) {
        t.FiniAcl();
        return false;
    }
    for (int i = 0; i < 3; i++) {
        ThreadHandle th = t.AllocThread(comm, COMM_ENGINE_CPU_TS, 1, 2);
        if (th == 0) {
            t.DestroyComm(comm);
            t.FiniAcl();
            return false;
        }
    }
    t.DestroyComm(comm);
    t.FiniAcl();
    return true;
}
REGISTER_HCOMM_TEST(alloc_thread_host, "coll_comm", "thread", "smoke", 1, 60, case_alloc_thread_host);

// ---- channel_create: HcclChannelAcquire 两 rank 建链 ----
static bool case_channel_create(const Config &cfg)
{
    TestBase t(cfg);
    if (!t.InitAcl()) {
        return false;
    }
    HcclComm comm = t.InitComm();
    if (comm == nullptr) {
        t.FiniAcl();
        return false;
    }
    ChannelHandle ch = 0;
    if (!t.SetupChannelPair(comm, cfg.engine, 1, &ch)) {
        t.DestroyComm(comm);
        t.FiniAcl();
        return false;
    }
    if (!cfg.mockMode && !cfg.hcclVmMode) {
        Barrier bar("channel_create", cfg.rank, 2);
        if (!bar.Wait(30)) {
            t.DestroyComm(comm);
            t.FiniAcl();
            return false;
        }
        bar.Cleanup();
    }
    t.DestroyComm(comm);
    t.FiniAcl();
    return true;
}
REGISTER_HCOMM_TEST_VM(channel_create, "coll_comm", "channel", "smoke,multi_rank", 2, 60, case_channel_create);

// ---- host_write_read: HcclGetHcclBuffer + HcclChannelGetHcclBuffer + HcommWrite/ReadOnThread + DataVerifier ----
// skipOnHcclVm=true：HcommWrite/ReadOnThread 为 base_comm 原语，hccl_vm 不劫持（O1 待 M4 验证）。
static bool case_host_write_read(const Config &cfg)
{
    TestBase t(cfg);
    if (!t.InitAcl()) {
        return false;
    }
    HcclComm comm = t.InitComm();
    if (comm == nullptr) {
        t.FiniAcl();
        return false;
    }
    ThreadHandle th = t.AllocThread(comm, cfg.engine, 1, 2);
    if (th == 0) {
        t.DestroyComm(comm);
        t.FiniAcl();
        return false;
    }
    ChannelHandle ch = 0;
    if (!t.SetupChannelPair(comm, cfg.engine, 1, &ch)) {
        t.DestroyComm(comm);
        t.FiniAcl();
        return false;
    }
    void *localBuf = nullptr;
    void *remoteBuf = nullptr;
    uint64_t localLen = 0;
    uint64_t remoteLen = 0;
    if (!EXPECT_OK(HcclGetHcclBuffer(comm, &localBuf, &localLen))) {
        t.DestroyComm(comm);
        t.FiniAcl();
        return false;
    }
    if (!EXPECT_OK(HcclChannelGetHcclBuffer(comm, ch, &remoteBuf, &remoteLen))) {
        t.DestroyComm(comm);
        t.FiniAcl();
        return false;
    }
    uint64_t len = (localLen < remoteLen) ? localLen : remoteLen;
    if (len == 0) {
        len = cfg.size;  // mock 兜底
    }
    if (len > localLen && localLen > 0) {
        len = localLen;
    }
    const uint8_t seed = 0xAB;
    DataVerifier::FillPattern(localBuf, len, seed);  // C5 修正：写侧填模式
    if (!EXPECT_OK(HcommWriteOnThread(th, ch, remoteBuf, localBuf, len))) {
        t.DestroyComm(comm);
        t.FiniAcl();
        return false;
    }
    if (!EXPECT_OK(HcommReadOnThread(th, ch, localBuf, remoteBuf, len))) {
        t.DestroyComm(comm);
        t.FiniAcl();
        return false;
    }
    bool ok = DataVerifier::CheckPattern(localBuf, len, seed, "host_write_read");  // C5 修正：读侧校验
    t.DestroyComm(comm);
    t.FiniAcl();
    return ok;
}
REGISTER_HCOMM_TEST_VM(host_write_read, "coll_comm", "transfer", "smoke,multi_rank", 1, 60, case_host_write_read);

// ---- stress: 50× init + channel create/destroy ----
static bool case_stress(const Config &cfg)
{
    uint32_t failCnt = 0;
    for (int i = 0; i < 50; i++) {
        Config c = cfg;
        c.peers = 1 + (i % (cfg.peers > 0 ? cfg.peers : 1));
        TestBase t(c);
        if (!t.InitAcl()) {
            failCnt++;
            continue;
        }
        HcclComm comm = t.InitComm();
        if (comm == nullptr) {
            t.FiniAcl();
            failCnt++;
            continue;
        }
        ChannelHandle ch = 0;
        (void)t.SetupChannelPair(comm, c.engine, 1, &ch);  // 容忍失败
        t.DestroyComm(comm);
        t.FiniAcl();
    }
    std::printf("[stress] 50 iters, %u fail\n", failCnt);
    return failCnt == 0;
}
REGISTER_HCOMM_TEST(stress, "coll_comm", "comm", "stress", 1, 300, case_stress);

// ---- notify 用例（合并自 case_coll_notify，仅 MOCK 模式编译，O2：未在 master include）----
#if MOCK_HCOMM
// HcclAllocNotify/HcommFreeNotify 及 NotifyType/NotifyHandle 仅 MOCK 模式可用（O2：未在 master include 声明）。
static bool case_alloc_notify_aicpu(const Config &cfg)
{
    TestBase t(cfg);
    if (!t.InitAcl()) {
        return false;
    }
    HcclComm comm = t.InitComm();
    if (comm == nullptr) {
        t.FiniAcl();
        return false;
    }
    uint32_t nlist[] = {4, 8, 16};
    for (uint32_t n : nlist) {
        NotifyHandle *list = t.AllocNotify(comm, COMM_ENGINE_AICPU_TS, NOTIFY_TYPE_DEVICE_MEM, n);
        if (list == nullptr) {
            t.DestroyComm(comm);
            t.FiniAcl();
            return false;
        }
        t.FreeNotify(comm, n, list);
    }
    t.DestroyComm(comm);
    t.FiniAcl();
    return true;
}
REGISTER_HCOMM_TEST_VM(alloc_notify_aicpu, "coll_comm", "notify", "smoke", 1, 60, case_alloc_notify_aicpu);

static bool case_alloc_notify_host(const Config &cfg)
{
    TestBase t(cfg);
    if (!t.InitAcl()) {
        return false;
    }
    HcclComm comm = t.InitComm();
    if (comm == nullptr) {
        t.FiniAcl();
        return false;
    }
    uint32_t nlist[] = {2, 4, 8};
    for (uint32_t n : nlist) {
        NotifyHandle *list = t.AllocNotify(comm, COMM_ENGINE_CPU_TS, NOTIFY_TYPE_RTS_NOTIFY, n);
        if (list == nullptr) {
            t.DestroyComm(comm);
            t.FiniAcl();
            return false;
        }
        t.FreeNotify(comm, n, list);
    }
    t.DestroyComm(comm);
    t.FiniAcl();
    return true;
}
REGISTER_HCOMM_TEST_VM(alloc_notify_host, "coll_comm", "notify", "smoke", 1, 60, case_alloc_notify_host);

#endif  // MOCK_HCOMM
