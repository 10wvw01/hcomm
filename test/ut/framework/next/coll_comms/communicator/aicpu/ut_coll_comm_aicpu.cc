#include "gtest/gtest.h"
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>

#include "coll_comm_aicpu.h"
#include "ns_recovery/aicpu/ns_recovery_lite.h"

#define private public
using namespace hccl;

class CollCommAicpuTest : public testing::Test {
protected:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() override {}
    void TearDown() override { GlobalMockObject::verify(); }
};

// ===== 通信域状态测试 =====

TEST_F(CollCommAicpuTest, Ut_DefaultStatus_IsInvalid_And_SetGet_Works) {
    CollCommAicpu coll;
    EXPECT_EQ(coll.GetCommmStatus(), HcclCommStatus::HCCL_COMM_STATUS_INVALID);

    coll.SetCommmStatus(HcclCommStatus::HCCL_COMM_STATUS_READY);
    EXPECT_EQ(coll.GetCommmStatus(), HcclCommStatus::HCCL_COMM_STATUS_READY);
}

// ===== NsRecoveryLite 访问器测试 =====

TEST_F(CollCommAicpuTest, Ut_GetNsRecoveryLitePtr_DefaultNull_And_Settable) {
    CollCommAicpu coll;
    EXPECT_EQ(coll.GetNsRecoveryLitePtr(), nullptr);

    auto nsPtr = std::make_shared<NsRecoveryLite>();
    coll.nsRecoveryLitePtr_ = nsPtr;
    EXPECT_NE(coll.GetNsRecoveryLitePtr(), nullptr);
}

// ===== CheckIndOpExecStatus 测试 =====

TEST_F(CollCommAicpuTest, Ut_CheckIndOpExecStatus_Return_HCCL_E_SUSPENDING) {
    CollCommAicpu coll;
    coll.SetCommmStatus(HcclCommStatus::HCCL_COMM_STATUS_SUSPENDING);
    auto ret = coll.CheckIndOpExecStatus(0);
    EXPECT_EQ(ret, HCCL_E_SUSPENDING);
}

TEST_F(CollCommAicpuTest, Ut_CheckIndOpExecStatus_InvalidStatus_ReturnsInternal) {
    CollCommAicpu coll;
    coll.SetCommmStatus(HcclCommStatus::HCCL_COMM_STATUS_INVALID);
    auto ret = coll.CheckIndOpExecStatus(0);
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}

TEST_F(CollCommAicpuTest, Ut_CheckIndOpExecStatus_ReadyStatus_ReturnsSuccess) {
    CollCommAicpu coll;
    coll.SetCommmStatus(HcclCommStatus::HCCL_COMM_STATUS_READY);
    auto ret = coll.CheckIndOpExecStatus(0);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// ===== 资源管理器访问器测试 =====

TEST_F(CollCommAicpuTest, Ut_GetCommEngineResMgr_DefaultNull) {
    CollCommAicpu coll;
    EXPECT_EQ(coll.GetCommEngineResMgr(), nullptr);
}

TEST_F(CollCommAicpuTest, Ut_GetChannelMgr_DefaultNull) {
    CollCommAicpu coll;
    EXPECT_EQ(coll.GetChannelMgr(), nullptr);
}

// ===== 标识与拓扑信息访问器测试 =====

TEST_F(CollCommAicpuTest, Ut_GetIdentifier_DefaultEmpty) {
    CollCommAicpu coll;
    EXPECT_TRUE(coll.GetIdentifier().empty());
}

TEST_F(CollCommAicpuTest, Ut_GetDevId_DefaultZero) {
    CollCommAicpu coll;
    EXPECT_EQ(coll.GetDevId(), 0u);
}

// ===== IsUsed / SetUsed 测试 =====

TEST_F(CollCommAicpuTest, Ut_IsUsed_DefaultFalse) {
    CollCommAicpu coll;
    EXPECT_FALSE(coll.IsUsed());
}

TEST_F(CollCommAicpuTest, Ut_SetUsed_SetsCorrectly) {
    CollCommAicpu coll;
    coll.SetUsed(true);
    EXPECT_TRUE(coll.IsUsed());
    coll.SetUsed(false);
    EXPECT_FALSE(coll.IsUsed());
}

// ===== UpdateIndex 测试 =====

TEST_F(CollCommAicpuTest, Ut_UpdateIndex_Increments) {
    CollCommAicpu coll;
    u32 first = coll.UpdateIndex();
    u32 second = coll.UpdateIndex();
    EXPECT_EQ(second, first + 1);
}

// ===== ErrorReported 测试 =====

TEST_F(CollCommAicpuTest, Ut_IsErrorReported_DefaultFalse) {
    CollCommAicpu coll;
    EXPECT_FALSE(coll.IsErrorReported());
}

TEST_F(CollCommAicpuTest, Ut_SetErrorReported_RoundTrip) {
    CollCommAicpu coll;
    coll.SetErrorReported(true);
    EXPECT_TRUE(coll.IsErrorReported());
    coll.SetErrorReported(false);
    EXPECT_FALSE(coll.IsErrorReported());
}
