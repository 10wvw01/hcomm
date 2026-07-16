/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

/**
 * UT: HcommCcuResDesc API — 6 public interfaces
 *
 *   HcommCcuInsResDescCreate / Destroy / SetNum / QueryNum / QueryDieId / QueryRemainResDesc
 */

#include <iostream>
#include "hccl_api_base_test.h"

#define private public
#define protected public

#include "log.h"
#include "hcom_common.h"
#include "ccu_device_pub.h"
#include "ccu_res.h"
#include "ccu_types.h"
#include "ccu_device_res.h"
#include "ccu_res_desc_mgr.h"
#include "resources/ccu/ccu_device/ccu_res_specs.h"
#include "resources/ccu/ccu_device/ccu_res_batch_allocator.h"
#include "ccu_instance_mgr.h"

#include "mocks/ccu_device_mock_utils.h"

#undef protected
#undef private

using namespace hcomm;

class HcommCcuResDescApiTest : public BaseInit {
public:
    void SetUp() override {
        GlobalMockObject::verify();
        BaseInit::SetUp();
        // 将 enableEntryLog 默认返回 true
        MOCKER(GetExternalInputHcclEnableEntryLog)
            .stubs()
            .with(mockcpp::any())
            .will(returnValue(true));
        // 打桩 HcclGetThreadDeviceId → devLogicId = 0 (CCU 测试通用)
        MOCKER(HcclGetThreadDeviceId).stubs().will(returnValue(0));

        // 初始化 CcuResSpecifications (dieId=0 启用, 设置各资源容量)
        auto &specs = hcomm::CcuResSpecifications::GetInstance(0);
        specs.Init();
        specs.dieEnableFlags_[0] = true;
        specs.resSpecs_[0].loopEngineNum = 200;
        specs.resSpecs_[0].msNum = 1536;
        specs.resSpecs_[0].ckeNum = 1024;
        specs.resSpecs_[0].xnNum = 400;
        specs.resSpecs_[0].gsaNum = 400;
        specs.resSpecs_[0].missionNum = 64;
        specs.resSpecs_[0].instructionNum = 65536;

        // 清除残留描述符
        auto &mgr = CcuInstanceMgr::GetInstance(0).GetResDescMgr();
        mgr.Deinit();
    }
    void TearDown() override {
        auto &mgr = CcuInstanceMgr::GetInstance(0).GetResDescMgr();
        mgr.Deinit();
        BaseInit::TearDown();
        GlobalMockObject::verify();
    }
};

// ═══════════════════════════════════════════════════════════
// 1. HcommCcuInsResDescCreate
// ═══════════════════════════════════════════════════════════

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescCreate_When_DieIdZero_Expect_Success)
{
    HcommCcuResDescHandle handle = 0;
    CcuResult ret = HcommCcuInsResDescCreate(0, &handle);
    EXPECT_EQ(ret, CCU_SUCCESS);
    EXPECT_NE(handle, 0u);
    HcommCcuInsResDescDestroy(handle);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescCreate_When_ResDescNull_Expect_CCU_E_PTR)
{
    CcuResult ret = HcommCcuInsResDescCreate(0, nullptr);
    EXPECT_EQ(ret, CCU_E_PTR);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescCreate_When_DieIdInvalid_Expect_CCU_E_PARA)
{
    HcommCcuResDescHandle handle = 0;
    CcuResult ret = HcommCcuInsResDescCreate(CCU_MAX_IODIE_NUM, &handle);
    EXPECT_EQ(ret, CCU_E_PARA);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescCreate_When_Multiple_Expect_DifferentHandles)
{
    HcommCcuResDescHandle h1 = 0, h2 = 0;
    EXPECT_EQ(HcommCcuInsResDescCreate(0, &h1), CCU_SUCCESS);
    EXPECT_EQ(HcommCcuInsResDescCreate(0, &h2), CCU_SUCCESS);
    EXPECT_NE(h1, h2);
    HcommCcuInsResDescDestroy(h1);
    HcommCcuInsResDescDestroy(h2);
}

// ═══════════════════════════════════════════════════════════
// 2. HcommCcuInsResDescDestroy
// ═══════════════════════════════════════════════════════════

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescDestroy_When_ValidHandle_Expect_Success)
{
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);
    CcuResult ret = HcommCcuInsResDescDestroy(handle);
    EXPECT_EQ(ret, CCU_SUCCESS);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescDestroy_When_Unregistered_Expect_CCU_E_NOT_FOUND)
{
    // 0 是合法 ID 值但未注册
    CcuResult ret = HcommCcuInsResDescDestroy(0);
    EXPECT_EQ(ret, CCU_E_NOT_FOUND);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescDestroy_When_DoubleDestroy_Expect_Error)
{
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);
    HcommCcuInsResDescDestroy(handle);
    CcuResult ret = HcommCcuInsResDescDestroy(handle);
    EXPECT_EQ(ret, CCU_E_NOT_FOUND);
}

// ═══════════════════════════════════════════════════════════
// 3. HcommCcuInsResDescSetNum
// ═══════════════════════════════════════════════════════════

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescSetNum_When_AllTypes_Expect_Success)
{
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);

    struct { HcommCcuResType type; uint32_t val; } cases[] = {
        {HCOMM_CCU_RES_TYPE_LOOP,        8},
        {HCOMM_CCU_RES_TYPE_CCU_BUF,    16},
        {HCOMM_CCU_RES_TYPE_VARIABLE,   24},
        {HCOMM_CCU_RES_TYPE_ADDRESS,    32},
        {HCOMM_CCU_RES_TYPE_EVENT,      40},
        {HCOMM_CCU_RES_TYPE_CCU_THREAD, 48},
        {HCOMM_CCU_RES_TYPE_INSTRUCTION, 56},
    };
    for (auto &c : cases) {
        EXPECT_EQ(HcommCcuInsResDescSetNum(handle, c.type, c.val), CCU_SUCCESS);
    }
    for (auto &c : cases) {
        uint32_t num = 0;
        EXPECT_EQ(HcommCcuInsResDescQueryNum(handle, c.type, &num), CCU_SUCCESS);
        EXPECT_EQ(num, c.val);
    }
    HcommCcuInsResDescDestroy(handle);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescSetNum_When_ResNumZero_Expect_Success)
{
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);
    EXPECT_EQ(HcommCcuInsResDescSetNum(handle, HCOMM_CCU_RES_TYPE_LOOP, 100), CCU_SUCCESS);
    EXPECT_EQ(HcommCcuInsResDescSetNum(handle, HCOMM_CCU_RES_TYPE_LOOP, 0), CCU_SUCCESS);

    uint32_t num = 999;
    HcommCcuInsResDescQueryNum(handle, HCOMM_CCU_RES_TYPE_LOOP, &num);
    EXPECT_EQ(num, 0u);
    HcommCcuInsResDescDestroy(handle);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescSetNum_When_InvalidType_Expect_CCU_E_PARA)
{
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);
    CcuResult ret = HcommCcuInsResDescSetNum(handle, HCOMM_CCU_RES_TYPE_INVALID, 10);
    EXPECT_EQ(ret, CCU_E_PARA);
    HcommCcuInsResDescDestroy(handle);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescSetNum_When_HandleUnregistered_Expect_Error)
{
    CcuResult ret = HcommCcuInsResDescSetNum(9999, HCOMM_CCU_RES_TYPE_LOOP, 10);
    EXPECT_NE(ret, CCU_SUCCESS);
}

// ═══════════════════════════════════════════════════════════
// 4. HcommCcuInsResDescQueryNum
// ═══════════════════════════════════════════════════════════

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescQueryNum_When_NeverSet_Expect_Zero)
{
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);
    uint32_t num = 999;
    EXPECT_EQ(HcommCcuInsResDescQueryNum(handle, HCOMM_CCU_RES_TYPE_LOOP, &num), CCU_SUCCESS);
    EXPECT_EQ(num, 0u);
    HcommCcuInsResDescDestroy(handle);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescQueryNum_When_NumNull_Expect_CCU_E_PTR)
{
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);
    CcuResult ret = HcommCcuInsResDescQueryNum(handle, HCOMM_CCU_RES_TYPE_LOOP, nullptr);
    EXPECT_EQ(ret, CCU_E_PTR);
    HcommCcuInsResDescDestroy(handle);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescQueryNum_When_HandleUnregistered_Expect_CCU_E_NOT_FOUND)
{
    uint32_t num = 0;
    CcuResult ret = HcommCcuInsResDescQueryNum(0, HCOMM_CCU_RES_TYPE_LOOP, &num);
    EXPECT_EQ(ret, CCU_E_NOT_FOUND);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescQueryNum_When_ResTypeInvalid_Expect_CCU_E_PARA)
{
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);
    uint32_t num = 0;
    CcuResult ret = HcommCcuInsResDescQueryNum(handle, HCOMM_CCU_RES_TYPE_INVALID, &num);
    EXPECT_EQ(ret, CCU_E_PARA);
    HcommCcuInsResDescDestroy(handle);
}

// ═══════════════════════════════════════════════════════════
// 5. HcommCcuInsResDescQueryDieId
// ═══════════════════════════════════════════════════════════

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescQueryDieId_When_DieIdZero_Expect_Zero)
{
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);
    uint32_t dieId = 999;
    EXPECT_EQ(HcommCcuInsResDescQueryDieId(handle, &dieId), CCU_SUCCESS);
    EXPECT_EQ(dieId, 0u);
    HcommCcuInsResDescDestroy(handle);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescQueryDieId_When_DieIdOne_Expect_One)
{
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(1, &handle);
    uint32_t dieId = 999;
    EXPECT_EQ(HcommCcuInsResDescQueryDieId(handle, &dieId), CCU_SUCCESS);
    EXPECT_EQ(dieId, 1u);
    HcommCcuInsResDescDestroy(handle);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescQueryDieId_When_DieIdNull_Expect_CCU_E_PTR)
{
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);
    CcuResult ret = HcommCcuInsResDescQueryDieId(handle, nullptr);
    EXPECT_EQ(ret, CCU_E_PTR);
    HcommCcuInsResDescDestroy(handle);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuInsResDescQueryDieId_When_HandleUnregistered_Expect_CCU_E_NOT_FOUND)
{
    uint32_t dieId = 0;
    CcuResult ret = HcommCcuInsResDescQueryDieId(0, &dieId);
    EXPECT_EQ(ret, CCU_E_NOT_FOUND);
}

// ═══════════════════════════════════════════════════════════
// 6. HcommCcuQueryRemainResDesc
// ═══════════════════════════════════════════════════════════

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuQueryRemainResDesc_When_NoAllocations_Expect_ResNumFilled)
{
    // CcuResult CcuGetDieEnableInfo(int32_t deviceLogicId, uint8_t dieId, bool &enableFlag)
    MOCKER(CcuGetDieEnableInfo)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), outBound(true))
        .will(returnValue(CCU_SUCCESS));
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);

    CcuResult ret = HcommCcuQueryRemainResDesc(handle);
    EXPECT_EQ(ret, CCU_SUCCESS);

    // 无分配 → 最大连续空闲 = 总容量
    uint32_t num = 0;
    HcommCcuInsResDescQueryNum(handle, HCOMM_CCU_RES_TYPE_LOOP, &num);
    EXPECT_EQ(num, 200u);
    HcommCcuInsResDescQueryNum(handle, HCOMM_CCU_RES_TYPE_CCU_BUF, &num);
    EXPECT_EQ(num, 1536u);
    HcommCcuInsResDescQueryNum(handle, HCOMM_CCU_RES_TYPE_INSTRUCTION, &num);
    EXPECT_EQ(num, 65536u);

    HcommCcuInsResDescDestroy(handle);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuQueryRemainResDesc_When_WithAllocations_Expect_MaxContiguousGap)
{
    // 注入已分配区间 [{0,50}, {100,100}, {600,100}] 到 handleMap_
    // totalCapacity=1000 → 空闲段: [50,100)=50, [200,600)=400, [700,1000)=300 → maxGap=400
    auto repo = std::make_unique<CcuResRepository>();
    repo->loopEngine[0] = {{0, 50}, {100, 100}, {600, 100}};
    auto &allocator = hcomm::CcuResBatchAllocator::GetInstance(0);
    allocator.handleMap_.emplace(reinterpret_cast<uintptr_t>(repo.get()), std::move(repo));

    // 调整 loopEngine 容量为 1000（匹配 STC 预期）
    auto &specs = CcuResSpecifications::GetInstance(0);
    uint32_t origLoopNum = specs.resSpecs_[0].loopEngineNum;
    specs.resSpecs_[0].loopEngineNum = 1000;

    MOCKER(CcuGetDieEnableInfo)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), outBound(true))
        .will(returnValue(CCU_SUCCESS));

    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);

    CcuResult ret = HcommCcuQueryRemainResDesc(handle);
    EXPECT_EQ(ret, CCU_SUCCESS);

    uint32_t num = 0;
    HcommCcuInsResDescQueryNum(handle, HCOMM_CCU_RES_TYPE_LOOP, &num);
    EXPECT_EQ(num, 400u) << "max contiguous gap should be 400 ([200,600))";

    HcommCcuInsResDescDestroy(handle);

    // 恢复原始值 + 清理注入的 handleMap_
    specs.resSpecs_[0].loopEngineNum = origLoopNum;
    allocator.handleMap_.clear();
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuQueryRemainResDesc_When_HandleUnregistered_Expect_Error)
{
    MOCKER(CcuGetDieEnableInfo)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), outBound(true))
        .will(returnValue(CCU_SUCCESS));
    CcuResult ret = HcommCcuQueryRemainResDesc(9999);
    EXPECT_NE(ret, CCU_SUCCESS);
}

TEST_F(HcommCcuResDescApiTest, Ut_HcommCcuQueryRemainResDesc_When_DieIdInvalid_Expect_CCU_E_PARA)
{
    MOCKER(CcuGetDieEnableInfo)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), outBound(false))
        .will(returnValue(CCU_SUCCESS));
    HcommCcuResDescHandle handle = 0;
    HcommCcuInsResDescCreate(0, &handle);
    CcuResult ret = HcommCcuQueryRemainResDesc(handle);
    EXPECT_NE(ret, CCU_SUCCESS);
    HcommCcuInsResDescDestroy(handle);
}
