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

#include <condition_variable>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>

#define private public
#include "hccl_comm_pub.h"
#include "coll_comm.h"
#include "my_rank.h"
#include "ccu_instance_mgr.h"
#undef private

#include "ccu_device_pub.h"
#include "ccu_device_res.h"
#include "hcom_common.h"
#include "hccl/hccl_ccu_res.h"

using namespace hccl;
using namespace hcomm;

namespace {

struct DestroyObservation {
    MyRank *myRank{nullptr};
    CcuInstanceMgr *mgr{nullptr};
    bool called{false};
};

DestroyObservation *g_destroyObservation{nullptr};

CcuResult ObserveHcommCcuInsDestroy(CcuInsHandle insHandle)
{
    if (g_destroyObservation == nullptr) {
        return CcuResult::CCU_E_INTERNAL;
    }

    g_destroyObservation->called = true;
    EXPECT_EQ(g_destroyObservation->myRank->rankPairMgr_, nullptr);
    EXPECT_EQ(g_destroyObservation->myRank->endpointMgr_, nullptr);
    EXPECT_EQ(g_destroyObservation->myRank->ccuInsHandle_, 0);
    return g_destroyObservation->mgr->Destroy(insHandle);
}

class StartGate {
public:
    explicit StartGate(uint32_t participantNum) : participantNum_(participantNum) {}

    void ArriveAndWait()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        ++arrivedNum_;
        condition_.notify_all();
        condition_.wait(lock, [this]() { return released_; });
    }

    void ReleaseWhenReady()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        condition_.wait(lock, [this]() { return arrivedNum_ == participantNum_; });
        released_ = true;
        condition_.notify_all();
    }

private:
    const uint32_t participantNum_;
    uint32_t arrivedNum_{0};
    bool released_{false};
    std::mutex mutex_;
    std::condition_variable condition_;
};

} // namespace

class HcclCommAssignCcuInsTest : public testing::Test {
protected:
    struct CommContext {
        HcclComm Handle() const
        {
            return static_cast<HcclComm>(comm.get());
        }

        std::unique_ptr<hcclComm> comm;
        std::shared_ptr<MyRank> myRank;
    };

    void SetUp() override
    {
        CcuInstanceMgr::GetInstance(0).Deinit();
        CcuInstanceMgr::GetInstance(MAX_MODULE_DEVICE_NUM).Deinit();
        MOCKER(HcclGetThreadDeviceId).stubs().will(returnValue(0));
    }

    void TearDown() override
    {
        g_destroyObservation = nullptr;
        CcuInstanceMgr::GetInstance(0).Deinit();
        CcuInstanceMgr::GetInstance(MAX_MODULE_DEVICE_NUM).Deinit();
        GlobalMockObject::verify();
    }

    CommContext BuildComm(bool isCommunicatorV2 = true, bool hasCollComm = true, bool hasMyRank = true,
        CcuInsHandle currentInsHandle = 0, int32_t deviceLogicId = 0)
    {
        CommContext context;
        context.comm = std::make_unique<hcclComm>(0, 0, "assign_ccu_ut");
        context.comm->devType_ = isCommunicatorV2 ? DevType::DEV_TYPE_950 : DevType::DEV_TYPE_COUNT;

        if (!hasCollComm) {
            return context;
        }

        context.comm->collComm_ = std::make_unique<CollComm>(nullptr, 0, "assign_ccu_ut",
            ManagerCallbacks{}, CollCommInitMode::simpleMode);
        context.comm->collComm_->deviceLogicId_ = deviceLogicId;
        if (!hasMyRank) {
            return context;
        }

        context.myRank = std::make_shared<MyRank>(nullptr, 0, context.comm->collComm_->config_,
            ManagerCallbacks{}, nullptr, nullptr);
        context.myRank->ccuInsHandle_ = currentInsHandle;
        context.comm->collComm_->myRank_ = context.myRank;
        return context;
    }

    CcuInstance *InsertLightInstance(CcuInsHandle insHandle = validInsHandle_, uint32_t bindRefCount = 0,
        bool observeDestruction = false, int32_t deviceLogicId = 0)
    {
        auto &mgr = CcuInstanceMgr::GetInstance(deviceLogicId);
        mgr.initializedFlag_ = true;
        auto instance = std::make_unique<CcuInstance>(CcuInstanceType::CCU_SCHED);
        instance->bindRefCount_ = bindRefCount;
        if (observeDestruction) {
            instance->devLogicId_ = deviceLogicId;
            instance->ccuDrvHandle_ = std::shared_ptr<CcuDrvHandle>(
                reinterpret_cast<CcuDrvHandle *>(static_cast<uintptr_t>(1)), [](CcuDrvHandle *) {});
        }
        auto *instancePtr = instance.get();
        mgr.insMap_.emplace(insHandle, std::move(instance));
        return instancePtr;
    }

    static void ReleaseMyRank(CommContext &context)
    {
        context.comm->collComm_->myRank_.reset();
        context.myRank.reset();
    }

    static void ClearCcuHandle(CommContext &context)
    {
        if (context.myRank != nullptr) {
            context.myRank->ccuInsHandle_ = 0;
        }
    }

    static constexpr CcuInsHandle validInsHandle_ = 100;
};

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CommHasNoCcuInstance_Expect_ReturnIsHCCL_SUCCESS)
{
    auto context = BuildComm();
    auto *instance = InsertLightInstance();

    HcclResult ret = HcclCommAssignCcuIns(context.Handle(), validInsHandle_);
    CcuInsHandle queriedHandle = 0;
    uint32_t insNum = 0;
    HcclResult queryRet = HcclCommQueryCcuIns(context.Handle(), &queriedHandle, &insNum);

    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(queryRet, HCCL_SUCCESS);
    EXPECT_EQ(queriedHandle, validInsHandle_);
    EXPECT_EQ(insNum, 1);
    EXPECT_EQ(context.myRank->GetCcuInstance(), validInsHandle_);
    EXPECT_EQ(instance->bindRefCount_, 1);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_TwoCommsAssignSameInstance_Expect_BindRefCountIsTwo)
{
    auto contextA = BuildComm();
    auto contextB = BuildComm();
    auto *instance = InsertLightInstance();

    HcclResult retA = HcclCommAssignCcuIns(contextA.Handle(), validInsHandle_);
    HcclResult retB = HcclCommAssignCcuIns(contextB.Handle(), validInsHandle_);

    EXPECT_EQ(retA, HCCL_SUCCESS);
    EXPECT_EQ(retB, HCCL_SUCCESS);
    EXPECT_EQ(contextA.myRank->GetCcuInstance(), validInsHandle_);
    EXPECT_EQ(contextB.myRank->GetCcuInstance(), validInsHandle_);
    EXPECT_EQ(instance->bindRefCount_, 2);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_OneOfTwoBoundCommsIsDestroyed_Expect_InstanceRemainsValid)
{
    auto contextA = BuildComm();
    auto contextB = BuildComm();
    auto *instance = InsertLightInstance();
    ASSERT_EQ(HcclCommAssignCcuIns(contextA.Handle(), validInsHandle_), HCCL_SUCCESS);
    ASSERT_EQ(HcclCommAssignCcuIns(contextB.Handle(), validInsHandle_), HCCL_SUCCESS);
    contextA.myRank->rankPairMgr_ = std::make_unique<RankPairMgr>(nullptr);
    contextA.myRank->endpointMgr_ = std::make_unique<EndpointMgr>();

    DestroyObservation observation{contextA.myRank.get(), &CcuInstanceMgr::GetInstance(0), false};
    g_destroyObservation = &observation;
    MOCKER(HcommCcuInsDestroy)
        .expects(once())
        .with(validInsHandle_)
        .will(invoke(ObserveHcommCcuInsDestroy));

    ReleaseMyRank(contextA);

    CcuInsHandle queriedHandle = 0;
    uint32_t insNum = 0;
    EXPECT_TRUE(observation.called);
    EXPECT_EQ(instance->bindRefCount_, 1);
    EXPECT_NE(CcuInstanceMgr::GetInstance(0).Get(validInsHandle_), nullptr);
    EXPECT_EQ(HcclCommQueryCcuIns(contextB.Handle(), &queriedHandle, &insNum), HCCL_SUCCESS);
    EXPECT_EQ(queriedHandle, validInsHandle_);

    ClearCcuHandle(contextB);
    EXPECT_EQ(CcuInstanceMgr::GetInstance(0).Destroy(validInsHandle_), CcuResult::CCU_SUCCESS);
    g_destroyObservation = nullptr;
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_LastBoundCommIsDestroyed_Expect_InstanceIsDestroyed)
{
    auto context = BuildComm();
    InsertLightInstance(validInsHandle_, 0, true);
    ASSERT_EQ(HcclCommAssignCcuIns(context.Handle(), validInsHandle_), HCCL_SUCCESS);

    DestroyObservation observation{context.myRank.get(), &CcuInstanceMgr::GetInstance(0), false};
    g_destroyObservation = &observation;
    MOCKER(HcommCcuInsDestroy)
        .expects(once())
        .with(validInsHandle_)
        .will(invoke(ObserveHcommCcuInsDestroy));
    MOCKER(CcuDeinitFeature).expects(once()).with(0).will(returnValue(CcuResult::CCU_SUCCESS));

    ReleaseMyRank(context);

    EXPECT_TRUE(observation.called);
    EXPECT_EQ(CcuInstanceMgr::GetInstance(0).Get(validInsHandle_), nullptr);
    EXPECT_EQ(CcuInstanceMgr::GetInstance(0).Destroy(validInsHandle_), CcuResult::CCU_E_NOT_FOUND);
    g_destroyObservation = nullptr;
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_TwoCommsAssignSameInstanceConcurrently_Expect_BindRefCountIsTwo)
{
    auto contextA = BuildComm();
    auto contextB = BuildComm();
    auto *instance = InsertLightInstance();
    StartGate gate(2);
    HcclResult retA = HCCL_E_INTERNAL;
    HcclResult retB = HCCL_E_INTERNAL;

    std::thread threadA([&]() {
        gate.ArriveAndWait();
        retA = HcclCommAssignCcuIns(contextA.Handle(), validInsHandle_);
    });
    std::thread threadB([&]() {
        gate.ArriveAndWait();
        retB = HcclCommAssignCcuIns(contextB.Handle(), validInsHandle_);
    });
    gate.ReleaseWhenReady();
    threadA.join();
    threadB.join();

    EXPECT_EQ(retA, HCCL_SUCCESS);
    EXPECT_EQ(retB, HCCL_SUCCESS);
    EXPECT_EQ(contextA.myRank->GetCcuInstance(), validInsHandle_);
    EXPECT_EQ(contextB.myRank->GetCcuInstance(), validInsHandle_);
    EXPECT_EQ(instance->bindRefCount_, 2);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_TwoBoundCommsAreDestroyedConcurrently_Expect_InstanceIsDestroyedOnce)
{
    auto contextA = BuildComm();
    auto contextB = BuildComm();
    InsertLightInstance(validInsHandle_, 0, true);
    ASSERT_EQ(HcclCommAssignCcuIns(contextA.Handle(), validInsHandle_), HCCL_SUCCESS);
    ASSERT_EQ(HcclCommAssignCcuIns(contextB.Handle(), validInsHandle_), HCCL_SUCCESS);
    auto rankA = contextA.myRank;
    auto rankB = contextB.myRank;
    contextA.comm->collComm_->myRank_.reset();
    contextB.comm->collComm_->myRank_.reset();
    contextA.myRank.reset();
    contextB.myRank.reset();
    StartGate gate(2);
    MOCKER(CcuDeinitFeature).expects(once()).with(0).will(returnValue(CcuResult::CCU_SUCCESS));

    std::thread threadA([&]() {
        gate.ArriveAndWait();
        rankA.reset();
    });
    std::thread threadB([&]() {
        gate.ArriveAndWait();
        rankB.reset();
    });
    gate.ReleaseWhenReady();
    threadA.join();
    threadB.join();

    EXPECT_EQ(CcuInstanceMgr::GetInstance(0).Get(validInsHandle_), nullptr);
    EXPECT_EQ(CcuInstanceMgr::GetInstance(0).Destroy(validInsHandle_), CcuResult::CCU_E_NOT_FOUND);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CommIsNull_Expect_ReturnIsHCCL_E_PTR)
{
    EXPECT_EQ(HcclCommAssignCcuIns(nullptr, validInsHandle_), HCCL_E_PTR);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_InsHandleIsZero_Expect_ReturnIsHCCL_E_PARA)
{
    auto context = BuildComm();
    auto *instance = InsertLightInstance();

    EXPECT_EQ(HcclCommAssignCcuIns(context.Handle(), 0), HCCL_E_PARA);
    EXPECT_EQ(context.myRank->GetCcuInstance(), 0);
    EXPECT_EQ(instance->bindRefCount_, 0);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CommIsNotV2_Expect_ReturnIsHCCL_E_NOT_SUPPORT)
{
    auto context = BuildComm(false);
    auto *instance = InsertLightInstance();

    EXPECT_EQ(HcclCommAssignCcuIns(context.Handle(), validInsHandle_), HCCL_E_NOT_SUPPORT);
    EXPECT_EQ(context.myRank->GetCcuInstance(), 0);
    EXPECT_EQ(instance->bindRefCount_, 0);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CollCommIsNull_Expect_ReturnIsHCCL_E_PTR)
{
    auto context = BuildComm(true, false);
    auto *instance = InsertLightInstance();

    EXPECT_EQ(HcclCommAssignCcuIns(context.Handle(), validInsHandle_), HCCL_E_PTR);
    EXPECT_EQ(instance->bindRefCount_, 0);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_MyRankIsNull_Expect_ReturnIsHCCL_E_PTR)
{
    auto context = BuildComm(true, true, false);
    auto *instance = InsertLightInstance();

    EXPECT_EQ(HcclCommAssignCcuIns(context.Handle(), validInsHandle_), HCCL_E_PTR);
    EXPECT_EQ(instance->bindRefCount_, 0);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CommHasDifferentCcuInstance_Expect_ReturnIsHCCL_E_PARA)
{
    constexpr CcuInsHandle newInsHandle = 200;
    auto context = BuildComm(true, true, true, validInsHandle_);
    auto *oldInstance = InsertLightInstance(validInsHandle_, 1);
    auto *newInstance = InsertLightInstance(newInsHandle, 0);

    EXPECT_EQ(HcclCommAssignCcuIns(context.Handle(), newInsHandle), HCCL_E_PARA);
    EXPECT_EQ(context.myRank->GetCcuInstance(), validInsHandle_);
    EXPECT_EQ(oldInstance->bindRefCount_, 1);
    EXPECT_EQ(newInstance->bindRefCount_, 0);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_CommHasSameCcuInstance_Expect_ReturnIsHCCL_E_PARA)
{
    auto context = BuildComm(true, true, true, validInsHandle_);
    auto *instance = InsertLightInstance(validInsHandle_, 1);

    EXPECT_EQ(HcclCommAssignCcuIns(context.Handle(), validInsHandle_), HCCL_E_PARA);
    EXPECT_EQ(context.myRank->GetCcuInstance(), validInsHandle_);
    EXPECT_EQ(instance->bindRefCount_, 1);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_DeviceLogicIdIsInvalid_Expect_ReturnIsHCCL_E_INTERNAL)
{
    auto context = BuildComm(true, true, true, 0, -1);
    auto *backupInstance = InsertLightInstance(validInsHandle_, 0, false, MAX_MODULE_DEVICE_NUM);

    EXPECT_EQ(HcclCommAssignCcuIns(context.Handle(), validInsHandle_), HCCL_E_INTERNAL);
    EXPECT_EQ(context.myRank->GetCcuInstance(), 0);
    EXPECT_EQ(backupInstance->bindRefCount_, 0);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_InsHandleNotFoundOnCommDevice_Expect_ReturnIsHCCL_E_NOT_FOUND)
{
    auto context = BuildComm();

    EXPECT_EQ(HcclCommAssignCcuIns(context.Handle(), validInsHandle_), HCCL_E_NOT_FOUND);
    EXPECT_EQ(context.myRank->GetCcuInstance(), 0);
    EXPECT_EQ(CcuInstanceMgr::GetInstance(0).Get(validInsHandle_), nullptr);
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_BindRefCountOverflows_Expect_ReturnIsHCCL_E_INTERNAL)
{
    auto context = BuildComm();
    auto *instance = InsertLightInstance(validInsHandle_, std::numeric_limits<uint32_t>::max());

    EXPECT_EQ(HcclCommAssignCcuIns(context.Handle(), validInsHandle_), HCCL_E_INTERNAL);
    EXPECT_EQ(context.myRank->GetCcuInstance(), 0);
    EXPECT_EQ(instance->bindRefCount_, std::numeric_limits<uint32_t>::max());
}

TEST_F(HcclCommAssignCcuInsTest,
    Ut_HcclCommAssignCcuIns_When_RetainThrowsException_Expect_ReturnIsHCCL_E_INTERNAL)
{
    auto context = BuildComm();
    auto *instance = InsertLightInstance();
    MOCKER_CPP(&CcuInstanceMgr::Retain)
        .expects(once())
        .with(validInsHandle_)
        .will(throws(std::logic_error("retain exception")));

    EXPECT_EQ(HcclCommAssignCcuIns(context.Handle(), validInsHandle_), HCCL_E_INTERNAL);
    EXPECT_EQ(context.myRank->GetCcuInstance(), 0);
    EXPECT_EQ(instance->bindRefCount_, 0);
}
