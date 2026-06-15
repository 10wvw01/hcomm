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
#include <mockcpp/mockcpp.hpp>
#include <string>
#include <vector>
#include <cstdlib>
#include <iostream>

#ifndef private
#define private public
#define protected public
#endif
#include "hccl_comm_pub.h"
#include "coll_comm.h"
#undef private
#undef protected

#include "llt_hccl_stub_sal_pub.h"
#include "calc_crc.h"
#include "hccl_res_expt.h"
#include <hccl/hccl_comm.h>
#include "my_rank.h"
#include "coll_comm_config_consistency.h"

using namespace std;
using namespace hccl;

class ExchangeInfoTest : public testing::Test
{
protected:
    static void SetUpTestCase()
    {
        std::cout << "ExchangeInfoTest SetUp" << std::endl;
    }
    static void TearDownTestCase()
    {
        std::cout << "ExchangeInfoTest TearDown" << std::endl;
    }
    virtual void SetUp()
    {
        setenv("HCCL_DFS_CONFIG", "task_exception:on", 1);
        ManagerCallbacks callbacks;
        callbacks.getAicpuCommState = []() { return false; };
        callbacks.setAicpuCommState = [](bool) {};
        callbacks.kernelLaunchAicpuCommInit = []() { return HCCL_SUCCESS; };
        collComm_ = new CollComm(nullptr, 0, "test_comm", callbacks, CollCommInitMode::simpleMode);
        myRank_ = std::make_shared<MyRank>(nullptr, 0, CommConfig(), callbacks, nullptr, nullptr);
        collComm_->myRank_ = myRank_;
        std::cout << "A Test SetUp" << std::endl;
    }
    virtual void TearDown()
    {
        unsetenv("HCCL_DFS_CONFIG");
        myRank_.reset();
        delete collComm_;
        collComm_ = nullptr;
        GlobalMockObject::verify();
        std::cout << "A Test TearDown" << std::endl;
    }

    CollComm* collComm_{nullptr};
    std::shared_ptr<MyRank> myRank_;
};

CollCommConfigConsistency& GetCollCommConfigConsistency(CollComm* collComm)
{
    return collComm->GetMyRank()->GetCollCommConfigConsistency();
}

TEST_F(ExchangeInfoTest, Ut_CApiAddExchangeInfo_When_ParamValid_Expect_Success)
{
    std::vector<u8> data = {0x01, 0x02, 0x03};
    HcclResult ret = GetCollCommConfigConsistency(collComm_).AddExchangeInfo(data.data(), data.size());
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(ExchangeInfoTest, Ut_CApiGetExchangeInfo_When_ParamValid_Expect_Success)
{
    std::vector<u8> remoteData = {0xAA, 0xBB};
    size_t size = remoteData.size();
    CollCommConfigConsistency &collCommConfigConsistency = GetCollCommConfigConsistency(collComm_);
    collCommConfigConsistency.StoreRemoteExchangeInfo(0, remoteData);

    std::vector<u8> recvBuf(size, 0);
    uint32_t recvBufSize = recvBuf.size();
    uint32_t actualLen = 0;
    HcclResult ret = collCommConfigConsistency.GetExchangeInfo(0, recvBufSize, recvBuf.data(), &actualLen);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(ExchangeInfoTest, Ut_CApiResetExchangeInfo_When_ParamValid_Expect_Success)
{
    HcclResult ret = GetCollCommConfigConsistency(collComm_).ResetExchangeInfo();
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(ExchangeInfoTest, Ut_EndToEnd_When_AddStoreGet_Expect_Consistent)
{
    CollCommConfigConsistency &collCommConfigConsistency = GetCollCommConfigConsistency(collComm_);

    std::vector<u8> localData = {0xDE, 0xAD, 0xBE, 0xEF};
    HcclResult ret = collCommConfigConsistency.AddExchangeInfo(localData.data(), localData.size());
    EXPECT_EQ(ret, HCCL_SUCCESS);

    std::vector<u8> remoteData = {0xCA, 0xFE, 0xBA, 0xBE};
    size_t size = remoteData.size();
    ret = collCommConfigConsistency.StoreRemoteExchangeInfo(1, remoteData);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = collCommConfigConsistency.ResetExchangeInfo();
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(0, collCommConfigConsistency.GetExchangeInfoLen());

    std::vector<u8> recvBuf(size, 0);
    uint32_t recvBufSize = recvBuf.size();
    uint32_t actualLen = 0;
    ret = collCommConfigConsistency.GetExchangeInfo(1, recvBufSize, recvBuf.data(), &actualLen);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

