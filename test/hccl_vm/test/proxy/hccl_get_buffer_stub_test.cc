/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <cstdint>
#include <gtest/gtest.h>

#include "dtype_common.h"
#include "hccl/hccl_res.h"

extern "C" HcclResult hrtGetDeviceType(DevType &devType)
{
    devType = DevType::DEV_TYPE_950;
    return HcclResult::HCCL_SUCCESS;
}

TEST(HcclGetBufferStubTest, NullOutputParametersReturnPointerError)
{
    HcclComm comm = reinterpret_cast<HcclComm>(0x1);
    void *buffer = nullptr;
    uint64_t size = 0;

    EXPECT_EQ(HcclGetHcclBuffer(comm, nullptr, &size), HcclResult::HCCL_E_PTR);
    EXPECT_EQ(HcclGetHcclBuffer(comm, &buffer, nullptr), HcclResult::HCCL_E_PTR);
}

TEST(HcclGetBufferStubTest, NullCommunicatorReturnsPointerError)
{
    void *buffer = nullptr;
    uint64_t size = 0;

    EXPECT_EQ(HcclGetHcclBuffer(nullptr, &buffer, &size), HcclResult::HCCL_E_PTR);
}
