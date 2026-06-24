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
 * @brief calcOpDataVolume 函数测试类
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

// ========== AlltoAllV ==========

TEST_F(CalcOpDataVolumeTest, AlltoAllV_Expect_SumOfCountsTimesTypeSize)
{
    u64 sendCountsData[] = {10, 20, 30, 40, 50, 60, 70, 80};
    info.coll = HcclCMDType::HCCL_CMD_ALLTOALLV;
    info.sendCounts = sendCountsData;
    info.sendType = HCCL_DATA_TYPE_FP32;
    // sum(10..80) = 360; 360 * 4 = 1440
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 1440ULL);
}

TEST_F(CalcOpDataVolumeTest, AlltoAllV_NullCounts_Expect_Zero)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLTOALLV;
    info.sendCounts = nullptr;
    info.sendType = HCCL_DATA_TYPE_FP32;
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 0ULL);
}

// ========== AlltoAllVC ==========

TEST_F(CalcOpDataVolumeTest, AlltoAllVC_Expect_SumOfMatrixElementsTimesTypeSize)
{
    // rankSize × rankSize = 8 × 8 sendCountMatrix
    u64 sendCountsData[64];
    for (u32 i = 0; i < 64; i++) sendCountsData[i] = 100;
    info.coll = HcclCMDType::HCCL_CMD_ALLTOALLVC;
    info.sendCounts = sendCountsData;
    info.sendType = HCCL_DATA_TYPE_FP16;
    // sum = 64 * 100 = 6400; 6400 * 2 = 12800
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 12800ULL);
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

// ========== AllGatherV ==========

TEST_F(CalcOpDataVolumeTest, AllGatherV_Expect_SumOfRecvCountsTimesTypeSize)
{
    u64 recvCountsData[] = {1, 2, 3, 4, 5, 6, 7, 8};
    info.coll = HcclCMDType::HCCL_CMD_ALLGATHER_V;
    info.recvCounts = recvCountsData;
    info.recvType = HCCL_DATA_TYPE_FP64;
    // sum = 36; 36 * 8 = 288
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 288ULL);
}

TEST_F(CalcOpDataVolumeTest, AllGatherV_NullCounts_Expect_Zero)
{
    info.coll = HcclCMDType::HCCL_CMD_ALLGATHER_V;
    info.recvCounts = nullptr;
    info.recvType = HCCL_DATA_TYPE_FP32;
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 0ULL);
}

// ========== ReduceScatterV ==========

TEST_F(CalcOpDataVolumeTest, ReduceScatterV_Expect_SumOfSendCountsTimesTypeSize)
{
    u64 sendCountsData[] = {16, 32, 48, 64, 80, 96, 112, 128};
    info.coll = HcclCMDType::HCCL_CMD_REDUCE_SCATTER_V;
    info.sendCounts = sendCountsData;
    info.sendType = HCCL_DATA_TYPE_INT32;
    // sum = 576; 576 * 4 = 2304
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 2304ULL);
}

// ========== unknown op type ==========

TEST_F(CalcOpDataVolumeTest, UnknownOpType_Expect_Zero)
{
    info.coll = static_cast<HcclCMDType>(999); // unknown op type
    info.sendCount = 1024;
    info.sendType = HCCL_DATA_TYPE_FP32;
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 0ULL);
}

// ========== sorting order ==========

TEST_F(CalcOpDataVolumeTest, SortOrder_LargerVolumeComesFirst)
{
    // AllGather with 100MB > AllReduce with 10MB > Broadcast with 1KB
    std::vector<hcclOpInfo> tasks(3);

    // Large: AllGather, 25M FP32 elements → 25M * 8 * 4 = 800MB
    tasks[0].coll = HcclCMDType::HCCL_CMD_ALLGATHER;
    tasks[0].sendCount = 25ULL * 1024 * 1024;
    tasks[0].sendType = HCCL_DATA_TYPE_FP32;

    // Medium: AllReduce, 10M FP32 elements → 10M * 4 = 40MB
    tasks[1].coll = HcclCMDType::HCCL_CMD_ALLREDUCE;
    tasks[1].sendCount = 10ULL * 1024 * 1024;
    tasks[1].sendType = HCCL_DATA_TYPE_FP32;

    // Small: Broadcast, 256 FP32 elements → 256 * 4 = 1KB
    tasks[2].coll = HcclCMDType::HCCL_CMD_BROADCAST;
    tasks[2].sendCount = 256;
    tasks[2].sendType = HCCL_DATA_TYPE_FP32;

    std::sort(tasks.begin(), tasks.end(),
        [this](const hcclOpInfo& a, const hcclOpInfo& b) {
            return calcOpDataVolume(a, rankSize) > calcOpDataVolume(b, rankSize);
        });

    EXPECT_EQ(tasks[0].coll, HcclCMDType::HCCL_CMD_ALLGATHER);
    EXPECT_EQ(tasks[1].coll, HcclCMDType::HCCL_CMD_ALLREDUCE);
    EXPECT_EQ(tasks[2].coll, HcclCMDType::HCCL_CMD_BROADCAST);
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

// ========== invalid data type ==========

TEST_F(CalcOpDataVolumeTest, InvalidDataType_Expect_FallbackToOne)
{
    info.coll = HcclCMDType::HCCL_CMD_BROADCAST;
    info.sendCount = 100;
    info.sendType = HCCL_DATA_TYPE_RESERVED; // invalid, falls back to 1
    // 100 * 1 = 100
    EXPECT_EQ(calcOpDataVolume(info, rankSize), 100ULL);
}
