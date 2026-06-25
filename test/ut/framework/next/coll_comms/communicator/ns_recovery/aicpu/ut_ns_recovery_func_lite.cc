#include "gtest/gtest.h"
#include <mockcpp/mokc.h>
#include <mockcpp/mockcpp.hpp>

#include "ns_recovery/aicpu/ns_recovery_func_lite.h"

using namespace hccl;

class NsRecoveryFuncLiteTest : public testing::Test {
protected:
    void SetUp() override { GlobalMockObject::reset(); }
    void TearDown() override { GlobalMockObject::reset(); }

    static void MockHalTsdrvCtlReturn(int rv)
    {
        MOCKER(halTsdrvCtl).stubs().with(mockcpp::any()).will(returnValue(rv));
    }

    // 桩函数：控制 halTsdrvCtl 的出参 status 和 outSize，用于测轮询/ackCount 分支
    // halTsdrvCtl 签名：drvError_t halTsdrvCtl(uint32_t devId, int cmd, void *param, size_t paramSize, void *out, size_t *outSize)
    static drvError_t HalTsdrvCtlStub(uint32_t devId, int cmd, void *param, size_t paramSize, void *out, size_t *outSize)
    {
        return HalTsdrvCtlStubImpl(devId, cmd, param, paramSize, out, outSize);
    }

    // 可重写实现：默认写入指定 status、ackCount 匹配，返回 DRV_ERROR_NONE
    static uint32_t stubStatus;       // 写入 out 的 status 值
    static bool stubAckCountMismatch; // true 时故意把 outSize 改成错误值，触发 ackCount 分支
    static uint32_t stubNotReadyRounds; // 前N轮写"未达标"status，第N+1轮起写 stubStatus（测多轮轮询）
    static uint32_t stubCallCount;    // 桩被调用次数计数

    static drvError_t HalTsdrvCtlStubImpl(uint32_t devId, int cmd, void *param, size_t paramSize, void *out, size_t *outSize)
    {
        if (stubAckCountMismatch) {
            *outSize = 0; // 故意不匹配，触发 (ackCount != sizeof) 分支
            return DRV_ERROR_NONE;
        }
        ts_ctrl_msg_body_t *outMsg = static_cast<ts_ctrl_msg_body_t *>(out);
        // 前 stubNotReadyRounds 轮写"未达标"值，之后写 stubStatus（用于测多轮轮询命中）
        uint32_t curStatus = (stubCallCount < stubNotReadyRounds)
            ? static_cast<uint32_t>(APP_ABORT_STAUTS::APP_ABORT_INIT)  // INIT < KILL_FINISH，未达标
            : stubStatus;
        outMsg->u.query_task_ack_info.status = curStatus;
        *outSize = sizeof(ts_ctrl_msg_body_t);
        stubCallCount++;
        return DRV_ERROR_NONE;
    }

    void SetUpHalTsdrvCtlStub(uint32_t status, bool ackMismatch = false, uint32_t notReadyRounds = 0)
    {
        stubStatus = status;
        stubAckCountMismatch = ackMismatch;
        stubNotReadyRounds = notReadyRounds;
        stubCallCount = 0;
        MOCKER(halTsdrvCtl).stubs().with(mockcpp::any(), mockcpp::any(), mockcpp::any(),
            mockcpp::any(), mockcpp::any(), mockcpp::any()).will(invoke(HalTsdrvCtlStub));
    }
};

uint32_t NsRecoveryFuncLiteTest::stubStatus = 0;
bool NsRecoveryFuncLiteTest::stubAckCountMismatch = false;
uint32_t NsRecoveryFuncLiteTest::stubNotReadyRounds = 0;
uint32_t NsRecoveryFuncLiteTest::stubCallCount = 0;

TEST_F(NsRecoveryFuncLiteTest, Ut_DeviceQueryWhenDrvErrorExpectHcclEDrv)
{
    // 模拟 halTsdrvCtl 返回驱动不支持
    MockHalTsdrvCtlReturn(DRV_ERROR_NOT_SUPPORT);
    auto ret = NsRecoveryFuncLite::GetInstance().DeviceQuery(0, 0, 0);
    EXPECT_EQ(ret, HcclResult::HCCL_E_DRV);
    GlobalMockObject::verify();
}

TEST_F(NsRecoveryFuncLiteTest, Ut_DeviceQueryWhenSuccessExpectHcclSuccess)
{
    // 模拟 halTsdrvCtl 返回成功，step为0时会立即认为满足条件
    MockHalTsdrvCtlReturn(DRV_ERROR_NONE);
    auto ret = NsRecoveryFuncLite::GetInstance().DeviceQuery(0, 0, 0);
    EXPECT_EQ(ret, HcclResult::HCCL_SUCCESS);
    GlobalMockObject::verify();
}

TEST_F(NsRecoveryFuncLiteTest, Ut_DeviceQueryWhenTimeoutExpectHcclETimeout)
{
    // 模拟 halTsdrvCtl 返回成功，但返回的status保持小于step，设置超时时间触发超时分支
    MockHalTsdrvCtlReturn(DRV_ERROR_NONE);
    // 使用step=1，timeout设为1微秒（远小于函数内部每次循环会睡眠的5毫秒），以便快速触发超时分支
    auto ret = NsRecoveryFuncLite::GetInstance().DeviceQuery(0, 1, 1000ULL);
    EXPECT_EQ(ret, HcclResult::HCCL_E_TIMEOUT);
    GlobalMockObject::verify();
}

// 以下用例覆盖 timeout=0U（死等模式，对应 StreamClean 中 DeviceQuery(..., 0U) 的调用方式）
// 改动背景：StreamClean 将 DeviceQuery 的 timeout 从 DEVICE_QUERY_TIMEOUT_NSEC(5s) 改为 0U（死等），
// 因此 timeout=0U 时不应走超时分支，而应持续轮询直到 status >= step。

// timeout=0U 且首轮 status 就达标 → 返回 SUCCESS（死等模式下立即命中，不触发超时）
TEST_F(NsRecoveryFuncLiteTest, Ut_DeviceQueryWhenTimeoutZeroAndStatusMeetsExpectSuccess)
{
    // status=KILL_FINISH(=2) >= step=KILL_FINISH(=2)，首轮命中
    SetUpHalTsdrvCtlStub(static_cast<uint32_t>(APP_ABORT_STAUTS::APP_ABORT_KILL_FINISH));
    auto ret = NsRecoveryFuncLite::GetInstance().DeviceQuery(0,
        static_cast<uint32_t>(APP_ABORT_STAUTS::APP_ABORT_KILL_FINISH), 0U);
    EXPECT_EQ(ret, HcclResult::HCCL_SUCCESS);
    GlobalMockObject::verify();
}

// timeout=0U 且前2轮 status 不达标、第3轮才达标 → 多轮轮询后命中 SUCCESS
// 验证：timeout=0U（死等模式）下即使前几轮 status<step 也不会走超时分支，而是持续轮询直到命中
// 与 Ut_DeviceQueryWhenTimeoutExpectHcclETimeout（timeout!=0 会超时）形成对照，体现 0U 死等语义
TEST_F(NsRecoveryFuncLiteTest, Ut_DeviceQueryWhenTimeoutZeroPollMultiRoundsThenMeetExpectSuccess)
{
    // step=KILL_FINISH(=2)；前2轮写 INIT(=1)<step，第3轮起写 KILL_FINISH>=step
    SetUpHalTsdrvCtlStub(static_cast<uint32_t>(APP_ABORT_STAUTS::APP_ABORT_KILL_FINISH), false, 2);
    auto ret = NsRecoveryFuncLite::GetInstance().DeviceQuery(0,
        static_cast<uint32_t>(APP_ABORT_STAUTS::APP_ABORT_KILL_FINISH), 0U);
    EXPECT_EQ(ret, HcclResult::HCCL_SUCCESS);
    EXPECT_GE(NsRecoveryFuncLiteTest::stubCallCount, 3U); // 至少轮询3次才命中
    GlobalMockObject::verify();
}

// ackCount 不匹配分支（第135行右半条件）：halTsdrvCtl 返回 DRV_ERROR_NONE 但 outSize 被改错 → HCCL_E_DRV
// 现有用例靠 ret!=NONE 触发，此用例独立触发 ackCount!=sizeof 这半条件
TEST_F(NsRecoveryFuncLiteTest, Ut_DeviceQueryWhenAckCountMismatchExpectHcclEDrv)
{
    SetUpHalTsdrvCtlStub(0, true); // ackMismatch=true，outSize 被改成 0
    auto ret = NsRecoveryFuncLite::GetInstance().DeviceQuery(0, 0, 0);
    EXPECT_EQ(ret, HcclResult::HCCL_E_DRV);
    GlobalMockObject::verify();
}