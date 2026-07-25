/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "../../../ut_hcomm_base.h"
#define private public
#include "comm_engine_res_aicpu_mgr.h"
#undef private

// ===== CommEngineResAicpuMgr 测试 =====

class TestCommEngineResAicpuMgr : public TestHcommCAdptBase {
public:
    void SetUp() override
    {
        TestHcommCAdptBase::SetUp();
    }
    void TearDown() override
    {
        TestHcommCAdptBase::TearDown();
    }
};

TEST_F(TestCommEngineResAicpuMgr, Ut_Init_Success)
{
    CommEngineResAicpuMgr mgr;
    auto dfxCb = [](u32, u32, const Hccl::TaskParam &, u64) -> HcclResult { return HCCL_SUCCESS; };
    auto checkExecCb = [](bool) -> HcclResult { return HCCL_SUCCESS; };
    HcclResult ret = mgr.Init(dfxCb, checkExecCb);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(TestCommEngineResAicpuMgr, Ut_GetAllThread_BeforeInit_ReturnsEmpty)
{
    CommEngineResAicpuMgr mgr;
    const auto &threads = mgr.GetAllThread();
    EXPECT_FALSE(mgr.threadAicpuMgr_);
}

TEST_F(TestCommEngineResAicpuMgr, Ut_GetAllThread_AfterInit_ReturnsEmpty)
{
    CommEngineResAicpuMgr mgr;
    auto dfxCb = [](u32, u32, const Hccl::TaskParam &, u64) -> HcclResult { return HCCL_SUCCESS; };
    auto checkExecCb = [](bool) -> HcclResult { return HCCL_SUCCESS; };
    EXPECT_EQ(mgr.Init(dfxCb, checkExecCb), HCCL_SUCCESS);
    const auto &threads = mgr.GetAllThread();
    EXPECT_EQ(threads.size(), 0u);
}

TEST_F(TestCommEngineResAicpuMgr, Ut_InitThreads_NullThreadAicpuMgr_ReturnsEPtr)
{
    CommEngineResAicpuMgr mgr;
    ThreadMgrAicpuParam param{};
    HcclResult ret = mgr.InitThreads(&param);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestCommEngineResAicpuMgr, Ut_InitThreads_NullParam_ReturnsEPtr)
{
    CommEngineResAicpuMgr mgr;
    auto dfxCb = [](u32, u32, const Hccl::TaskParam &, u64) -> HcclResult { return HCCL_SUCCESS; };
    auto checkExecCb = [](bool) -> HcclResult { return HCCL_SUCCESS; };
    EXPECT_EQ(mgr.Init(dfxCb, checkExecCb), HCCL_SUCCESS);
    HcclResult ret = mgr.InitThreads(nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestCommEngineResAicpuMgr, Ut_NotifyAlloc_NullNotifyAicpuMgr_ReturnsEPtr)
{
    CommEngineResAicpuMgr mgr;
    HcclResult ret = mgr.NotifyAlloc(nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestCommEngineResAicpuMgr, Ut_NotifyFree_NullNotifyAicpuMgr_ReturnsEPtr)
{
    CommEngineResAicpuMgr mgr;
    HcclResult ret = mgr.NotifyFree(nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestCommEngineResAicpuMgr, Ut_NotifyAlloc_NullParam_ReturnsEPtr)
{
    CommEngineResAicpuMgr mgr;
    auto dfxCb = [](u32, u32, const Hccl::TaskParam &, u64) -> HcclResult { return HCCL_SUCCESS; };
    auto checkExecCb = [](bool) -> HcclResult { return HCCL_SUCCESS; };
    EXPECT_EQ(mgr.Init(dfxCb, checkExecCb), HCCL_SUCCESS);
    HcclResult ret = mgr.NotifyAlloc(nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestCommEngineResAicpuMgr, Ut_NotifyFree_NullParam_ReturnsEPtr)
{
    CommEngineResAicpuMgr mgr;
    auto dfxCb = [](u32, u32, const Hccl::TaskParam &, u64) -> HcclResult { return HCCL_SUCCESS; };
    auto checkExecCb = [](bool) -> HcclResult { return HCCL_SUCCESS; };
    EXPECT_EQ(mgr.Init(dfxCb, checkExecCb), HCCL_SUCCESS);
    HcclResult ret = mgr.NotifyFree(nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

// ===== ThreadAicpuMgr 测试 =====

class TestThreadAicpuMgr : public TestHcommCAdptBase {
public:
    void SetUp() override
    {
        TestHcommCAdptBase::SetUp();
    }
    void TearDown() override
    {
        TestHcommCAdptBase::TearDown();
    }
};

TEST_F(TestThreadAicpuMgr, Ut_GetAllThread_DefaultEmpty)
{
    ThreadAicpuMgr mgr;
    EXPECT_EQ(mgr.GetAllThread().size(), 0u);
}

TEST_F(TestThreadAicpuMgr, Ut_InitThreads_NullParam_ReturnsEPtr)
{
    ThreadAicpuMgr mgr;
    HcclResult ret = mgr.InitThreads(nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestThreadAicpuMgr, Ut_SetDfxCallback_DefaultNull)
{
    ThreadAicpuMgr mgr;
    EXPECT_FALSE(static_cast<bool>(mgr.dfxCallback_));
}

TEST_F(TestThreadAicpuMgr, Ut_SetDfxCallback_SetsCorrectly)
{
    ThreadAicpuMgr mgr;
    auto cb = [](u32, u32, const Hccl::TaskParam &, u64) -> HcclResult { return HCCL_SUCCESS; };
    mgr.SetDfxCallback(cb);
    EXPECT_TRUE(static_cast<bool>(mgr.dfxCallback_));
}

TEST_F(TestThreadAicpuMgr, Ut_SetCheckExecStatusCallback_DefaultNull)
{
    ThreadAicpuMgr mgr;
    EXPECT_FALSE(static_cast<bool>(mgr.checkExecStatusCallback_));
}

TEST_F(TestThreadAicpuMgr, Ut_SetCheckExecStatusCallback_SetsCorrectly)
{
    ThreadAicpuMgr mgr;
    auto cb = [](bool) -> HcclResult { return HCCL_SUCCESS; };
    mgr.SetCheckExecStatusCallback(cb);
    EXPECT_TRUE(static_cast<bool>(mgr.checkExecStatusCallback_));
}

// ===== NotifyAicpuMgr 测试 =====

class TestNotifyAicpuMgr : public TestHcommCAdptBase {
public:
    void SetUp() override
    {
        TestHcommCAdptBase::SetUp();
    }
    void TearDown() override
    {
        TestHcommCAdptBase::TearDown();
    }
};

TEST_F(TestNotifyAicpuMgr, Ut_NotifyAlloc_NullParam_ReturnsEPtr)
{
    NotifyAicpuMgr mgr;
    HcclResult ret = mgr.NotifyAlloc(nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestNotifyAicpuMgr, Ut_NotifyFree_NullParam_ReturnsEPtr)
{
    NotifyAicpuMgr mgr;
    HcclResult ret = mgr.NotifyFree(nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestNotifyAicpuMgr, Ut_Notifys_DefaultEmpty)
{
    NotifyAicpuMgr mgr;
    EXPECT_TRUE(mgr.notifys_.empty());
}
