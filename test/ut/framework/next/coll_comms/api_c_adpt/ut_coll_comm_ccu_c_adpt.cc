/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

#include <memory>
#include <stdexcept>

#define private public
#include "hccl_comm_pub.h"
#include "coll_comm.h"
#include "my_rank.h"
#include "ccu_instance_mgr.h"
#undef private

#include "hccl/hccl_ccu_res.h"

using namespace hccl;
using namespace hcomm;

class HcclCommAssignCcuInsTest : public testing::Test {
protected:
    void TearDown() override
    {
        if (myRank_ != nullptr) {
            myRank_->ccuInsHandle_ = 0;
        }
        CcuInstanceMgr::GetInstance(0).Deinit();
        GlobalMockObject::verify();
    }

    HcclComm BuildComm(bool isCommunicatorV2 = true, bool hasCollComm = true, bool hasMyRank = true,
        CcuInsHandle currentInsHandle = 0)
    {
        comm_ = std::make_unique<hcclComm>(0, 0, "assign_ccu_ut");
        comm_->devType_ = isCommunicatorV2 ? DevType::DEV_TYPE_950 : DevType::DEV_TYPE_COUNT;

        if (!hasCollComm) {
            return static_cast<HcclComm>(comm_.get());
        }

        comm_->collComm_ = std::make_unique<CollComm>(nullptr, 0, "assign_ccu_ut",
            ManagerCallbacks{}, CollCommInitMode::simpleMode);
        comm_->collComm_->deviceLogicId_ = 0;
        if (!hasMyRank) {
            return static_cast<HcclComm>(comm_.get());
        }

        myRank_ = std::make_shared<MyRank>(nullptr, 0, comm_->collComm_->config_,
            ManagerCallbacks{}, nullptr, nullptr);
        myRank_->ccuInsHandle_ = currentInsHandle;
        comm_->collComm_->myRank_ = myRank_;
        return static_cast<HcclComm>(comm_.get());
    }

    void MockCcuInstanceFound(CcuInsHandle insHandle = validInsHandle_)
    {
        auto &mgr = CcuInstanceMgr::GetInstance(0);
        mgr.initializedFlag_ = true;
        mgr.insMap_.emplace(insHandle, std::make_unique<CcuInstance>(CcuInstanceType::CCU_SCHED));
    }

    void MockCcuInstanceNotFound()
    {
        CcuInstanceMgr::GetInstance(0).Deinit();
    }

    void ResetComm()
    {
        myRank_ = nullptr;
        comm_ = nullptr;
    }

    static constexpr CcuInsHandle validInsHandle_ = 100;
    std::unique_ptr<hcclComm> comm_;
    std::shared_ptr<MyRank> myRank_;
};

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CommHasNoCcuInstance_Expect_ReturnIsHCCL_SUCCESS)
{
    constexpr CcuInsHandle insHandle = validInsHandle_;
    HcclComm comm = BuildComm(true, true, true, 0);
    MockCcuInstanceFound();

    HcclResult ret = HcclCommAssignCcuIns(comm, insHandle);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(myRank_->GetCcuInstance(), insHandle);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_AssignSuccessAndCommDestroyed_Expect_DestroyCcuInstanceOnce)
{
    constexpr CcuInsHandle insHandle = validInsHandle_;
    HcclComm comm = BuildComm(true, true, true, 0);
    MockCcuInstanceFound(insHandle);

    HcclResult ret = HcclCommAssignCcuIns(comm, insHandle);
    ASSERT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(myRank_->GetCcuInstance(), insHandle);
    EXPECT_NE(CcuInstanceMgr::GetInstance(0).Get(insHandle), nullptr);

    ResetComm();

    EXPECT_EQ(CcuInstanceMgr::GetInstance(0).Get(insHandle), nullptr);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CommIsNull_Expect_ReturnIsHCCL_E_PTR)
{
    constexpr CcuInsHandle insHandle = 1;

    HcclResult ret = HcclCommAssignCcuIns(nullptr, insHandle);

    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_InsHandleIsZero_Expect_ReturnIsHCCL_E_PARA)
{
    HcclComm comm = BuildComm();

    HcclResult ret = HcclCommAssignCcuIns(comm, 0);

    EXPECT_EQ(ret, HCCL_E_PARA);
    EXPECT_EQ(myRank_->GetCcuInstance(), 0);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CommIsNotV2_Expect_ReturnIsHCCL_E_NOT_SUPPORT)
{
    constexpr CcuInsHandle insHandle = 1;
    HcclComm comm = BuildComm(false);

    HcclResult ret = HcclCommAssignCcuIns(comm, insHandle);

    EXPECT_EQ(ret, HCCL_E_NOT_SUPPORT);
    EXPECT_EQ(myRank_->GetCcuInstance(), 0);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CollCommIsNull_Expect_ReturnIsHCCL_E_PTR)
{
    constexpr CcuInsHandle insHandle = 1;
    HcclComm comm = BuildComm(true, false);

    HcclResult ret = HcclCommAssignCcuIns(comm, insHandle);

    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_MyRankIsNull_Expect_ReturnIsHCCL_E_PTR)
{
    constexpr CcuInsHandle insHandle = 1;
    HcclComm comm = BuildComm(true, true, false);

    HcclResult ret = HcclCommAssignCcuIns(comm, insHandle);

    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_InsHandleNotFound_Expect_ReturnIsHCCL_E_NOT_FOUND)
{
    constexpr CcuInsHandle insHandle = validInsHandle_;
    HcclComm comm = BuildComm(true, true, true, 0);
    MockCcuInstanceNotFound();

    HcclResult ret = HcclCommAssignCcuIns(comm, insHandle);

    EXPECT_EQ(ret, HCCL_E_NOT_FOUND);
    EXPECT_EQ(myRank_->GetCcuInstance(), 0);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CommHasDifferentCcuInstance_Expect_ReturnIsHCCL_E_PARA)
{
    constexpr CcuInsHandle oldInsHandle = validInsHandle_;
    constexpr CcuInsHandle newInsHandle = 200;
    HcclComm comm = BuildComm(true, true, true, oldInsHandle);
    MockCcuInstanceFound(newInsHandle);

    HcclResult ret = HcclCommAssignCcuIns(comm, newInsHandle);

    EXPECT_EQ(ret, HCCL_E_PARA);
    EXPECT_EQ(myRank_->GetCcuInstance(), oldInsHandle);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CommHasSameCcuInstance_Expect_ReturnIsHCCL_E_PARA)
{
    constexpr CcuInsHandle insHandle = validInsHandle_;
    HcclComm comm = BuildComm(true, true, true, insHandle);
    MockCcuInstanceFound();

    HcclResult ret = HcclCommAssignCcuIns(comm, insHandle);

    EXPECT_EQ(ret, HCCL_E_PARA);
    EXPECT_EQ(myRank_->GetCcuInstance(), insHandle);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_InternalExceptionOccurs_Expect_ReturnIsHCCL_E_INTERNAL)
{
    constexpr CcuInsHandle oldInsHandle = validInsHandle_;
    constexpr CcuInsHandle newInsHandle = 200;
    HcclComm comm = BuildComm(true, true, true, oldInsHandle);

    MOCKER_CPP(&CcuInstanceMgr::Get)
        .stubs()
        .with(newInsHandle)
        .will(throws(std::logic_error("test exception")));

    HcclResult ret = HcclCommAssignCcuIns(comm, newInsHandle);

    EXPECT_EQ(ret, HCCL_E_INTERNAL);
    EXPECT_EQ(myRank_->GetCcuInstance(), oldInsHandle);
}
