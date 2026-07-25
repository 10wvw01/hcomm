/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <gtest/gtest.h>

#include <initializer_list>

#include "rank_addr_utils.h"

namespace {
const char *const EID_A = "000000000000000000000000c0010011";
const char *const EID_B = "000000000000000000000000c0010012";

json CreateRankAddr(const char *eid, const char *planeId, std::initializer_list<const char *> ports)
{
    json entry = {{"addr", eid}, {"addr_type", "EID"}, {"plane_id", planeId}, {"ports", json::array()}};
    for (const auto *port : ports) {
        entry["ports"].push_back(port);
    }
    return entry;
}
} // namespace

TEST(RankAddrUtilsTest, GivenDistinctEids_WhenAppending_ThenKeepBothEntries)
{
    json rankAddrList = json::array();

    AppendOrMergeRankAddr(rankAddrList, CreateRankAddr(EID_A, "planeA", {"0/1"}));
    AppendOrMergeRankAddr(rankAddrList, CreateRankAddr(EID_B, "planeA", {"1/0"}));

    ASSERT_EQ(rankAddrList.size(), 2);
    EXPECT_EQ(rankAddrList[0]["addr"], EID_A);
    EXPECT_EQ(rankAddrList[1]["addr"], EID_B);
}

TEST(RankAddrUtilsTest, GivenExactDuplicate_WhenAppending_ThenKeepSingleEntry)
{
    json rankAddrList = json::array();
    const json rankAddr = CreateRankAddr(EID_A, "planeA", {"0/1"});

    AppendOrMergeRankAddr(rankAddrList, rankAddr);
    AppendOrMergeRankAddr(rankAddrList, rankAddr);

    ASSERT_EQ(rankAddrList.size(), 1);
    ASSERT_EQ(rankAddrList[0]["ports"].size(), 1);
    EXPECT_EQ(rankAddrList[0]["ports"][0], "0/1");
}

TEST(RankAddrUtilsTest, GivenDuplicateWithNewPort_WhenAppending_ThenMergePortsInOrder)
{
    json rankAddrList = json::array();

    AppendOrMergeRankAddr(rankAddrList, CreateRankAddr(EID_A, "planeA", {"0/1"}));
    AppendOrMergeRankAddr(rankAddrList, CreateRankAddr(EID_A, "planeA", {"1/0", "0/1"}));

    ASSERT_EQ(rankAddrList.size(), 1);
    ASSERT_EQ(rankAddrList[0]["ports"].size(), 2);
    EXPECT_EQ(rankAddrList[0]["ports"][0], "0/1");
    EXPECT_EQ(rankAddrList[0]["ports"][1], "1/0");
}

TEST(RankAddrUtilsTest, GivenSameEidOnDifferentPlanes_WhenAppending_ThenKeepSeparateEntries)
{
    json rankAddrList = json::array();

    AppendOrMergeRankAddr(rankAddrList, CreateRankAddr(EID_A, "planeA", {"0/1"}));
    AppendOrMergeRankAddr(rankAddrList, CreateRankAddr(EID_A, "planeB", {"1/0"}));

    ASSERT_EQ(rankAddrList.size(), 2);
    EXPECT_EQ(rankAddrList[0]["plane_id"], "planeA");
    EXPECT_EQ(rankAddrList[1]["plane_id"], "planeB");
}

TEST(RankAddrUtilsTest, GivenSameEidWithDifferentAddrTypes_WhenAppending_ThenKeepSeparateEntries)
{
    json rankAddrList = json::array();
    json eidAddr = CreateRankAddr(EID_A, "planeA", {"0/1"});
    json ipAddr = CreateRankAddr(EID_A, "planeA", {"1/0"});
    ipAddr["addr_type"] = "IP";

    AppendOrMergeRankAddr(rankAddrList, eidAddr);
    AppendOrMergeRankAddr(rankAddrList, ipAddr);

    ASSERT_EQ(rankAddrList.size(), 2);
    EXPECT_EQ(rankAddrList[0]["addr_type"], "EID");
    EXPECT_EQ(rankAddrList[1]["addr_type"], "IP");
}
