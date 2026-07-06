// -----------------------------------------------------------------------------------------------------------
// Copyright (c) 2026 Huawei Technologies Co., Ltd.
// This program is free software; you can redistribute it and/or modify it under the terms and conditions of
// CANN Open Software License Agreement Version 2.0 (the "License").
// -----------------------------------------------------------------------------------------------------------
// coll_comm notify 用例：HcclAllocNotify / HcommFreeNotify（master include 未声明，仅 MOCK 模式编译）。
// 迁移自 hcomm-dev test/hlt/hcomm_test.cpp。
// -----------------------------------------------------------------------------------------------------------
#include "hcomm_test_framework.h"

#include <cstdio>

using namespace hcomm_test;

#if MOCK_HCCL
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

#endif  // MOCK_HCCL
