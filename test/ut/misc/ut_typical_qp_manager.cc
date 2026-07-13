/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "gtest/gtest.h"
#include <mockcpp/mockcpp.hpp>

#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <iostream>

#define private public
#define protected public
#include "externalinput.h"
#include "typical_qp_manager.h"
#include "rdma_resource_manager.h"
#include "adapter_hccp.h"
#include "adapter_rts_common.h"
#include "hccl_common.h"
#undef private
#undef protected

#include "llt_hccl_stub_pub.h"

using namespace std;
using namespace hccl;

/* ===== Helpers ===== */
static void ClearAllMaps(TypicalQpManager& instance)
{
    instance.qpMap_.clear();
    instance.verbsQpMap_.clear();
    instance.cqMap_.clear();
}

static void SetRdmaHandle(TypicalQpManager& instance)
{
    instance.rdmaHandle_ = reinterpret_cast<RdmaHandle>(0xCAFE0001);
}

/* ===== Stub for hrtGetDevice ===== */
static s32 g_deviceLogicId = 0;
static HcclResult stub_hrtGetDevice_success(s32 *deviceLogicId)
{
    *deviceLogicId = g_deviceLogicId;
    return HCCL_SUCCESS;
}

static HcclResult stub_hrtGetDevice_fail(s32 *deviceLogicId)
{
    return HCCL_E_INTERNAL;
}

/* ===== Stub for GetExternalInputRdmaRetryCnt / GetExternalInputRdmaTimeOut ===== */
static u32 stub_GetExternalInputRdmaRetryCnt()
{
    return 7u;
}

static u32 stub_GetExternalInputRdmaTimeOut()
{
    return 14u;
}

/* ===== Stub for RdmaResourceManager::GetRdmaHandle ===== */
static HcclResult stub_GetRdmaHandle_success(RdmaResourceManager* self, RdmaHandle& rdmaHandle)
{
    rdmaHandle = reinterpret_cast<RdmaHandle>(0xCAFE0001);
    return HCCL_SUCCESS;
}

static HcclResult stub_GetRdmaHandle_fail(RdmaResourceManager* self, RdmaHandle& rdmaHandle)
{
    return HCCL_E_INTERNAL;
}

/* ===== Stub for hrtRaTypicalQpModify ===== */
static HcclResult stub_hrtRaTypicalQpModify_success(QpHandle qpHandle,
    struct TypicalQp* localQpInfo, struct TypicalQp* remoteQpInfo)
{
    return HCCL_SUCCESS;
}

static HcclResult stub_hrtRaTypicalQpModify_fail(QpHandle qpHandle,
    struct TypicalQp* localQpInfo, struct TypicalQp* remoteQpInfo)
{
    return HCCL_E_INTERNAL;
}

/* ===== Stub for HrtRaQpDestroyWithoutCQ ===== */
static HcclResult stub_HrtRaQpDestroyWithoutCQ_success(QpHandle handle)
{
    return HCCL_SUCCESS;
}

static HcclResult stub_HrtRaQpDestroyWithoutCQ_fail(QpHandle handle)
{
    return HCCL_E_INTERNAL;
}

/* ===== Stub for HrtRaQpDestroy ===== */
static HcclResult stub_HrtRaQpDestroy_success(QpHandle handle)
{
    return HCCL_SUCCESS;
}

/* ===== Stub for CreateQpWithCQConfig ===== */
static HcclResult stub_CreateQpWithCQConfig_success(RdmaHandle rdmaHandle, s32 qpMode,
    const QpConfigWithCQInfo& qpConfig, QpHandle &qpHandle, struct TypicalQp& qpInfo)
{
    qpHandle = reinterpret_cast<QpHandle>(0xBEEF0001);
    qpInfo.qpn = 100;
    return HCCL_SUCCESS;
}

static HcclResult stub_CreateQpWithCQConfig_fail(RdmaHandle rdmaHandle, s32 qpMode,
    const QpConfigWithCQInfo& qpConfig, QpHandle &qpHandle, struct TypicalQp& qpInfo)
{
    return HCCL_E_INTERNAL;
}

/* ===== Stub for DestroyTypicalCq ===== */
static HcclResult stub_DestroyTypicalCq_success(RdmaHandle rdmaHandle, u32 cqn, void *cqHandle)
{
    return HCCL_SUCCESS;
}

/* ===== Stub for CreateTypicalCq ===== */
static HcclResult stub_CreateTypicalCq_success(RdmaHandle rdmaHandle, u32 cqDepth, u32 &cqn, void **cqHandle)
{
    cqn = 42;
    *cqHandle = reinterpret_cast<void*>(0xDEAD0001);
    return HCCL_SUCCESS;
}

/* ==================================================================
 * Test Fixture
 * ================================================================== */
class TypicalQpManagerTest : public testing::Test {
protected:
    virtual void SetUp()
    {
        std::cout << "TypicalQpManagerTest SetUP" << std::endl;
    }
    virtual void TearDown()
    {
        TypicalQpManager& instance = TypicalQpManager::GetInstance();
        ClearAllMaps(instance);
        GlobalMockObject::verify();
        std::cout << "TypicalQpManagerTest TearDown" << std::endl;
    }
};

/* ==================================================================
 * 1. GetVerbsQpHandleByQpn Tests
 * ================================================================== */
TEST_F(TypicalQpManagerTest, GetVerbsQpHandleByQpn_Success)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);

    // Pre-populate verbsQpMap_ with a valid entry
    struct TypicalQp qpInfo{};
    qpInfo.qpn = 42;
    QpHandle qpHandle = reinterpret_cast<QpHandle>(0xABCD0001);
    instance.verbsQpMap_[42] = std::make_pair(qpInfo, qpHandle);

    QpHandle result = nullptr;
    EXPECT_EQ(instance.GetVerbsQpHandleByQpn(42, result), HCCL_SUCCESS);
    EXPECT_EQ(result, qpHandle);
}

TEST_F(TypicalQpManagerTest, GetVerbsQpHandleByQpn_QpnNotFound)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);
    ClearAllMaps(instance);

    QpHandle result = nullptr;
    EXPECT_EQ(instance.GetVerbsQpHandleByQpn(999, result), HCCL_E_NOT_FOUND);
}

TEST_F(TypicalQpManagerTest, GetVerbsQpHandleByQpn_NullQpHandleInMap)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);

    // Pre-populate verbsQpMap_ with a nullptr qpHandle
    struct TypicalQp qpInfo{};
    qpInfo.qpn = 43;
    instance.verbsQpMap_[43] = std::make_pair(qpInfo, nullptr);

    QpHandle result = nullptr;
    EXPECT_EQ(instance.GetVerbsQpHandleByQpn(43, result), HCCL_E_NOT_FOUND);
}

TEST_F(TypicalQpManagerTest, GetVerbsQpHandleByQpn_RdmaHandleFail)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_fail));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    instance.rdmaHandle_ = nullptr;

    QpHandle result = nullptr;
    EXPECT_NE(instance.GetVerbsQpHandleByQpn(1, result), HCCL_SUCCESS);
}

/* ==================================================================
 * 2. ModifyVerbsQp Tests
 * ================================================================== */
TEST_F(TypicalQpManagerTest, ModifyVerbsQp_Success)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));
    MOCKER(GetExternalInputRdmaRetryCnt).stubs().will(invoke(stub_GetExternalInputRdmaRetryCnt));
    MOCKER(GetExternalInputRdmaTimeOut).stubs().will(invoke(stub_GetExternalInputRdmaTimeOut));
    MOCKER(hrtRaTypicalQpModify).stubs().will(invoke(stub_hrtRaTypicalQpModify_success));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);

    // Pre-populate verbsQpMap_ so GetVerbsQpHandleByQpn succeeds
    struct TypicalQp qpInfo{};
    qpInfo.qpn = 1;
    QpHandle qpHandle = reinterpret_cast<QpHandle>(0xBEEF0001);
    instance.verbsQpMap_[1] = std::make_pair(qpInfo, qpHandle);

    struct TypicalQp localQp{};
    localQp.qpn = 1;
    struct TypicalQp remoteQp{};
    remoteQp.qpn = 2;

    EXPECT_EQ(instance.ModifyVerbsQp(localQp, remoteQp), HCCL_SUCCESS);
    // Verify SetQpRdmaRetryCfg was called on localQp
    EXPECT_EQ(localQp.retryCnt, 7u);
    EXPECT_EQ(localQp.retryTime, 14u);
}

TEST_F(TypicalQpManagerTest, ModifyVerbsQp_LocalQpnZero)
{
    TypicalQpManager& instance = TypicalQpManager::GetInstance();

    struct TypicalQp localQp{};
    localQp.qpn = 0;
    struct TypicalQp remoteQp{};
    remoteQp.qpn = 1;

    EXPECT_EQ(instance.ModifyVerbsQp(localQp, remoteQp), HCCL_E_PARA);
}

TEST_F(TypicalQpManagerTest, ModifyVerbsQp_RemoteQpnZero)
{
    TypicalQpManager& instance = TypicalQpManager::GetInstance();

    struct TypicalQp localQp{};
    localQp.qpn = 1;
    struct TypicalQp remoteQp{};
    remoteQp.qpn = 0;

    EXPECT_EQ(instance.ModifyVerbsQp(localQp, remoteQp), HCCL_E_PARA);
}

TEST_F(TypicalQpManagerTest, ModifyVerbsQp_GetVerbsQpHandleByQpnFails)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);
    ClearAllMaps(instance);  // verbsQpMap_ is empty, so GetVerbsQpHandleByQpn will fail

    struct TypicalQp localQp{};
    localQp.qpn = 42;
    struct TypicalQp remoteQp{};
    remoteQp.qpn = 2;

    EXPECT_EQ(instance.ModifyVerbsQp(localQp, remoteQp), HCCL_E_NOT_FOUND);
}

TEST_F(TypicalQpManagerTest, ModifyVerbsQp_HrtModifyFails)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));
    MOCKER(GetExternalInputRdmaRetryCnt).stubs().will(invoke(stub_GetExternalInputRdmaRetryCnt));
    MOCKER(GetExternalInputRdmaTimeOut).stubs().will(invoke(stub_GetExternalInputRdmaTimeOut));
    MOCKER(hrtRaTypicalQpModify).stubs().will(invoke(stub_hrtRaTypicalQpModify_fail));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);

    struct TypicalQp qpInfo{};
    qpInfo.qpn = 1;
    QpHandle qpHandle = reinterpret_cast<QpHandle>(0xBEEF0001);
    instance.verbsQpMap_[1] = std::make_pair(qpInfo, qpHandle);

    struct TypicalQp localQp{};
    localQp.qpn = 1;
    struct TypicalQp remoteQp{};
    remoteQp.qpn = 2;

    EXPECT_EQ(instance.ModifyVerbsQp(localQp, remoteQp), HCCL_E_INTERNAL);
}

/* ==================================================================
 * 3. CreateQpWithCQ Tests (verbsQpMap_ insertion)
 * ================================================================== */
TEST_F(TypicalQpManagerTest, CreateQpWithCQ_InsertsIntoVerbsQpMap)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));
    MOCKER(CreateQpWithCQConfig).stubs().will(invoke(stub_CreateQpWithCQConfig_success));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);
    ClearAllMaps(instance);

    struct TypicalQp qpInfo{};
    QpConfigWithCQInfo qpConfig{};

    EXPECT_EQ(instance.CreateQpWithCQ(qpInfo, qpConfig), HCCL_SUCCESS);
    EXPECT_EQ(qpInfo.qpn, 100u);

    // Verify entry is in verbsQpMap_, NOT in qpMap_
    EXPECT_EQ(instance.verbsQpMap_.size(), 1u);
    EXPECT_EQ(instance.qpMap_.size(), 0u);
    EXPECT_NE(instance.verbsQpMap_.find(100), instance.verbsQpMap_.end());
}

TEST_F(TypicalQpManagerTest, CreateQpWithCQ_CreateFails)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));
    MOCKER(CreateQpWithCQConfig).stubs().will(invoke(stub_CreateQpWithCQConfig_fail));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);
    ClearAllMaps(instance);

    struct TypicalQp qpInfo{};
    QpConfigWithCQInfo qpConfig{};

    EXPECT_EQ(instance.CreateQpWithCQ(qpInfo, qpConfig), HCCL_E_INTERNAL);
    // verbsQpMap_ should remain empty on failure
    EXPECT_EQ(instance.verbsQpMap_.size(), 0u);
}

/* ==================================================================
 * 4. DestroyQpWithoutCQ Tests (verbsQpMap_ erase)
 * ================================================================== */
TEST_F(TypicalQpManagerTest, DestroyQpWithoutCQ_Success)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));
    MOCKER(HrtRaQpDestroyWithoutCQ).stubs().will(invoke(stub_HrtRaQpDestroyWithoutCQ_success));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);

    // Pre-populate verbsQpMap_ with an entry
    struct TypicalQp qpInfo{};
    qpInfo.qpn = 100;
    QpHandle qpHandle = reinterpret_cast<QpHandle>(0xBEEF0001);
    instance.verbsQpMap_[100] = std::make_pair(qpInfo, qpHandle);

    EXPECT_EQ(instance.verbsQpMap_.size(), 1u);

    EXPECT_EQ(instance.DestroyQpWithoutCQ(qpInfo), HCCL_SUCCESS);
    // Verify entry was erased from verbsQpMap_
    EXPECT_EQ(instance.verbsQpMap_.size(), 0u);
    EXPECT_EQ(instance.verbsQpMap_.find(100), instance.verbsQpMap_.end());
}

TEST_F(TypicalQpManagerTest, DestroyQpWithoutCQ_QpnZero)
{
    TypicalQpManager& instance = TypicalQpManager::GetInstance();

    struct TypicalQp qpInfo{};
    qpInfo.qpn = 0;

    EXPECT_EQ(instance.DestroyQpWithoutCQ(qpInfo), HCCL_E_PARA);
}

TEST_F(TypicalQpManagerTest, DestroyQpWithoutCQ_QpnNotFound)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);
    ClearAllMaps(instance);

    struct TypicalQp qpInfo{};
    qpInfo.qpn = 999;

    EXPECT_EQ(instance.DestroyQpWithoutCQ(qpInfo), HCCL_E_NOT_FOUND);
}

TEST_F(TypicalQpManagerTest, DestroyQpWithoutCQ_HrtDestroyFails)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));
    MOCKER(HrtRaQpDestroyWithoutCQ).stubs().will(invoke(stub_HrtRaQpDestroyWithoutCQ_fail));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);

    struct TypicalQp qpInfo{};
    qpInfo.qpn = 100;
    QpHandle qpHandle = reinterpret_cast<QpHandle>(0xBEEF0001);
    instance.verbsQpMap_[100] = std::make_pair(qpInfo, qpHandle);

    EXPECT_EQ(instance.DestroyQpWithoutCQ(qpInfo), HCCL_E_INTERNAL);
    // verbsQpMap_ should NOT be erased on failure (erase happens AFTER destroy)
    // Actually, looking at the code: it DOES erase before returning...
    // Let me re-check: the code does `verbsQpMap_.erase(qpInfo.qpn);` BEFORE the CHK_PRT_RET that checks HrtRaQpDestroyWithoutCQ result?
    // No - looking at the code again:
    //   HcclResult ret = HrtRaQpDestroyWithoutCQ(qpHandle);
    //   CHK_PRT_RET(ret != HCCL_SUCCESS, ..., HCCL_E_INTERNAL);  // returns here on failure, before erase
    //   verbsQpMap_.erase(qpInfo.qpn);  // only erases on success
    // So on failure the entry should still be there.
    EXPECT_EQ(instance.verbsQpMap_.size(), 1u);
}

/* ==================================================================
 * 5. Destructor Tests
 * ================================================================== */
TEST_F(TypicalQpManagerTest, Destructor_CleansUpVerbsQpMap)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER(HrtRaQpDestroyWithoutCQ).stubs().will(invoke(stub_HrtRaQpDestroyWithoutCQ_success));
    MOCKER(HrtRaQpDestroy).stubs().will(invoke(stub_HrtRaQpDestroy_success));
    MOCKER(DestroyTypicalCq).stubs().will(invoke(stub_DestroyTypicalCq_success));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();

    // Populate qpMap_ (regular QP - destroyed with HrtRaQpDestroy)
    struct TypicalQp qpInfo1{};
    qpInfo1.qpn = 10;
    QpHandle qpHandle1 = reinterpret_cast<QpHandle>(0x1001);
    instance.qpMap_[10] = std::make_pair(qpInfo1, qpHandle1);

    // Populate verbsQpMap_ (Verbs QP - destroyed with HrtRaQpDestroyWithoutCQ)
    struct TypicalQp qpInfo2{};
    qpInfo2.qpn = 20;
    QpHandle qpHandle2 = reinterpret_cast<QpHandle>(0x2001);
    instance.verbsQpMap_[20] = std::make_pair(qpInfo2, qpHandle2);

    // Populate cqMap_ (CQ - destroyed with DestroyTypicalCq)
    AscendCQInfo cqInfo{};
    cqInfo.cqn = 30;
    void *cqHandle = reinterpret_cast<void*>(0x3001);
    instance.cqMap_[30] = std::make_pair(cqInfo, cqHandle);

    // Call destructor explicitly (private is public via #define)
    instance.~TypicalQpManager();

    // After destruction, all maps should be empty
    EXPECT_EQ(instance.verbsQpMap_.size(), 0u);
    EXPECT_EQ(instance.qpMap_.size(), 0u);
    EXPECT_EQ(instance.cqMap_.size(), 0u);
}

TEST_F(TypicalQpManagerTest, Destructor_SkipsNullQpHandles)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER(HrtRaQpDestroyWithoutCQ).stubs().will(invoke(stub_HrtRaQpDestroyWithoutCQ_success));
    MOCKER(HrtRaQpDestroy).stubs().will(invoke(stub_HrtRaQpDestroy_success));
    MOCKER(DestroyTypicalCq).stubs().will(invoke(stub_DestroyTypicalCq_success));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();

    // Populate verbsQpMap_ with one valid entry and one nullptr entry
    struct TypicalQp qpInfo1{};
    qpInfo1.qpn = 10;
    QpHandle qpHandle1 = reinterpret_cast<QpHandle>(0x1001);
    instance.verbsQpMap_[10] = std::make_pair(qpInfo1, qpHandle1);

    struct TypicalQp qpInfo2{};
    qpInfo2.qpn = 20;
    instance.verbsQpMap_[20] = std::make_pair(qpInfo2, nullptr);  // nullptr handle - should be skipped

    // Populate qpMap_ with one valid entry and one nullptr entry
    struct TypicalQp qpInfo3{};
    qpInfo3.qpn = 30;
    QpHandle qpHandle3 = reinterpret_cast<QpHandle>(0x3001);
    instance.qpMap_[30] = std::make_pair(qpInfo3, qpHandle3);

    struct TypicalQp qpInfo4{};
    qpInfo4.qpn = 40;
    instance.qpMap_[40] = std::make_pair(qpInfo4, nullptr);  // nullptr handle - should be skipped

    // Populate cqMap_ with one valid entry and one nullptr entry
    AscendCQInfo cqInfo1{};
    cqInfo1.cqn = 50;
    void *cqHandle1 = reinterpret_cast<void*>(0x5001);
    instance.cqMap_[50] = std::make_pair(cqInfo1, cqHandle1);

    AscendCQInfo cqInfo2{};
    cqInfo2.cqn = 60;
    instance.cqMap_[60] = std::make_pair(cqInfo2, nullptr);  // nullptr handle - should be skipped

    // Call destructor
    instance.~TypicalQpManager();

    // All maps should be cleared
    EXPECT_EQ(instance.verbsQpMap_.size(), 0u);
    EXPECT_EQ(instance.qpMap_.size(), 0u);
    EXPECT_EQ(instance.cqMap_.size(), 0u);
}

/* ==================================================================
 * 6. CreateCq Tests
 * ================================================================== */
TEST_F(TypicalQpManagerTest, CreateCq_InsertsIntoCqMap)
{
    MOCKER(hrtGetDevice).stubs().will(invoke(stub_hrtGetDevice_success));
    MOCKER_CPP(&RdmaResourceManager::GetRdmaHandle).stubs().will(invoke(stub_GetRdmaHandle_success));
    MOCKER(CreateTypicalCq).stubs().will(invoke(stub_CreateTypicalCq_success));

    TypicalQpManager& instance = TypicalQpManager::GetInstance();
    SetRdmaHandle(instance);
    ClearAllMaps(instance);

    AscendCQInfo cqInfo{};
    cqInfo.cqDepth = 128;

    EXPECT_EQ(instance.CreateCq(cqInfo), HCCL_SUCCESS);
    EXPECT_EQ(cqInfo.cqn, 42u);
    EXPECT_EQ(instance.cqMap_.size(), 1u);
}
