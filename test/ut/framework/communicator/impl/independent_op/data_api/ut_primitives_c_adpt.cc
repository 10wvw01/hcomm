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
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>
#include <cstring>

#include "primitives_c_adpt.h"
#include "new/hccl_primitive_local.h"

using namespace hccl;

class UtPrimitivesCAdpt : public testing::Test
{
protected:
    virtual void TearDown() override
    {
        GlobalMockObject::verify();
    }

    HcclResult res{HCCL_E_RESERVED};
};

TEST_F(UtPrimitivesCAdpt, Ut_CommTaskPrepare_When_KeyIsNullAndKeyLenIsZero_Expect_ReturnHCCL_SUCCESS)
{
    MOCKER_CPP(&HcclTaskPrepare).stubs().will(returnValue(HCCL_SUCCESS));
    res = CommTaskPrepare(nullptr, 0);
    EXPECT_EQ(res, HCCL_SUCCESS);
}

TEST_F(UtPrimitivesCAdpt, Ut_CommTaskPrepare_When_KeyIsValid_Expect_ReturnHCCL_SUCCESS)
{
    char keyBuffer[] = "test_key";
    uint32_t keyLen = static_cast<uint32_t>(strlen(keyBuffer));
    MOCKER_CPP(&HcclTaskPrepare).stubs().will(returnValue(HCCL_SUCCESS));
    res = CommTaskPrepare(keyBuffer, keyLen);
    EXPECT_EQ(res, HCCL_SUCCESS);
}

TEST_F(UtPrimitivesCAdpt, Ut_CommTaskPrepare_When_HcclTaskPrepareFailed_Expect_ReturnFailedCode)
{
    char keyBuffer[] = "test_key";
    uint32_t keyLen = static_cast<uint32_t>(strlen(keyBuffer));
    MOCKER_CPP(&HcclTaskPrepare).stubs().will(returnValue(HCCL_E_INTERNAL));
    res = CommTaskPrepare(keyBuffer, keyLen);
    EXPECT_EQ(res, HCCL_E_INTERNAL);
}
