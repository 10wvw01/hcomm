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
#include "coll_comm_aicpu_kernel_adpt.h"
#define private public
#include "coll_comm_aicpu_mgr.h"
#undef private

class TestCollCommAicpuMgr : public TestHcommCAdptBase {
public:
    void SetUp() override
    {
        TestHcommCAdptBase::SetUp();
    }
    void TearDown() override
    {
        CollCommAicpuMgr &mgr = CollCommAicpuMgr::GetInstance();
        std::vector<std::pair<std::string, CollCommAicpu *>> commInfo;
        mgr.GetCommAll(commInfo);
        for (auto &kv : commInfo) {
            mgr.ReleaseCommByGroup(kv.first);
            mgr.DestroyCommByGroup(kv.first);
        }
        g_aicpuComm = nullptr;
        TestHcommCAdptBase::TearDown();
    }
};

// ===== AcquireComm 测试 =====

TEST_F(TestCollCommAicpuMgr, Ut_AcquireComm_NewGroup_CreatesComm_Success)
{
    CollCommAicpu *aicpuComm = nullptr;
    HcclResult ret = CollCommAicpuMgr::GetInstance().AcquireComm("test_group_1", &aicpuComm);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_NE(aicpuComm, nullptr);
}

TEST_F(TestCollCommAicpuMgr, Ut_AcquireComm_SameGroup_ReusesExisting_Success)
{
    CollCommAicpu *aicpuComm1 = nullptr;
    CollCommAicpu *aicpuComm2 = nullptr;
    CollCommAicpuMgr &mgr = CollCommAicpuMgr::GetInstance();

    EXPECT_EQ(mgr.AcquireComm("test_group_2", &aicpuComm1), HCCL_SUCCESS);
    EXPECT_EQ(mgr.AcquireComm("test_group_2", &aicpuComm2), HCCL_SUCCESS);
    EXPECT_EQ(aicpuComm1, aicpuComm2);
}

TEST_F(TestCollCommAicpuMgr, Ut_AcquireComm_MultipleGroups_CreatesDistinctComms)
{
    CollCommAicpu *aicpuCommA = nullptr;
    CollCommAicpu *aicpuCommB = nullptr;
    CollCommAicpuMgr &mgr = CollCommAicpuMgr::GetInstance();

    EXPECT_EQ(mgr.AcquireComm("group_a", &aicpuCommA), HCCL_SUCCESS);
    EXPECT_EQ(mgr.AcquireComm("group_b", &aicpuCommB), HCCL_SUCCESS);
    EXPECT_NE(aicpuCommA, nullptr);
    EXPECT_NE(aicpuCommB, nullptr);
    EXPECT_NE(aicpuCommA, aicpuCommB);
}

// ===== GetCommByGroup 测试 =====

TEST_F(TestCollCommAicpuMgr, Ut_GetCommByGroup_Nonexistent_ReturnsNull)
{
    CollCommAicpu *result = CollCommAicpuMgr::GetInstance().GetCommByGroup("nonexist_group");
    EXPECT_EQ(result, nullptr);
}

TEST_F(TestCollCommAicpuMgr, Ut_GetCommByGroup_ExistingUnused_ReturnsPtr)
{
    CollCommAicpu *aicpuComm = nullptr;
    CollCommAicpuMgr &mgr = CollCommAicpuMgr::GetInstance();
    EXPECT_EQ(mgr.AcquireComm("test_group_3", &aicpuComm), HCCL_SUCCESS);
    EXPECT_NE(aicpuComm, nullptr);

    CollCommAicpu *result = mgr.GetCommByGroup("test_group_3");
    EXPECT_NE(result, nullptr);
    EXPECT_EQ(result, aicpuComm);
}

// ===== ReleaseCommByGroup 测试 =====

TEST_F(TestCollCommAicpuMgr, Ut_ReleaseCommByGroup_Existing_SetsUnused)
{
    CollCommAicpu *aicpuComm = nullptr;
    CollCommAicpuMgr &mgr = CollCommAicpuMgr::GetInstance();
    EXPECT_EQ(mgr.AcquireComm("test_group_4", &aicpuComm), HCCL_SUCCESS);

    CollCommAicpu *acquired = mgr.GetCommByGroup("test_group_4");
    EXPECT_NE(acquired, nullptr);
    EXPECT_TRUE(acquired->IsUsed());

    mgr.ReleaseCommByGroup("test_group_4");
    EXPECT_FALSE(acquired->IsUsed());
}

TEST_F(TestCollCommAicpuMgr, Ut_ReleaseCommByGroup_Nonexistent_NoCrash)
{
    EXPECT_NO_THROW(CollCommAicpuMgr::GetInstance().ReleaseCommByGroup("no_such_group"));
}

// ===== GetComm 测试 =====

TEST_F(TestCollCommAicpuMgr, Ut_GetComm_EmptyGroup_ReturnsNull)
{
    CollCommAicpu *result = CollCommAicpuMgr::GetInstance().GetComm("");
    EXPECT_EQ(result, nullptr);
}

TEST_F(TestCollCommAicpuMgr, Ut_GetComm_GAicpuCommNull_ReturnsNull)
{
    g_aicpuComm = nullptr;
    CollCommAicpu *result = CollCommAicpuMgr::GetInstance().GetComm("any_group");
    EXPECT_EQ(result, nullptr);
}

// ===== GetCommAll 测试 =====

TEST_F(TestCollCommAicpuMgr, Ut_GetCommAll_Initially_ReturnsEmpty)
{
    std::vector<std::pair<std::string, CollCommAicpu *>> commInfo;
    HcclResult ret = CollCommAicpuMgr::GetInstance().GetCommAll(commInfo);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_TRUE(commInfo.empty());
}

TEST_F(TestCollCommAicpuMgr, Ut_GetCommAll_AfterAcquire_ContainsGroup)
{
    CollCommAicpu *aicpuComm = nullptr;
    CollCommAicpuMgr &mgr = CollCommAicpuMgr::GetInstance();
    EXPECT_EQ(mgr.AcquireComm("test_group_5", &aicpuComm), HCCL_SUCCESS);

    std::vector<std::pair<std::string, CollCommAicpu *>> commInfo;
    EXPECT_EQ(mgr.GetCommAll(commInfo), HCCL_SUCCESS);
    EXPECT_EQ(commInfo.size(), 1u);
    EXPECT_EQ(commInfo[0].first, "test_group_5");
    EXPECT_EQ(commInfo[0].second, aicpuComm);
}

// ===== DestroyCommByGroup 测试 =====

TEST_F(TestCollCommAicpuMgr, Ut_DestroyCommByGroup_Nonexistent_ReturnsEPara)
{
    HcclResult ret = CollCommAicpuMgr::GetInstance().DestroyCommByGroup("nonexist_group");
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(TestCollCommAicpuMgr, Ut_DestroyCommByGroup_ExistingUnused_Success)
{
    CollCommAicpu *aicpuComm = nullptr;
    CollCommAicpuMgr &mgr = CollCommAicpuMgr::GetInstance();
    EXPECT_EQ(mgr.AcquireComm("test_group_6", &aicpuComm), HCCL_SUCCESS);

    HcclResult ret = mgr.DestroyCommByGroup("test_group_6");
    EXPECT_EQ(ret, HCCL_SUCCESS);

    CollCommAicpu *result = mgr.GetCommByGroup("test_group_6");
    EXPECT_EQ(result, nullptr);
}

TEST_F(TestCollCommAicpuMgr, Ut_DestroyCommByGroup_ExistingUsed_SkipsErase)
{
    CollCommAicpu *aicpuComm = nullptr;
    CollCommAicpuMgr &mgr = CollCommAicpuMgr::GetInstance();
    EXPECT_EQ(mgr.AcquireComm("test_group_7", &aicpuComm), HCCL_SUCCESS);

    CollCommAicpu *acquired = mgr.GetCommByGroup("test_group_7");
    EXPECT_NE(acquired, nullptr);
    EXPECT_TRUE(acquired->IsUsed());

    HcclResult ret = mgr.DestroyCommByGroup("test_group_7");
    EXPECT_EQ(ret, HCCL_SUCCESS);

    mgr.ReleaseCommByGroup("test_group_7");
    CollCommAicpu *result = mgr.GetCommByGroup("test_group_7");
    EXPECT_NE(result, nullptr);
}

// ===== ProfilingReportDeviceOp / UpdateTask 测试 =====

TEST_F(TestCollCommAicpuMgr, Ut_ProfilingReportDeviceOp_GAicpuCommNull_ReturnsEPtr)
{
    g_aicpuComm = nullptr;
    HcclResult ret = CollCommAicpuMgr::GetInstance().ProfilingReportDeviceOp();
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(TestCollCommAicpuMgr, Ut_UpdateTask_GAicpuCommNull_ReturnsEPtr)
{
    g_aicpuComm = nullptr;
    HcclResult ret = CollCommAicpuMgr::GetInstance().UpdateTask("any_group");
    EXPECT_EQ(ret, HCCL_E_PTR);
}

// ===== ProcessPendingDestroys 测试 =====

TEST_F(TestCollCommAicpuMgr, Ut_ProcessPendingDestroys_EmptyMap_ReturnsSuccess)
{
    HcclResult ret = CollCommAicpuMgr::GetInstance().ProcessPendingDestroys();
    EXPECT_EQ(ret, HCCL_SUCCESS);
}
