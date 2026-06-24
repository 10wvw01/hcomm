/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <gtest/gtest.h>
#include <algorithm>
#include <cstring>
#include <vector>

#include "hccl/hccl_types.h"
#include "hccl_group.h"

using namespace hccl;

/**
 * @brief calcOpDataVolume 函数测试类（仅非V类算子参与排序）
 */
class CalcOpDataVolumeTest : public testing::Test {
protected:
    void SetUp() override
    {
        memset(&info, 0, sizeof(info));
        rankSize = 8;
    }

    hcclOpInfo info;
    u32 rankSize;
};

// ========== AllGather ==========

TEST_F(CalcOpDataVolumeTest, AllGather_FP32_Expect_CorrectVolume)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLGATHER;
    info.sendCount = 1024;
    info.sendType = HCCL_DATA_TYPE_FP32;
    // sendCount * rankSize * 4 = 1024 * 8 * 4 = 32768
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 32768ULL);
}

TEST_F(CalcOpDataVolumeTest, AllGather_FP16_Expect_CorrectVolume)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLGATHER;
    info.sendCount = 2048;
    info.sendType = HCCL_DATA_TYPE_FP16;
    // 2048 * 8 * 2 = 32768
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 32768ULL);
}

// ========== ReduceScatter ==========

TEST_F(CalcOpDataVolumeTest, ReduceScatter_FP32_Expect_CorrectVolume)
{
    info.coll = HcclCMDType::HCCL_CMD_REDUCE_SCATTER;
    info.recvCount = 1024;
    info.recvType = HCCL_DATA_TYPE_FP32;
    // recvCount * rankSize * 4 = 1024 * 8 * 4 = 32768
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 32768ULL);
}

// ========== AllReduce ==========

TEST_F(CalcOpDataVolumeTest, AllReduce_FP32_Expect_CorrectVolume)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLREDUCE;
    info.sendCount = 1024;
    info.sendType = HCCL_DATA_TYPE_FP32;
    // sendCount * 4 = 1024 * 4 = 4096
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 4096ULL);
}

TEST_F(CalcOpDataVolumeTest, AllReduce_INT64_Expect_CorrectVolume)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLREDUCE;
    info.sendCount = 512;
    info.sendType = HCCL_DATA_TYPE_INT64;
    // 512 * 8 = 4096
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 4096ULL);
}

// ========== Broadcast ==========

TEST_F(CalcOpDataVolumeTest, Broadcast_FP32_Expect_CorrectVolume)
{
    info.coll = HcclCMDType::HCCL_CMD_BROADCAST;
    info.sendCount = 1024;
    info.sendType = HCCL_DATA_TYPE_FP32;
    // sendCount * 4 = 4096
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 4096ULL);
}

TEST_F(CalcOpDataVolumeTest, Broadcast_FP64_Expect_CorrectVolume)
{
    info.coll = HcclCMDType::HCCL_CMD_BROADCAST;
    info.sendCount = 1024;
    info.sendType = HCCL_DATA_TYPE_FP64;
    // 1024 * 8 = 8192
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 8192ULL);
}

// ========== AlltoAll ==========

TEST_F(CalcOpDataVolumeTest, AlltoAll_FP32_Expect_CorrectVolume)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLTOALL;
    info.sendCount = 1024;
    info.sendType = HCCL_DATA_TYPE_FP32;
    // sendCount * rankSize * 4 = 1024 * 8 * 4 = 32768
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 32768ULL);
}

// ========== Reduce ==========

TEST_F(CalcOpDataVolumeTest, Reduce_FP32_Expect_CorrectVolume)
{
    info.coll = HcclCMDType::HCCL_CMD_REDUCE;
    info.sendCount = 1024;
    info.sendType = HCCL_DATA_TYPE_FP32;
    // sendCount * 4 = 4096
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 4096ULL);
}

// ========== Scatter ==========

TEST_F(CalcOpDataVolumeTest, Scatter_FP32_Expect_CorrectVolume)
{
    info.coll = HcclCMDType::HCCL_CMD_SCATTER;
    info.recvCount = 1024;
    info.recvType = HCCL_DATA_TYPE_FP32;
    // recvCount * rankSize * 4 = 32768
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 32768ULL);
}

// ========== V类算子不参与排序，统一返回0 ==========

TEST_F(CalcOpDataVolumeTest, AlltoAllV_Expect_Zero)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLTOALLV;
    info.sendCounts = nullptr;
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 0ULL);
}

TEST_F(CalcOpDataVolumeTest, AlltoAllVC_Expect_Zero)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLTOALLVC;
    info.sendCounts = nullptr;
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 0ULL);
}

TEST_F(CalcOpDataVolumeTest, AllGatherV_Expect_Zero)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLGATHER_V;
    info.recvCounts = nullptr;
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 0ULL);
}

TEST_F(CalcOpDataVolumeTest, ReduceScatterV_Expect_Zero)
{
    info.coll = HcclCMDType::HCCL_CMD_REDUCE_SCATTER_V;
    info.sendCounts = nullptr;
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 0ULL);
}

// ========== unknown op type ==========

TEST_F(CalcOpDataVolumeTest, UnknownOpType_Expect_Zero)
{
    info.coll = static_cast<HcclCMDType>(999); // unknown op type
    info.sendCount = 1024;
    info.sendType = HCCL_DATA_TYPE_FP32;
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 0ULL);
}

// ========== 非V类算子按数据量降序排列 ==========

TEST_F(CalcOpDataVolumeTest, SortOrder_LargerVolumeComesFirst)
{
    // AllGather 25M FP32 → 25M * 8 * 4 = 800MB
    // AllReduce 10M FP32 → 10M * 4 = 40MB
    // Broadcast 256 FP32 → 256 * 4 = 1KB
    std::vector<hcclOpInfo> tasks(3);

    tasks[0].coll = HcclCMDType::HCCL_CMD_BROADCAST;
    tasks[0].sendCount = 256;
    tasks[0].sendType = HCCL_DATA_TYPE_FP32;

    tasks[1].coll = HcclCMDType::HCCL_CMD_ALLGATHER;
    tasks[1].sendCount = 25ULL * 1024 * 1024;
    tasks[1].sendType = HCCL_DATA_TYPE_FP32;

    tasks[2].coll = HcclCMDType::HCCL_CMD_ALLREDUCE;
    tasks[2].sendCount = 10ULL * 1024 * 1024;
    tasks[2].sendType = HCCL_DATA_TYPE_FP32;

    std::stable_sort(tasks.begin(), tasks.end(),
        [this](const hcclOpInfo& a, const hcclOpInfo& b) {
            return calcOpDataVolume(a, rankSize) > calcOpDataVolume(b, rankSize);
        });

    EXPECT_EQ(tasks[0].coll, HcclCMDType::HCCL_CMD_ALLGATHER);
    EXPECT_EQ(tasks[1].coll, HcclCMDType::HCCL_CMD_ALLREDUCE);
    EXPECT_EQ(tasks[2].coll, HcclCMDType::HCCL_CMD_BROADCAST);
}

// ========== V类算子分区到末尾且保持原序 ==========

TEST_F(CalcOpDataVolumeTest, SortOrder_VariantsToEndPreserveOrder)
{
    // 输入: AlltoAllV_A, AllGather, AlltoAllV_B, AllReduce, ReduceScatterV, Broadcast
    // 期望: AllGather > AllReduce > Broadcast 按数据量降序, 然后 V类保持原序
    std::vector<hcclOpInfo> tasks(6);

    tasks[0].coll = HcclCMDType::HCCL_CMD_ALLTOALLV;   // V, #1
    tasks[0].sendCounts = nullptr;
    tasks[0].sendType = HCCL_DATA_TYPE_FP32;

    tasks[1].coll = HcclCMDType::HCCL_CMD_ALLGATHER;    // non-V, large
    tasks[1].sendCount = 1024;
    tasks[1].sendType = HCCL_DATA_TYPE_FP32;

    tasks[2].coll = HcclCMDType::HCCL_CMD_ALLTOALLV;    // V, #2
    tasks[2].sendCounts = nullptr;
    tasks[2].sendType = HCCL_DATA_TYPE_FP32;

    tasks[3].coll = HcclCMDType::HCCL_CMD_BROADCAST;    // non-V, small
    tasks[3].sendCount = 256;
    tasks[3].sendType = HCCL_DATA_TYPE_FP32;

    tasks[4].coll = HcclCMDType::HCCL_CMD_REDUCE_SCATTER_V;  // V, #3
    tasks[4].sendCounts = nullptr;
    tasks[4].sendType = HCCL_DATA_TYPE_FP32;

    tasks[5].coll = HcclCMDType::HCCL_CMD_ALLREDUCE;     // non-V, medium
    tasks[5].sendCount = 512;
    tasks[5].sendType = HCCL_DATA_TYPE_FP32;

    auto isVariant = [](const hcclOpInfo& op) {
        return op.coll == HcclCMDType::HCCL_CMD_ALLTOALLV ||
               op.coll == HcclCMDType::HCCL_CMD_ALLTOALLVC ||
               op.coll == HcclCMDType::HCCL_CMD_ALLGATHER_V ||
               op.coll == HcclCMDType::HCCL_CMD_REDUCE_SCATTER_V;
    };
    auto itV = std::stable_partition(tasks.begin(), tasks.end(),
        [&](const hcclOpInfo& op) { return !isVariant(op); });
    std::stable_sort(tasks.begin(), itV,
        [this](const hcclOpInfo& a, const hcclOpInfo& b) {
            return calcOpDataVolume(a, rankSize) > calcOpDataVolume(b, rankSize);
        });

    // 前3个非V类按数据量降序: AllGather(32768) > AllReduce(2048) > Broadcast(1024)
    ASSERT_EQ(tasks[0].coll, HcclCMDType::HCCL_CMD_ALLGATHER);
    ASSERT_EQ(tasks[1].coll, HcclCMDType::HCCL_CMD_ALLREDUCE);
    ASSERT_EQ(tasks[2].coll, HcclCMDType::HCCL_CMD_BROADCAST);
    // 后3个V类保持原序: ALLTOALLV, ALLTOALLV, REDUCE_SCATTER_V
    ASSERT_EQ(tasks[3].coll, HcclCMDType::HCCL_CMD_ALLTOALLV);
    ASSERT_EQ(tasks[4].coll, HcclCMDType::HCCL_CMD_ALLTOALLV);
    ASSERT_EQ(tasks[5].coll, HcclCMDType::HCCL_CMD_REDUCE_SCATTER_V);
}

// ========== edge case: zero count ==========

TEST_F(CalcOpDataVolumeTest, ZeroCount_Expect_Zero)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLREDUCE;
    info.sendCount = 0;
    info.sendType = HCCL_DATA_TYPE_FP32;
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 0ULL);
}

// ========== edge case: rankSize = 1 ==========

TEST_F(CalcOpDataVolumeTest, SingleRank_AllGather_Expect_NoMultiplier)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLGATHER;
    info.sendCount = 1024;
    info.sendType = HCCL_DATA_TYPE_FP32;
    // 1024 * 1 * 4 = 4096 (no rankSize amplification)
    EXPECT_EQ(calcOpDataVolume(info, 1U), 4096ULL);
}

// ========== INT128 (16 bytes) ==========

TEST_F(CalcOpDataVolumeTest, AllReduce_INT128_Expect_16BytesPerElement)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLREDUCE;
    info.sendCount = 100;
    info.sendType = HCCL_DATA_TYPE_INT128;
    // 100 * 16 = 1600
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 1600ULL);
}
