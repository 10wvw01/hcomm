/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <array>
#include <cstdint>
#include <vector>
#include <gtest/gtest.h>

#include "acl/acl_rt.h"

namespace {
constexpr size_t DEFAULT_ARGS_BUFFER_SIZE = 64 * 1024U;
}

class AclrtKernelArgsStubTest : public testing::Test {
protected:
    void SetUp() override
    {
        uint8_t binaryData = 0;
        binary_ = aclrtCreateBinary(&binaryData, sizeof(binaryData));
        ASSERT_NE(binary_, nullptr);
        ASSERT_EQ(aclrtBinaryLoad(binary_, &binHandle_), ACL_SUCCESS);
        ASSERT_EQ(aclrtBinaryGetFunction(binHandle_, "kernel_args_test", &funcHandle_), ACL_SUCCESS);
        ASSERT_EQ(aclrtKernelArgsInit(funcHandle_, &argsHandle_), ACL_SUCCESS);
    }

    void TearDown() override
    {
        ASSERT_EQ(aclrtDestroyBinary(binary_), ACL_SUCCESS);
    }

    aclrtBinary binary_{nullptr};
    aclrtBinHandle binHandle_{nullptr};
    aclrtFuncHandle funcHandle_{nullptr};
    aclrtArgsHandle argsHandle_{nullptr};
};

TEST_F(AclrtKernelArgsStubTest, AppendRejectsCumulativeBufferOverflow)
{
    std::vector<uint8_t> fullBuffer(DEFAULT_ARGS_BUFFER_SIZE, 0);
    aclrtParamHandle paramHandle = nullptr;
    ASSERT_EQ(aclrtKernelArgsAppend(argsHandle_, fullBuffer.data(), fullBuffer.size(), &paramHandle), ACL_SUCCESS);

    uint8_t extra = 0;
    EXPECT_EQ(aclrtKernelArgsAppend(argsHandle_, &extra, sizeof(extra), &paramHandle), ACL_ERROR_INVALID_PARAM);
}

TEST_F(AclrtKernelArgsStubTest, AppendHonorsUserMemoryCapacity)
{
    std::array<uint8_t, 8> userBuffer{};
    ASSERT_EQ(
        aclrtKernelArgsInitByUserMem(funcHandle_, argsHandle_, userBuffer.data(), userBuffer.size()), ACL_SUCCESS);

    std::array<uint8_t, 9> oversizedParam{};
    aclrtParamHandle paramHandle = nullptr;
    EXPECT_EQ(aclrtKernelArgsAppend(argsHandle_, oversizedParam.data(), oversizedParam.size(), &paramHandle),
        ACL_ERROR_INVALID_PARAM);
}

TEST_F(AclrtKernelArgsStubTest, PlaceholderSizeContributesToUsedBufferLength)
{
    std::array<uint8_t, 24> userBuffer{};
    ASSERT_EQ(
        aclrtKernelArgsInitByUserMem(funcHandle_, argsHandle_, userBuffer.data(), userBuffer.size()), ACL_SUCCESS);

    uint64_t context = 0;
    aclrtParamHandle contextHandle = nullptr;
    ASSERT_EQ(aclrtKernelArgsAppend(argsHandle_, &context, sizeof(context), &contextHandle), ACL_SUCCESS);

    aclrtParamHandle placeholderHandle = nullptr;
    ASSERT_EQ(aclrtKernelArgsAppendPlaceHolder(argsHandle_, &placeholderHandle), ACL_SUCCESS);
    void *placeholderBuffer = nullptr;
    ASSERT_EQ(aclrtKernelArgsGetPlaceHolderBuffer(argsHandle_, placeholderHandle, 16, &placeholderBuffer), ACL_SUCCESS);
    EXPECT_EQ(placeholderBuffer, userBuffer.data() + sizeof(context));

    uint8_t extra = 0;
    EXPECT_EQ(aclrtKernelArgsAppend(argsHandle_, &extra, sizeof(extra), &contextHandle), ACL_ERROR_INVALID_PARAM);
}

TEST_F(AclrtKernelArgsStubTest, PlaceholderRejectsBufferOverflow)
{
    std::array<uint8_t, 8> userBuffer{};
    ASSERT_EQ(
        aclrtKernelArgsInitByUserMem(funcHandle_, argsHandle_, userBuffer.data(), userBuffer.size()), ACL_SUCCESS);

    aclrtParamHandle placeholderHandle = nullptr;
    ASSERT_EQ(aclrtKernelArgsAppendPlaceHolder(argsHandle_, &placeholderHandle), ACL_SUCCESS);
    void *placeholderBuffer = nullptr;
    EXPECT_EQ(
        aclrtKernelArgsGetPlaceHolderBuffer(argsHandle_, placeholderHandle, userBuffer.size() + 1, &placeholderBuffer),
        ACL_ERROR_INVALID_PARAM);
    EXPECT_EQ(placeholderBuffer, nullptr);
}
