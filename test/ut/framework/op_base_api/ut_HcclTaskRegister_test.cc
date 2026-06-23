/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "hccl_api_base_test.h"
#include "op_base_v2.h"
#include "task_service.h"
#include "hostdpu/dpu_kernel_entrance.h"

class HcclTaskRegisterTest : public BaseInit {
public:
    void SetUp() override {
        BaseInit::SetUp();
        UT_USE_1SERVER_1RANK_AS_DEFAULT;
        MOCKER_CPP(GetExternalInputHcclEnableEntryLog)
            .stubs()
            .with(mockcpp::any())
            .will(returnValue(true));
    }

    void TearDown() override {
        BaseInit::TearDown();
        GlobalMockObject::verify();
    }
};

#ifdef __cplusplus
extern "C" {
#endif
extern int32_t HcclTaskRegister(HcclComm comm, const char *msgTag, Callback cb);
extern int32_t HcclTaskUnRegister(HcclComm comm, const char *msgTag);
#ifdef __cplusplus
}
#endif

HcclResult  HcclCheckTaskServiceExist(const std::string &commId, s32 deviceId)
{
    auto outerIt = g_taskServiceMap.find(commId);
    if (outerIt == g_taskServiceMap.end()) {
        HCCL_ERROR("[CheckTaskServiceExist] TaskService of CommId[%s] deviceId[%d] Not Found", commId.c_str(), deviceId);
        return HCCL_E_NOT_FOUND;
    }
    auto innerIt = outerIt->second.find(deviceId);
    if (innerIt == outerIt->second.end()) {
        HCCL_ERROR("[CheckTaskServiceExist] TaskService of CommId[%s] deviceId[%d] Not Found", commId.c_str(), deviceId);
        return HCCL_E_NOT_FOUND;
    }
    return HCCL_SUCCESS;
}
// HcclTaskRegister Tests (ascend910)

TEST_F(HcclTaskRegisterTest, Ut_HcclTaskRegister_When_CommIdNotFound_Expect_ReturnIsHCCL_E_NOT_FOUND)
{
    UT_COMM_CREATE_DEFAULT(comm);
    g_taskServiceMap.clear();
    
    MOCKER_CPP(&hccl::hcclComm::GetCommunicatorV2)
        .stubs()
        .will(returnValue(static_cast<void*>(nullptr)));
    int32_t ret = HcclTaskRegister(comm, "test_tag", [](uint64_t, int32_t) -> int32_t { return 0; });
    EXPECT_EQ(ret, HCCL_E_NOT_FOUND);
    Ut_Comm_Destroy(comm);
}

TEST_F(HcclTaskRegisterTest, Ut_HcclTaskRegister_When_DeviceIdNotFound_Expect_ReturnIsHCCL_E_NOT_FOUND)
{
    UT_COMM_CREATE_DEFAULT(comm);
    g_taskServiceMap.clear();
    MOCKER_CPP(&hccl::hcclComm::GetCommunicatorV2)
        .stubs()
        .will(returnValue(static_cast<void*>(nullptr)));
    hccl::hcclComm *hcclComm = static_cast<hccl::hcclComm *>(comm);
    std::string commId = hcclComm->GetIdentifier();
    auto taskService = std::make_unique<Hccl::TaskService>();
    g_taskServiceMap[commId][9999] = std::move(taskService);
    int32_t ret = HcclTaskRegister(comm, "test_tag", [](uint64_t, int32_t) -> int32_t { return 0; });
    EXPECT_EQ(ret, HCCL_E_NOT_FOUND);
    g_taskServiceMap.clear();
    Ut_Comm_Destroy(comm);
}

// HcclTaskUnRegister Tests (ascend910)

TEST_F(HcclTaskRegisterTest, Ut_HcclTaskUnRegister_When_CommIdNotFound_Expect_ReturnIsHCCL_E_NOT_FOUND)
{
    UT_COMM_CREATE_DEFAULT(comm);
    g_taskServiceMap.clear();
    MOCKER_CPP(&hccl::hcclComm::GetCommunicatorV2)
        .stubs()
        .will(returnValue(static_cast<void*>(nullptr)));
    int32_t ret = HcclTaskUnRegister(comm, "test_tag");
    EXPECT_EQ(ret, HCCL_E_NOT_FOUND);
    Ut_Comm_Destroy(comm);
}

TEST_F(HcclTaskRegisterTest, Ut_HcclTaskUnRegister_When_DeviceIdNotFound_Expect_ReturnIsHCCL_E_NOT_FOUND)
{
    UT_COMM_CREATE_DEFAULT(comm);
    g_taskServiceMap.clear();
    MOCKER_CPP(&hccl::hcclComm::GetCommunicatorV2)
        .stubs()
        .will(returnValue(static_cast<void*>(nullptr)));
    hccl::hcclComm *hcclComm = static_cast<hccl::hcclComm *>(comm);
    std::string commId = hcclComm->GetIdentifier();
    auto taskService = std::make_unique<Hccl::TaskService>();
    g_taskServiceMap[commId][9999] = std::move(taskService);
    int32_t ret = HcclTaskUnRegister(comm, "test_tag");
    EXPECT_EQ(ret, HCCL_E_NOT_FOUND);
    g_taskServiceMap.clear();
    Ut_Comm_Destroy(comm);
}
