/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <array>
#include <cstring>

#include "gtest/gtest.h"
#include <mockcpp/mokc.h>
#include <mockcpp/mockcpp.hpp>
#define private public
#include "ub_conn_lite.h"
#include "reduce_in.h"
#include "stream_lite.h"
#include "ascend_hal.h"
#include "rtsq_base.h"
#include "sqe.h"
#include "internal_exception.h"
#include "aicpu_desc_cache.h"
#undef private

using namespace Hccl;

class AicpuUbConnLiteTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "UbConnLite tests set up." << std::endl;
    }

    static void TearDownTestCase()
    {
        std::cout << "UbConnLite tests tear down." << std::endl;
    }

    virtual void SetUp()
    {
        MOCKER_CPP(&RtsqBase::QuerySqBaseAddr).stubs().with(mockcpp::any()).will(returnValue(reinterpret_cast<u64>(&mockSq)));
        MOCKER_CPP(&RtsqBase::QuerySqDepth).stubs().with(mockcpp::any()).will(returnValue(static_cast<u32>(AC_SQE_MAX_CNT)));
        MOCKER_CPP(&RtsqBase::QuerySqStatusByType).stubs().with(mockcpp::any()).will(returnValue(static_cast<u32>(0)));
        MOCKER_CPP(&RtsqBase::ConfigSqStatusByType).stubs();
        std::cout << "A Test case in UbConnLite SetUP" << std::endl;
    }

    virtual void TearDown()
    {
        hcomm::AicpuDescCache::GetInstance().Abort();
        GlobalMockObject::verify();
        std::cout << "A Test case in UbConnLite TearDown" << std::endl;
    }

    u8  mockSq[AC_SQE_SIZE * AC_SQE_MAX_CNT]{0};
};

TEST_F(AicpuUbConnLiteTest, test_RmaConnLite)
{
    RmaConnLite rdma(1);
    EXPECT_EQ(1, rdma.GetQpVa());

    UbJettyLiteId   id(1, 1, 1);
    UbJettyLiteAttr attr(1, 1, 1, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    RmaConnLite ub(id, attr, rmtEid);

    std::cout << ub.Describe() << std::endl;

    EXPECT_EQ(1, ub.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ub.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ub.GetRmtEid().raw[0]);
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_construct_by_unique_id)
{
    std::vector<char> data(57, 0);
    UbConnLite ubConn(data);
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_Read)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 1, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    RmaBufSliceLite      loc(0x1111, 64, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 64, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(0x000000000000ffff);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    EXPECT_NO_THROW(ubConn.Read(loc, rmt, cfg, stream, out));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_Read_Slice)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 4, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 257*1024*1024, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 257*1024*1024, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(0x000000000000ffff);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_NO_THROW(ubConn.Read(loc, rmt, cfg, stream, out));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_ReadReduce_Slice)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 4, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 257*1024*1024, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 257*1024*1024, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(1);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    ReduceIn            reduceIn(DataType::INT8, ReduceOp::SUM);
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_NO_THROW(ubConn.ReadReduce(reduceIn, loc, rmt, stream, cfg, out));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_ReadReduce)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 1, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 64, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 64, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(1);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    ReduceIn            reduceIn(DataType::INT8, ReduceOp::SUM);
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_NO_THROW(ubConn.ReadReduce(reduceIn, loc, rmt, stream, cfg, out));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_Write)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 1, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 64, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 64, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(0x000000000000ffff);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_NO_THROW(ubConn.Write(loc, rmt, cfg, stream, out));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_Write_Slice)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 4, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 257*1024*1024, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 257*1024*1024, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(0x000000000000ffff);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_NO_THROW(ubConn.Write(loc, rmt, cfg, stream, out));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_WriteReduceWithNotify)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 4096, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    std::cout << ubConn.Describe() << std::endl;

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 64, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 64, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(1);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);

    MOCKER(memset_s).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER(memcpy_s).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));

    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::INT8, ReduceOp::SUM, loc, rmt, cfg, stream, out, notify, notifyData));
    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::INT16, ReduceOp::MAX, loc, rmt, cfg, stream, out, notify, notifyData));
    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::INT32, ReduceOp::MIN, loc, rmt, cfg, stream, out, notify, notifyData));
    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::FP16, ReduceOp::SUM, loc, rmt, cfg, stream, out, notify, notifyData));
    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::FP32, ReduceOp::MAX, loc, rmt, cfg, stream, out, notify, notifyData));
    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::UINT8, ReduceOp::MAX, loc, rmt, cfg, stream, out, notify, notifyData));
    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::UINT32, ReduceOp::MAX, loc, rmt, cfg, stream, out, notify, notifyData));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_WriteReduceWithNotify_Slice)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 4096, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    std::cout << ubConn.Describe() << std::endl;

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 257*1024*1024, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 257*1024*1024, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(1);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);

    MOCKER(memset_s).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER(memcpy_s).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::INT8, ReduceOp::SUM, loc, rmt, cfg, stream, out, notify, notifyData));
    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::INT16, ReduceOp::MAX, loc, rmt, cfg, stream, out, notify, notifyData));
    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::INT32, ReduceOp::MIN, loc, rmt, cfg, stream, out, notify, notifyData));
    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::FP16, ReduceOp::SUM, loc, rmt, cfg, stream, out, notify, notifyData));
    EXPECT_NO_THROW(
        ubConn.WriteReduceWithNotify(DataType::FP32, ReduceOp::MAX, loc, rmt, cfg, stream, out, notify, notifyData));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_WriteWithNotify)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 4096, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 64, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 64, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(1);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);

    MOCKER(memset_s).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER(memcpy_s).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_NO_THROW(ubConn.WriteWithNotify(loc, rmt, cfg, out, notify, stream, notifyData));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_WriteWithNotify_CacheReplayRefreshesDynamicFields)
{
    auto &cache = hcomm::AicpuDescCache::GetInstance();
    cache.Abort();
    UbJettyLiteId id(1U, 1U, 1U);
    alignas(8) u8 sqVa[8U * 64U]{};
    UbJettyLiteAttr attr(1U, reinterpret_cast<u64>(sqVa), 8U, 1U, false);
    Eid rmtEid{};
    UbConnLite ubConn(id, attr, rmtEid);
    StreamLite stream;
    SqeConfigLite cfg;
    ConnLiteOperationOut out;

    ASSERT_TRUE(cache.Begin(2U));
    ASSERT_TRUE(cache.BeginRound(0U));
    RmaBufSliceLite loc0(0x1000U, 64U, 0U, 1U);
    RmtRmaBufSliceLite rmt0(0x2000U, 64U, 0U, 2U, 3U, UINT32_MAX);
    RmtRmaBufSliceLite notify0(0x3000U, 64U, 0U, 4U, 5U, UINT32_MAX);
    ubConn.WriteWithNotify(loc0, rmt0, cfg, out, notify0, stream, 6U);
    cache.FinishUdmaDoorbell();
    ASSERT_TRUE(cache.EndRound());

    ubConn.pi = 7U;
    ASSERT_TRUE(cache.BeginRound(1U));
    RmaBufSliceLite loc1(0x100000000ULL, 64U, 0U, 7U);
    RmtRmaBufSliceLite rmt1(0x200000000ULL, 64U, 0U, 8U, 9U, UINT32_MAX);
    RmtRmaBufSliceLite notify1(0x300000000ULL, 64U, 0U, 10U, 11U, UINT32_MAX);
    const u64 notifyData = 0x400000005ULL;
    ubConn.WriteWithNotify(loc1, rmt1, cfg, out, notify1, stream, notifyData);
    ASSERT_TRUE(cache.IsEnabled());
    ASSERT_EQ(cache.GetReplayCursor(), 1U);

    alignas(8) std::array<u8, 128U> replayedBytes{};
    std::memcpy(replayedBytes.data(), sqVa + 7U * 64U, 64U);
    std::memcpy(replayedBytes.data() + 64U, sqVa, 64U);
    const auto *replayed = reinterpret_cast<const UdmaSqeWriteWithNotify *>(replayedBytes.data());
    // The 128 B builder advances PI before filling owner. Replay must preserve that behavior.
    EXPECT_EQ(replayed->comm.owner, 0U);
    EXPECT_EQ(replayed->comm.rmtObjId, 8U);
    EXPECT_EQ(replayed->comm.rmtTokenValue, 9U);
    EXPECT_EQ(replayed->comm.rmtAddrLow, 0U);
    EXPECT_EQ(replayed->comm.rmtAddrHigh, 2U);
    EXPECT_EQ(replayed->localU.sge.tokenId, 7U);
    EXPECT_EQ(replayed->localU.sge.dataAddrLow, 0U);
    EXPECT_EQ(replayed->localU.sge.dataAddrHigh, 1U);
    EXPECT_EQ(replayed->notify.notifyTokenId, 10U);
    EXPECT_EQ(replayed->notify.notifyTokenValue, 11U);
    EXPECT_EQ(replayed->notify.notifyAddrLow, 0U);
    EXPECT_EQ(replayed->notify.notifyAddrHigh, 3U);
    EXPECT_EQ(replayed->notify.notifyDataLow, 5U);
    EXPECT_EQ(replayed->notify.notifyDataHigh, 4U);
    EXPECT_EQ(out.pi, 9U);
    EXPECT_EQ(ubConn.piDetourCount, 1U);

    cache.FinishUdmaDoorbell();
    EXPECT_TRUE(cache.EndRound());
    cache.End();
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_Write_CacheReplayRefreshes64ByteWqeEachRound)
{
    auto &cache = hcomm::AicpuDescCache::GetInstance();
    cache.Abort();
    UbJettyLiteId id(1U, 1U, 1U);
    alignas(8) u8 sqVa[8U * 64U]{};
    UbJettyLiteAttr attr(1U, reinterpret_cast<u64>(sqVa), 8U, 1U, false);
    Eid rmtEid{};
    UbConnLite ubConn(id, attr, rmtEid);
    StreamLite stream;
    SqeConfigLite cfg;
    ConnLiteOperationOut out;

    ASSERT_TRUE(cache.Begin(3U));
    ASSERT_TRUE(cache.BeginRound(0U));
    RmaBufSliceLite loc0(0x1000U, 64U, 0U, 1U);
    RmtRmaBufSliceLite rmt0(0x2000U, 64U, 0U, 2U, 3U, UINT32_MAX);
    ubConn.Write(loc0, rmt0, cfg, stream, out);
    cache.FinishUdmaDoorbell();
    ASSERT_TRUE(cache.EndRound());

    ubConn.pi = 7U;
    ASSERT_TRUE(cache.BeginRound(1U));
    RmaBufSliceLite loc1(0x100000000ULL, 64U, 0U, 7U);
    RmtRmaBufSliceLite rmt1(0x200000000ULL, 64U, 0U, 8U, 9U, UINT32_MAX);
    ubConn.Write(loc1, rmt1, cfg, stream, out);

    const auto *round1 = reinterpret_cast<const UdmaSqeWrite *>(sqVa + 7U * 64U);
    EXPECT_EQ(round1->comm.owner, 1U);
    EXPECT_EQ(round1->comm.rmtObjId, 8U);
    EXPECT_EQ(round1->comm.rmtTokenValue, 9U);
    EXPECT_EQ(round1->comm.rmtAddrLow, 0U);
    EXPECT_EQ(round1->comm.rmtAddrHigh, 2U);
    EXPECT_EQ(round1->u.sge.tokenId, 7U);
    EXPECT_EQ(round1->u.sge.dataAddrLow, 0U);
    EXPECT_EQ(round1->u.sge.dataAddrHigh, 1U);
    EXPECT_EQ(out.pi, 8U);
    EXPECT_EQ(ubConn.piDetourCount, 1U);
    cache.FinishUdmaDoorbell();
    ASSERT_TRUE(cache.EndRound());

    ASSERT_TRUE(cache.BeginRound(2U));
    RmaBufSliceLite loc2(0x500000000ULL, 64U, 0U, 10U);
    RmtRmaBufSliceLite rmt2(0x600000000ULL, 64U, 0U, 11U, 12U, UINT32_MAX);
    ubConn.Write(loc2, rmt2, cfg, stream, out);

    const auto *round2 = reinterpret_cast<const UdmaSqeWrite *>(sqVa);
    EXPECT_EQ(round2->comm.owner, 0U);
    EXPECT_EQ(round2->comm.rmtObjId, 11U);
    EXPECT_EQ(round2->comm.rmtTokenValue, 12U);
    EXPECT_EQ(round2->comm.rmtAddrLow, 0U);
    EXPECT_EQ(round2->comm.rmtAddrHigh, 6U);
    EXPECT_EQ(round2->u.sge.tokenId, 10U);
    EXPECT_EQ(round2->u.sge.dataAddrLow, 0U);
    EXPECT_EQ(round2->u.sge.dataAddrHigh, 5U);
    EXPECT_EQ(out.pi, 9U);
    EXPECT_EQ(ubConn.piDetourCount, 1U);
    cache.FinishUdmaDoorbell();
    EXPECT_TRUE(cache.EndRound());
    cache.End();
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_Write_CacheReplayRejectsChangedSliceStructure)
{
    auto &cache = hcomm::AicpuDescCache::GetInstance();
    cache.Abort();
    UbJettyLiteId id(1U, 1U, 1U);
    alignas(8) u8 sqVa[8U * 64U]{};
    UbJettyLiteAttr attr(1U, reinterpret_cast<u64>(sqVa), 8U, 1U, false);
    Eid rmtEid{};
    UbConnLite ubConn(id, attr, rmtEid);
    StreamLite stream;
    SqeConfigLite cfg;
    ConnLiteOperationOut out;

    ubConn.maxWriteSize = 64U;
    ASSERT_TRUE(cache.Begin(2U));
    ASSERT_TRUE(cache.BeginRound(0U));
    RmaBufSliceLite loc0(0x1000U, 128U, 0U, 1U);
    RmtRmaBufSliceLite rmt0(0x2000U, 128U, 0U, 2U, 3U, UINT32_MAX);
    ubConn.Write(loc0, rmt0, cfg, stream, out);
    cache.FinishUdmaDoorbell();
    ASSERT_TRUE(cache.EndRound());
    ASSERT_EQ(out.pi, 2U);

    ubConn.maxWriteSize = 128U;
    ASSERT_TRUE(cache.BeginRound(1U));
    RmaBufSliceLite loc1(0x3000U, 128U, 0U, 4U);
    RmtRmaBufSliceLite rmt1(0x4000U, 128U, 0U, 5U, 6U, UINT32_MAX);
    ubConn.Write(loc1, rmt1, cfg, stream, out);

    EXPECT_FALSE(cache.IsEnabled());
    EXPECT_EQ(cache.GetReplayCursor(), 0U);
    EXPECT_EQ(out.pi, 3U);
    const auto *rebuilt = reinterpret_cast<const UdmaSqeWrite *>(sqVa + 2U * 64U);
    EXPECT_EQ(rebuilt->u.sge.length, 128U);
    EXPECT_EQ(rebuilt->u.sge.tokenId, 4U);
    cache.FinishUdmaDoorbell();
    EXPECT_FALSE(cache.EndRound());
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_WriteWithNotify_Detour)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 3, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 64, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 64, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(1);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    ubConn.ci = 0;
    EXPECT_NO_THROW(ubConn.Write(loc, rmt, cfg, stream, out));
    EXPECT_NO_THROW(ubConn.Write(loc, rmt, cfg, stream, out));

    ubConn.ci = 1;
    MOCKER(memset_s).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER(memcpy_s).stubs().with(mockcpp::any()).will(returnValue(0));
    EXPECT_NO_THROW(ubConn.WriteWithNotify(loc, rmt, cfg, out, notify, stream, notifyData));
    EXPECT_EQ(1, ubConn.piDetourCount);
    EXPECT_EQ(0, ubConn.ciDetourCount);

    ubConn.ci = 4;
    ubConn.ciDetourCount = 1;
    EXPECT_NO_THROW(ubConn.WriteWithNotify(loc, rmt, cfg, out, notify, stream, notifyData));
    EXPECT_EQ(2, ubConn.piDetourCount);
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_WriteWithNotify_Throw)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 3, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 64, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 64, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(1);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    ubConn.ci = 0;
    MOCKER(memset_s).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER(memcpy_s).stubs().with(mockcpp::any()).will(returnValue(0));
    EXPECT_THROW(ubConn.WriteWithNotify(loc, rmt, cfg, out, notify, stream, notifyData), InternalException);

    ubConn.ci = 2;
    MOCKER(memset_s).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER(memcpy_s).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_THROW(ubConn.WriteWithNotify(loc, rmt, cfg, out, notify, stream, notifyData), InternalException);
    EXPECT_EQ(1, ubConn.piDetourCount);
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_WriteWithNotify_Slice)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 4096, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 257*1024*1024, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 257*1024*1024, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(1);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    MOCKER(memset_s).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER(memcpy_s).stubs().with(mockcpp::any()).will(returnValue(0));
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_NO_THROW(ubConn.WriteWithNotify(loc, rmt, cfg, out, notify, stream, notifyData));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_InlineWrite)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 1, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 64, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 64, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(1);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    u8  write_data(1);
    u16 write_dsize(1);
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_NO_THROW(ubConn.InlineWrite(&write_data, write_dsize, rmt, cfg, stream, out));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_WriteReducee)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 1, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 64, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 64, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(1);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_NO_THROW(ubConn.WriteReduce(DataType::INT8, ReduceOp::SUM, loc, stream, rmt, cfg, out));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_WriteReduce_Slice)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 4, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    EXPECT_EQ(1, ubConn.GetUbJettyLiteId().GetDieId());
    EXPECT_EQ(1, ubConn.GetUbJettyLiteAttr().dbAddr_);
    EXPECT_EQ(1, ubConn.GetRmtEid().raw[0]);

    RmaBufSliceLite      loc(0x1111, 257*1024*1024, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, 257*1024*1024, 1, 1, 1, UINT32_MAX);
    RmtRmaBufSliceLite   notify(0x2222, 64, 1, 1, 1, UINT32_MAX);
    u64                  notifyData(1);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    u8                   data[512];
    out.pi            = 0;
    out.data          = data;
    UdmaSqeWrite *sqe = (UdmaSqeWrite *)out.data;
    out.dataSize      = 64;
    rmt.GetTokenValue();
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    EXPECT_NO_THROW(ubConn.WriteReduce(DataType::INT8, ReduceOp::SUM, loc, stream, rmt, cfg, out));
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_BatchOneSidedRead)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 4, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    u32 dataSize = 400*1024*1024;
    RmaBufSliceLite      loc(0x1111, dataSize, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, dataSize, 1, 1, 1, UINT32_MAX);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    ubConn.BatchOneSidedRead({loc}, {rmt}, cfg, stream, out);
}

TEST_F(AicpuUbConnLiteTest, test_UBConnLite_BatchOneSidedWrite)
{
    UbJettyLiteId   id(1, 1, 1);
    u8              sqVa[1024];
    u64             sqVAaddr = reinterpret_cast<u64>(sqVa);
    UbJettyLiteAttr attr(1, sqVAaddr, 4, 1, false);
    Eid           rmtEid;
    rmtEid.raw[0] = 1;

    UbConnLite ubConn(id, attr, rmtEid);

    u32 dataSize = 400*1024*1024;
    RmaBufSliceLite      loc(0x1111, dataSize, 1, 1);
    RmtRmaBufSliceLite   rmt(0x2222, dataSize, 1, 1, 1, UINT32_MAX);
    SqeConfigLite        cfg;
    ConnLiteOperationOut out;
    std::vector<char> uniqueId{};
    StreamLite stream(uniqueId);
    MOCKER_CPP(&RtsqBase::QuerySqHead).stubs().with(mockcpp::any()).will(returnValue(1));
    MOCKER_CPP(&RtsqBase::QuerySqTail).stubs().with(mockcpp::any()).will(returnValue(1));
    ubConn.BatchOneSidedWrite({loc}, {rmt}, cfg, stream, out);
}
