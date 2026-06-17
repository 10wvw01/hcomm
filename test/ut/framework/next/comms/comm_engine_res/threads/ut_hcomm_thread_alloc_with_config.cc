#include <gtest/gtest.h>
#include <mockcpp/mockcpp.hpp>
#include <cstring>
#include "hcomm_res.h"
#include "hcomm_res_defs.h"
#include "../../../hccl_api_base_test.h"
#include "hcomm_c_adpt.h"
#include "thread.h"

using namespace hccl;

class HcommThreadAllocWithConfigTest : public BaseInit {
public:
    void SetUp() override
    {
        BaseInit::SetUp();
        unsetenv("HCCL_DFS_CONFIG");
    }
    void TearDown() override
    {
        BaseInit::TearDown();
        GlobalMockObject::verify();
    }
};

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_ThreadsIsNull_Expect_ReturnHcommResult2)
{
    ThreadConfig config;
    ThreadConfigInit(&config, 1);
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, &config, nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_ConfigIsNull_Expect_ReturnHcommResult2)
{
    ThreadHandle thread;
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, nullptr, &thread);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_TypeIsInvalid_Expect_ReturnHCCL_E_PARA)
{
    ThreadConfig config;
    ThreadConfigInit(&config, 1);
    ThreadHandle thread;
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_CPU, 1, THREAD_TYPE_INVALID, &config, &thread);
    EXPECT_EQ(ret, (HcommResult)HCCL_E_PARA);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_MagicWordMismatch_Expect_ReturnHCCL_E_PARA)
{
    ThreadConfig config;
    memset(&config, 0, sizeof(ThreadConfig));
    config.header.magicWord = 0x0;
    ThreadHandle thread;
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, &config, &thread);
    EXPECT_EQ(ret, (HcommResult)HCCL_E_PARA);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_EngineIsAicpuTs_Expect_ReturnHCCL_E_PARA)
{
    ThreadConfig config;
    ThreadConfigInit(&config, 1);
    ThreadHandle thread;
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_AICPU_TS, 1, THREAD_TYPE_TS, &config, &thread);
    EXPECT_EQ(ret, (HcommResult)HCCL_E_PARA);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_EngineIsCpuTs_Expect_ReturnHCCL_E_PARA)
{
    ThreadConfig config;
    ThreadConfigInit(&config, 1);
    ThreadHandle thread;
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_CPU_TS, 1, THREAD_TYPE_TS, &config, &thread);
    EXPECT_EQ(ret, (HcommResult)HCCL_E_PARA);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_CpuEngineNormal_Expect_ReturnSuccessAndThreadsFilled)
{
    bool isDeviceSide{false};
    MOCKER(GetRunSideIsDevice).stubs().with(outBound(isDeviceSide)).will(returnValue(HCCL_SUCCESS));
    MOCKER(hrtGetDeviceType).stubs().with(outBound(DevType::DEV_TYPE_950)).will(returnValue(HCCL_SUCCESS));

    ThreadConfig configs[2];
    ThreadConfigInit(configs, 2);
    configs[0].notifyNumPerThread = 1;
    configs[1].notifyNumPerThread = 2;
    ThreadHandle threads[2] = {0};
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_CPU, 2, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, (HcommResult)HCCL_SUCCESS);
    EXPECT_NE(threads[0], 0u);
    EXPECT_NE(threads[1], 0u);

    HcommThreadFree(threads, 2);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_AicpuEngineNormal_Expect_ReturnSuccess)
{
    bool isDeviceSide{false};
    MOCKER(GetRunSideIsDevice).stubs().with(outBound(isDeviceSide)).will(returnValue(HCCL_SUCCESS));
    MOCKER(hrtGetDeviceType).stubs().with(outBound(DevType::DEV_TYPE_950)).will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&hcclComm::GetAicpuCommState).stubs().will(returnValue(true));
    MOCKER_CPP(&AicpuLaunchMgr::ThreadKernelLaunchForComm).stubs().will(returnValue(0));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 2;
    ThreadHandle threads[1] = {0};
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_AICPU, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, (HcommResult)HCCL_SUCCESS);
    EXPECT_NE(threads[0], 0u);

    HcommThreadFree(threads, 1);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_CcuEngineNormal_Expect_ReturnSuccess)
{
    bool isDeviceSide{false};
    MOCKER(GetRunSideIsDevice).stubs().with(outBound(isDeviceSide)).will(returnValue(HCCL_SUCCESS));
    MOCKER(hrtGetDeviceType).stubs().with(outBound(DevType::DEV_TYPE_950)).will(returnValue(HCCL_SUCCESS));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 1;
    ThreadHandle threads[1] = {0};
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_CCU, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, (HcommResult)HCCL_SUCCESS);

    HcommThreadFree(threads, 1);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_AivEngineNormal_Expect_ReturnSuccess)
{
    bool isDeviceSide{false};
    MOCKER(GetRunSideIsDevice).stubs().with(outBound(isDeviceSide)).will(returnValue(HCCL_SUCCESS));
    MOCKER(hrtGetDeviceType).stubs().with(outBound(DevType::DEV_TYPE_950)).will(returnValue(HCCL_SUCCESS));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 1;
    ThreadHandle threads[1] = {0};
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_AIV, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, (HcommResult)HCCL_SUCCESS);

    HcommThreadFree(threads, 1);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_CreateThreadFailed_Expect_ReturnError)
{
    MOCKER(HcommResMgrInit).stubs().will(returnValue(0));
    NotifyLoadType notifyType = NotifyLoadType::HOST_NOTIFY;
    StreamType streamType = StreamType::STREAM_TYPE_ONLINE;
    MOCKER(GetNotifyLoadType).stubs().with(any(), any(), outBound(notifyType)).will(returnValue(HCCL_SUCCESS));
    MOCKER(GetStreamType).stubs().with(any(), any(), outBound(streamType)).will(returnValue(HCCL_SUCCESS));
    MOCKER(ValidateThreadParams).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(CreateThread).stubs().will(returnValue(HCCL_E_INTERNAL));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 1;
    ThreadHandle threads[1] = {0};
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, (HcommResult)HCCL_E_INTERNAL);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_ThreadInitFailed_Expect_ReturnError)
{
    MOCKER(HcommResMgrInit).stubs().will(returnValue(0));
    NotifyLoadType notifyType = NotifyLoadType::HOST_NOTIFY;
    StreamType streamType = StreamType::STREAM_TYPE_ONLINE;
    MOCKER(GetNotifyLoadType).stubs().with(any(), any(), outBound(notifyType)).will(returnValue(HCCL_SUCCESS));
    MOCKER(GetStreamType).stubs().with(any(), any(), outBound(streamType)).will(returnValue(HCCL_SUCCESS));
    MOCKER(ValidateThreadParams).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&CpuTsThread::Init).stubs().will(returnValue(HCCL_E_INTERNAL));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 1;
    ThreadHandle threads[1] = {0};
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, (HcommResult)HCCL_E_INTERNAL);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_ValidateThreadParamsFailed_Expect_ReturnError)
{
    MOCKER(HcommResMgrInit).stubs().will(returnValue(0));
    MOCKER(ValidateThreadParams).stubs().will(returnValue(HCCL_E_PARA));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 99999;
    ThreadHandle threads[1] = {0};
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, (HcommResult)HCCL_E_PARA);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_GetNotifyLoadTypeUnsupported_Expect_ReturnError)
{
    MOCKER(HcommResMgrInit).stubs().will(returnValue(0));
    MOCKER(GetNotifyLoadType).stubs().will(returnValue(HCCL_E_PARA));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    ThreadHandle threads[1] = {0};
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_RESERVED, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, (HcommResult)HCCL_E_PARA);
}

TEST_F(HcommThreadAllocWithConfigTest, Ut_HcommThreadAllocWithConfig_When_MultiThreadDifferentNotifyNum_Expect_ReturnSuccess)
{
    bool isDeviceSide{false};
    MOCKER(GetRunSideIsDevice).stubs().with(outBound(isDeviceSide)).will(returnValue(HCCL_SUCCESS));
    MOCKER(hrtGetDeviceType).stubs().with(outBound(DevType::DEV_TYPE_950)).will(returnValue(HCCL_SUCCESS));

    ThreadConfig configs[3];
    ThreadConfigInit(configs, 3);
    configs[0].notifyNumPerThread = 1;
    configs[1].notifyNumPerThread = 3;
    configs[2].notifyNumPerThread = 5;
    ThreadHandle threads[3] = {0};
    HcommResult ret = HcommThreadAllocWithConfig(COMM_ENGINE_CPU, 3, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, (HcommResult)HCCL_SUCCESS);
    EXPECT_NE(threads[0], 0u);
    EXPECT_NE(threads[1], 0u);
    EXPECT_NE(threads[2], 0u);

    HcommThreadFree(threads, 3);
}
