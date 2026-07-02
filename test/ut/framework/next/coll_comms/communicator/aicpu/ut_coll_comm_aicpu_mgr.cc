#include "gtest/gtest.h"
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>
#include <thread>
#include <vector>

#define private public
#include "coll_comm_aicpu_mgr.h"
#undef private

class CollCommAicpuMgrTest : public testing::Test {
protected:
    void SetUp() override {}
    void TearDown() override { GlobalMockObject::verify(); }
};

TEST_F(CollCommAicpuMgrTest, Ut_SetUsedTrue_When_Unused_Return_SUCCESS)
{
    CollCommAicpuMgr mgr;
    EXPECT_EQ(mgr.SetUsed(true), HCCL_SUCCESS);
    mgr.SetUsed(false);
}

TEST_F(CollCommAicpuMgrTest, Ut_SetUsedTrue_When_AlreadyUsed_Return_HCCL_E_INTERNAL)
{
    CollCommAicpuMgr mgr;
    EXPECT_EQ(mgr.SetUsed(true), HCCL_SUCCESS);
    EXPECT_EQ(mgr.SetUsed(true), HCCL_E_INTERNAL);
    mgr.SetUsed(false);
}

TEST_F(CollCommAicpuMgrTest, Ut_SetUsedFalse_Then_SetUsedTrue_Return_SUCCESS)
{
    CollCommAicpuMgr mgr;
    EXPECT_EQ(mgr.SetUsed(true), HCCL_SUCCESS);
    mgr.SetUsed(false);
    EXPECT_EQ(mgr.SetUsed(true), HCCL_SUCCESS);
    mgr.SetUsed(false);
}

TEST_F(CollCommAicpuMgrTest, Ut_SetUsedFalse_Return_SUCCESS)
{
    CollCommAicpuMgr mgr;
    EXPECT_EQ(mgr.SetUsed(false), HCCL_SUCCESS);
}

TEST_F(CollCommAicpuMgrTest, Ut_MultiThread_OnlyOneCanLock)
{
    CollCommAicpuMgr mgr;
    constexpr int threadNum = 8;
    std::atomic<int> successCnt{0};
    std::atomic<int> failCnt{0};
    std::vector<std::thread> threads;

    for (int i = 0; i < threadNum; i++) {
        threads.emplace_back([&mgr, &successCnt, &failCnt]() {
            if (mgr.SetUsed(true) == HCCL_SUCCESS) {
                successCnt++;
            } else {
                failCnt++;
            }
        });
    }

    for (auto &t : threads) {
        t.join();
    }

    EXPECT_EQ(successCnt.load(), 1);
    EXPECT_EQ(failCnt.load(), threadNum - 1);
    mgr.SetUsed(false);
}

TEST_F(CollCommAicpuMgrTest, Ut_MultiThread_LockUnlock_Sequential)
{
    CollCommAicpuMgr mgr;
    constexpr int threadNum = 4;
    constexpr int iterPerThread = 100;
    std::atomic<int> concurrentUsed{0};
    std::atomic<int> maxConcurrent{0};
    std::vector<std::thread> threads;

    for (int i = 0; i < threadNum; i++) {
        threads.emplace_back([&mgr, &concurrentUsed, &maxConcurrent, iterPerThread]() {
            for (int j = 0; j < iterPerThread; j++) {
                while (mgr.SetUsed(true) != HCCL_SUCCESS) {
                    std::this_thread::yield();
                }
                int cur = concurrentUsed.fetch_add(1) + 1;
                int prevMax = maxConcurrent.load();
                while (cur > prevMax) {
                    if (maxConcurrent.compare_exchange_weak(prevMax, cur)) {
                        break;
                    }
                }
                concurrentUsed.fetch_sub(1);
                mgr.SetUsed(false);
            }
        });
    }

    for (auto &t : threads) {
        t.join();
    }

    EXPECT_EQ(maxConcurrent.load(), 1);
}
