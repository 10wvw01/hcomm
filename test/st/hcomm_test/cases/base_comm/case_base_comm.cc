/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
// base_comm(Hcomm*) 层用例：Endpoint / Thread / Channel 接口验证（检视 c8b8d7e9）。
// skipOnHcclVm=true：Hcomm* 为 base_comm 原语，hccl_vm 不劫持（O1）。
#include "hcomm_test_framework.h"

#include <cstdio>
#include <vector>

using namespace hcomm_test;

// base_endpoint_create_destroy：HcommEndpointCreate/Destroy
static bool case_base_endpoint_create_destroy(const Config &cfg)
{
    TestBase t(cfg);
    if (!t.InitAcl()) { return false; }
    EndpointDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    EndpointHandle ep = nullptr;
    if (!EXPECT_OK(HcommEndpointCreate(&desc, &ep))) { t.FiniAcl(); return false; }
    EXPECT_TRUE(ep != nullptr);
    if (!EXPECT_OK(HcommEndpointDestroy(ep))) { t.FiniAcl(); return false; }
    t.FiniAcl();
    return true;
}
REGISTER_HCOMM_TEST_VM(base_endpoint_create, "base_comm", "endpoint", "smoke", 1, 60, case_base_endpoint_create_destroy);

// base_thread_alloc_aicpu：HcommThreadAlloc(AICPU_TS) —— 覆盖 aicpu thread 创建（检视 6eb470db）
static bool case_base_thread_alloc_aicpu(const Config &cfg)
{
    TestBase t(cfg);
    if (!t.InitAcl()) { return false; }
    const uint32_t threadNum = 2;
    const uint32_t notifyNumPerThread[2] = {2, 2};
    ThreadHandle threads[2] = {0, 0};
    if (!EXPECT_OK(HcommThreadAlloc(COMM_ENGINE_AICPU_TS, threadNum, notifyNumPerThread, threads))) {
        t.FiniAcl(); return false;
    }
    EXPECT_TRUE(threads[0] != 0 && threads[1] != 0);
    if (!EXPECT_OK(HcommThreadFree(threads, threadNum))) { t.FiniAcl(); return false; }
    t.FiniAcl();
    return true;
}
REGISTER_HCOMM_TEST_VM(base_thread_alloc_aicpu, "base_comm", "thread", "smoke", 1, 60, case_base_thread_alloc_aicpu);

// base_thread_alloc_host：HcommThreadAlloc(CPU_TS)
static bool case_base_thread_alloc_host(const Config &cfg)
{
    TestBase t(cfg);
    if (!t.InitAcl()) { return false; }
    const uint32_t threadNum = 2;
    const uint32_t notifyNumPerThread[2] = {2, 2};
    ThreadHandle threads[2] = {0, 0};
    if (!EXPECT_OK(HcommThreadAlloc(COMM_ENGINE_CPU_TS, threadNum, notifyNumPerThread, threads))) {
        t.FiniAcl(); return false;
    }
    EXPECT_TRUE(threads[0] != 0 && threads[1] != 0);
    if (!EXPECT_OK(HcommThreadFree(threads, threadNum))) { t.FiniAcl(); return false; }
    t.FiniAcl();
    return true;
}
REGISTER_HCOMM_TEST_VM(base_thread_alloc_host, "base_comm", "thread", "smoke", 1, 60, case_base_thread_alloc_host);

// base_mem_reg_unreg：HcommMemReg/Unreg
static bool case_base_mem_reg_unreg(const Config &cfg)
{
    TestBase t(cfg);
    if (!t.InitAcl()) { return false; }
    EndpointDesc desc;
    std::memset(&desc, 0, sizeof(desc));
    EndpointHandle ep = nullptr;
    if (!EXPECT_OK(HcommEndpointCreate(&desc, &ep))) { t.FiniAcl(); return false; }
    CommMem mem;
    mem.type = COMM_MEM_TYPE_HOST;
    mem.addr = nullptr;
    mem.size = 4096;
    HcommMemHandle mh = nullptr;
    if (!EXPECT_OK(HcommMemReg(ep, "test_mem", &mem, &mh))) { (void)HcommEndpointDestroy(ep); t.FiniAcl(); return false; }
    EXPECT_TRUE(mh != nullptr);
    if (!EXPECT_OK(HcommMemUnreg(ep, mh))) { (void)HcommEndpointDestroy(ep); t.FiniAcl(); return false; }
    (void)HcommEndpointDestroy(ep);
    t.FiniAcl();
    return true;
}
REGISTER_HCOMM_TEST_VM(base_mem_reg_unreg, "base_comm", "mem", "smoke", 1, 60, case_base_mem_reg_unreg);
