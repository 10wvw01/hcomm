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
#include "hcomm_primitives.h"
#include <sys/mman.h>
#include <unistd.h>

extern HcclResult CommTaskPrepare(char *key, uint32_t keyLen);

TEST(UtCpuCommTaskPrepare, Ut_CommTaskPrepare_When_KeyIsNotNullTerminated_Expect_ReturnHCCL_SUCCESS)
{
    const long pageSize = sysconf(_SC_PAGESIZE);
    ASSERT_GT(pageSize, 0);
    void *region = mmap(nullptr, pageSize * 2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    ASSERT_NE(region, MAP_FAILED);
    ASSERT_EQ(mprotect(static_cast<char *>(region) + pageSize, pageSize, PROT_NONE), 0);

    char *key = static_cast<char *>(region) + pageSize - 3;
    key[0] = 'a';
    key[1] = 'b';
    key[2] = 'c';
    const HcclResult result = CommTaskPrepare(key, 3);

    EXPECT_EQ(result, HCCL_SUCCESS);
    EXPECT_EQ(munmap(region, pageSize * 2), 0);
}
