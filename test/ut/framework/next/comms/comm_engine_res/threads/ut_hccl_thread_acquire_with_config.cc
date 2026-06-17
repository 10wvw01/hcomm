#include <gtest/gtest.h>
#include <mockcpp/mockcpp.hpp>
#include <cstring>
#include "hccl/hccl_res.h"
#include "hcomm_res_defs.h"
#include "../../../hccl_api_base_test.h"
#include "hccl_comm_pub.h"
#include "comm_engine_res_manager.h"
#include "llt_hccl_stub_rank_graph.h"
#include "aicpu_launch_manager.h"
#include "launch_aicpu.h"

using namespace hccl;

class HcclThreadAcquireWithConfigTest : public BaseInit {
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

    std::shared_ptr<hcclComm> CreateV2Comm()
    {
        bool isDeviceSide{false};
        MOCKER(GetRunSideIsDevice).stubs().with(outBound(isDeviceSide)).will(returnValue(HCCL_SUCCESS));
        MOCKER(hrtGetDeviceType).stubs().with(outBound(DevType::DEV_TYPE_950)).will(returnValue(HCCL_SUCCESS));

        void *commV2 = (void *)0x2000;
        RankGraphStub rankGraphStub;
        rankGraphV2_ = rankGraphStub.Create2PGraph();
        u32 rank = 1;
        HcclMem cclBuffer;
        cclBuffer.size = 1;
        cclBuffer.type = HcclMemType::HCCL_MEM_TYPE_HOST;
        cclBuffer.addr = (void *)0x1000;
        char commName[ROOTINFO_INDENTIFIER_MAX_LENGTH] = {};
        auto commPtr = std::make_shared<hcclComm>(1, 1, commName);
        HcclCommConfig config;
        UtInitHcclCommConfig(config);
        config.hcclOpExpansionMode = 1;
        config.hcclRdmaTrafficClass = 0xFFFFFFFF;
        config.hcclRdmaServiceLevel = 0xFFFFFFFF;
        HcclResult ret = commPtr->InitCollComm(commV2, rankGraphV2_.get(), rank, cclBuffer, commName, &config);
        EXPECT_EQ(ret, HCCL_SUCCESS);
        return commPtr;
    }

    std::shared_ptr<hcclComm> CreateLegacyComm()
    {
        bool isDeviceSide{false};
        MOCKER(GetRunSideIsDevice).stubs().with(outBound(isDeviceSide)).will(returnValue(HCCL_SUCCESS));
        MOCKER(hrtGetDeviceType).stubs().with(outBound(DevType::DEV_TYPE_950)).will(returnValue(HCCL_SUCCESS));
        char commName[ROOTINFO_INDENTIFIER_MAX_LENGTH] = {};
        return std::make_shared<hcclComm>(1, 1, commName);
    }

private:
    std::shared_ptr<Hccl::RankGraph> rankGraphV2_;
};

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_CommIsNull_Expect_ReturnHCCL_E_PTR)
{
    ThreadConfig config;
    ThreadConfigInit(&config, 1);
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(nullptr, COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, &config, threads);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_ThreadsIsNull_Expect_ReturnHCCL_E_PTR)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());
    ThreadConfig config;
    ThreadConfigInit(&config, 1);
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, &config, nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_TypeIsInvalid_Expect_ReturnHCCL_E_PARA)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());
    ThreadConfig config;
    ThreadConfigInit(&config, 1);
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_CPU, 1, THREAD_TYPE_INVALID, &config, threads);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_ConfigIsNull_Expect_ReturnHCCL_E_PTR)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, nullptr, threads);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_MagicWordMismatch_Expect_ReturnHCCL_E_PARA)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());
    ThreadConfig config;
    memset(&config, 0, sizeof(ThreadConfig));
    config.header.magicWord = 0x0;
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, &config, threads);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_EngineIsAicpuTs_Expect_ReturnHCCL_E_PARA)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());
    ThreadConfig config;
    ThreadConfigInit(&config, 1);
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_AICPU_TS, 1, THREAD_TYPE_TS, &config, threads);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_EngineIsCpuTs_Expect_ReturnHCCL_E_PARA)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());
    ThreadConfig config;
    ThreadConfigInit(&config, 1);
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_CPU_TS, 1, THREAD_TYPE_TS, &config, threads);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_V2ModeCpuEngine_Expect_ReturnSuccessAndThreadsFilled)
{
    auto commPtr = CreateV2Comm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquireV2).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclThreadAcquireWithConfigDfx).stubs().will(returnValue(HCCL_SUCCESS));

    ThreadConfig configs[2];
    ThreadConfigInit(configs, 2);
    configs[0].notifyNumPerThread = 1;
    configs[1].notifyNumPerThread = 1;
    ThreadHandle threads[2] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_CPU, 2, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_V2ModeAicpuEngine_Expect_ReturnSuccessAndDeviceHandles)
{
    auto commPtr = CreateV2Comm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquireV2).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclThreadAcquireWithConfigDfx).stubs().will(returnValue(HCCL_SUCCESS));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 1;
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_AICPU, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_LegacyModeCcuEngine_Expect_ReturnHCCL_E_PARA)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 1;
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_CCU, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_LegacyModeAicpuEngine_Expect_StreamProfilingReport)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquire).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclStreamProfilingReport).stubs().will(returnValue(HCCL_SUCCESS));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 1;
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_AICPU, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_V2ModeAcquireV2Failed_Expect_ReturnError)
{
    auto commPtr = CreateV2Comm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquireV2).stubs().will(returnValue(HCCL_E_UNAVAIL));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 1;
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, HCCL_E_UNAVAIL);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_LegacyModeAcquireFailed_Expect_ReturnError)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquire).stubs().will(returnValue(HCCL_E_UNAVAIL));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 1;
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_CPU, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, HCCL_E_UNAVAIL);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_V2ModeAicpuDfxReportFailed_Expect_ReturnError)
{
    auto commPtr = CreateV2Comm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquireV2).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclThreadAcquireWithConfigDfx).stubs().will(returnValue(HCCL_E_INTERNAL));

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 1;
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_AICPU, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}

TEST_F(HcclThreadAcquireWithConfigTest, Ut_HcclThreadAcquireWithConfig_When_EngineIsAiv_Expect_ReturnHCCL_E_PARA)
{
    auto commPtr = CreateV2Comm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    ThreadConfig configs[1];
    ThreadConfigInit(configs, 1);
    configs[0].notifyNumPerThread = 1;
    ThreadHandle threads[1] = {0};
    HcclResult ret = HcclThreadAcquireWithConfig(comm, COMM_ENGINE_AIV, 1, THREAD_TYPE_TS, configs, threads);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

class HcclThreadAcquireTest : public BaseInit {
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

    std::shared_ptr<hcclComm> CreateV2Comm()
    {
        bool isDeviceSide{false};
        MOCKER(GetRunSideIsDevice).stubs().with(outBound(isDeviceSide)).will(returnValue(HCCL_SUCCESS));
        MOCKER(hrtGetDeviceType).stubs().with(outBound(DevType::DEV_TYPE_950)).will(returnValue(HCCL_SUCCESS));

        void *commV2 = (void *)0x2000;
        RankGraphStub rankGraphStub;
        rankGraphV2_ = rankGraphStub.Create2PGraph();
        u32 rank = 1;
        HcclMem cclBuffer;
        cclBuffer.size = 1;
        cclBuffer.type = HcclMemType::HCCL_MEM_TYPE_HOST;
        cclBuffer.addr = (void *)0x1000;
        char commName[ROOTINFO_INDENTIFIER_MAX_LENGTH] = {};
        auto commPtr = std::make_shared<hcclComm>(1, 1, commName);
        HcclCommConfig config;
        UtInitHcclCommConfig(config);
        config.hcclOpExpansionMode = 1;
        config.hcclRdmaTrafficClass = 0xFFFFFFFF;
        config.hcclRdmaServiceLevel = 0xFFFFFFFF;
        HcclResult ret = commPtr->InitCollComm(commV2, rankGraphV2_.get(), rank, cclBuffer, commName, &config);
        EXPECT_EQ(ret, HCCL_SUCCESS);
        return commPtr;
    }

    std::shared_ptr<hcclComm> CreateLegacyComm()
    {
        bool isDeviceSide{false};
        MOCKER(GetRunSideIsDevice).stubs().with(outBound(isDeviceSide)).will(returnValue(HCCL_SUCCESS));
        MOCKER(hrtGetDeviceType).stubs().with(outBound(DevType::DEV_TYPE_950)).will(returnValue(HCCL_SUCCESS));
        char commName[ROOTINFO_INDENTIFIER_MAX_LENGTH] = {};
        return std::make_shared<hcclComm>(1, 1, commName);
    }

private:
    std::shared_ptr<Hccl::RankGraph> rankGraphV2_;
};

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_CommIsNull_Expect_ReturnHCCL_E_PTR)
{
    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(nullptr, COMM_ENGINE_CPU_TS, 1, 2, &thread);
    EXPECT_EQ(ret, HCCL_E_PTR);
}

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_InvalidEngine_Expect_ReturnHCCL_E_PARA)
{
    char commName[ROOTINFO_INDENTIFIER_MAX_LENGTH] = {};
    auto commPtr = std::make_shared<hcclComm>(1, 1, commName);
    void *comm = static_cast<HcclComm>(commPtr.get());
    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(comm, COMM_ENGINE_RESERVED, 1, 2, &thread);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_NotifyNumExceedsUint16Max_Expect_ReturnHCCL_E_PARA)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());
    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(comm, COMM_ENGINE_CPU_TS, 1, UINT16_MAX + 1, &thread);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_V2ModeCpuTsEngine_Expect_ConvertToCpuAndReturnSuccess)
{
    auto commPtr = CreateV2Comm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquireV2).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclThreadAcquireWithConfigDfx).stubs().will(returnValue(HCCL_SUCCESS));

    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(comm, COMM_ENGINE_CPU_TS, 1, 2, &thread);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_V2ModeAicpuTsEngine_Expect_ConvertToAicpuAndReturnSuccess)
{
    auto commPtr = CreateV2Comm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquireV2).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclThreadAcquireWithConfigDfx).stubs().will(returnValue(HCCL_SUCCESS));

    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(comm, COMM_ENGINE_AICPU_TS, 1, 2, &thread);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_LegacyModeCpuTsEngine_Expect_ReturnSuccess)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquire).stubs().will(returnValue(HCCL_SUCCESS));

    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(comm, COMM_ENGINE_CPU_TS, 1, 2, &thread);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_LegacyModeAicpuTsEngine_Expect_ConvertAndStreamProfiling)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquire).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclStreamProfilingReport).stubs().will(returnValue(HCCL_SUCCESS));

    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(comm, COMM_ENGINE_AICPU_TS, 1, 2, &thread);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_V2ModeAcquireV2Failed_Expect_ReturnError)
{
    auto commPtr = CreateV2Comm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquireV2).stubs().will(returnValue(HCCL_E_UNAVAIL));

    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(comm, COMM_ENGINE_CPU_TS, 1, 2, &thread);
    EXPECT_EQ(ret, HCCL_E_UNAVAIL);
}

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_LegacyModeAcquireFailed_Expect_ReturnError)
{
    auto commPtr = CreateLegacyComm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquire).stubs().will(returnValue(HCCL_E_UNAVAIL));

    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(comm, COMM_ENGINE_CPU_TS, 1, 2, &thread);
    EXPECT_EQ(ret, HCCL_E_UNAVAIL);
}

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_V2ModeDfxFailed_Expect_ReturnError)
{
    auto commPtr = CreateV2Comm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquireV2).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclThreadAcquireWithConfigDfx).stubs().will(returnValue(HCCL_E_INTERNAL));

    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(comm, COMM_ENGINE_AICPU_TS, 1, 2, &thread);
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_CpuEngineNoConvert_Expect_ReturnSuccess)
{
    auto commPtr = CreateV2Comm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquireV2).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclThreadAcquireWithConfigDfx).stubs().will(returnValue(HCCL_SUCCESS));

    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(comm, COMM_ENGINE_CPU, 1, 2, &thread);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(HcclThreadAcquireTest, Ut_HcclThreadAcquire_When_AicpuEngineNoConvert_Expect_ReturnSuccess)
{
    auto commPtr = CreateV2Comm();
    void *comm = static_cast<HcclComm>(commPtr.get());

    MOCKER_CPP(&CommEngineResMgr::HcclThreadAcquireV2).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcclThreadAcquireWithConfigDfx).stubs().will(returnValue(HCCL_SUCCESS));

    ThreadHandle thread;
    HcclResult ret = HcclThreadAcquire(comm, COMM_ENGINE_AICPU, 1, 2, &thread);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}
