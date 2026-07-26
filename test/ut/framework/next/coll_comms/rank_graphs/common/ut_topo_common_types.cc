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

#include <functional>

#include "topo_common_types.h"

TEST(TopoCommonTypesTest, Ut_CommAddrEqual_When_ReservedOrUnknownType_Expect_DistinguishType)
{
    CommAddr lhs{};
    CommAddr rhs{};
    lhs.type = COMM_ADDR_TYPE_RESERVED;
    rhs.type = COMM_ADDR_TYPE_RESERVED;
    EXPECT_TRUE(lhs == rhs);

    lhs.type = static_cast<CommAddrType>(4);
    rhs.type = static_cast<CommAddrType>(4);
    EXPECT_FALSE(lhs == rhs);
}

TEST(TopoCommonTypesTest, Ut_CommAddrHash_When_IPv6BytesRepeatEveryEightBytes_Expect_NoCollision)
{
    CommAddr zeroAddress{};
    CommAddr repeatedAddress{};
    zeroAddress.type = COMM_ADDR_TYPE_IP_V6;
    repeatedAddress.type = COMM_ADDR_TYPE_IP_V6;
    repeatedAddress.addr6.s6_addr[0] = 1U;
    repeatedAddress.addr6.s6_addr[8] = 1U;

    EXPECT_NE(std::hash<CommAddr>{}(zeroAddress), std::hash<CommAddr>{}(repeatedAddress));
}
