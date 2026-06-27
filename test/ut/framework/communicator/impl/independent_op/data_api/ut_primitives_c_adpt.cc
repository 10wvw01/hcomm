/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

/**
 * @file ut_primitives_c_adpt.cc
 * @brief primitives_c_adpt.cc 单元测试文件
 *
 * 本文件与源文件 src/base_comm/primitives/api_c_adpt/primitives_c_adpt.cc 一一对应，
 * 专门覆盖该下沉文件中 CommTaskPrepare 与 CommFence 两个公共 C 适配函数的所有分支，
 * 用于补齐 clean code 重构后新增编译单元的增量代码覆盖率。
 */

#include "gtest/gtest.h"
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>
#include <cstring>
#include <memory>

#define private public
#include "aicpu_ts_thread.h"
#include "aicpu_ts_thread_interface.h"
#include "stream.h"
#undef private

#include "primitives_c_adpt.h"
#include "new/hccl_primitive_local.h"
#include "new/hccl_primitive_remote.h"

using namespace hccl;

/**
 * @class UtPrimitivesCAdpt
 * @brief primitives_c_adpt 接口测试类
 *
 * 该测试类用于验证 CommTaskPrepare 与 CommFence 接口的分支行为。
 * CommTaskPrepare 依赖 HcclTaskPrepare；CommFence 依赖 GetStream 与 HcclRemoteFence。
 * HcclTaskPrepare / HcclRemoteFence 均为普通 extern 函数，可用 mockcpp 桩替代。
 */
class UtPrimitivesCAdpt : public testing::Test
{
protected:
    virtual void SetUp() override
    {
        // 构造一个 device 侧 AicpuTsThread：GetStream() 默认返回 nullptr（stream_ 未 Init）。
        threadOnDevice.devType_ = DevType::DEV_TYPE_950;
        threadOnDevice.pImpl_ = std::make_unique<Hccl::IAicpuTsThread>();
    }

    virtual void TearDown() override
    {
        GlobalMockObject::verify();
    }

    AicpuTsThread threadOnDevice{StreamType::STREAM_TYPE_DEVICE, 0, NotifyLoadType::DEVICE_NOTIFY};
    ThreadHandle thread = reinterpret_cast<ThreadHandle>(&threadOnDevice);
    std::vector<char> uniqueId;
    Hccl::UbTransportLiteImpl transportOnDevice{uniqueId};
    ChannelHandle channel = reinterpret_cast<ChannelHandle>(&transportOnDevice);
    HcclResult res{HCCL_E_RESERVED};
};

/* ============================ CommTaskPrepare ============================ */

/**
 * @test Ut_CommTaskPrepare_When_KeyIsNullAndKeyLenIsZero_Expect_ReturnHCCL_SUCCESS
 * @brief key 为空且 keyLen 为 0 时，走 else 分支（keyStr="temp_key"），返回 HcclTaskPrepare 的结果
 */
TEST_F(UtPrimitivesCAdpt, Ut_CommTaskPrepare_When_KeyIsNullAndKeyLenIsZero_Expect_ReturnHCCL_SUCCESS)
{
    MOCKER_CPP(&HcclTaskPrepare).stubs().will(returnValue(HCCL_SUCCESS));
    res = CommTaskPrepare(nullptr, 0);
    EXPECT_EQ(res, HCCL_SUCCESS);
}

/**
 * @test Ut_CommTaskPrepare_When_KeyIsValid_Expect_ReturnHCCL_SUCCESS
 * @brief key 非空且 keyLen 非零时，走 if 分支用 key 构造 string，返回 HcclTaskPrepare 的结果
 */
TEST_F(UtPrimitivesCAdpt, Ut_CommTaskPrepare_When_KeyIsValid_Expect_ReturnHCCL_SUCCESS)
{
    char keyBuffer[] = "test_key";
    uint32_t keyLen = static_cast<uint32_t>(strlen(keyBuffer));
    MOCKER_CPP(&HcclTaskPrepare).stubs().will(returnValue(HCCL_SUCCESS));
    res = CommTaskPrepare(keyBuffer, keyLen);
    EXPECT_EQ(res, HCCL_SUCCESS);
}

/**
 * @test Ut_CommTaskPrepare_When_HcclTaskPrepareFailed_Expect_ReturnFailedCode
 * @brief HcclTaskPrepare 返回失败时，CommTaskPrepare 透传该失败码（覆盖 return 行）
 */
TEST_F(UtPrimitivesCAdpt, Ut_CommTaskPrepare_When_HcclTaskPrepareFailed_Expect_ReturnFailedCode)
{
    char keyBuffer[] = "test_key";
    uint32_t keyLen = static_cast<uint32_t>(strlen(keyBuffer));
    MOCKER_CPP(&HcclTaskPrepare).stubs().will(returnValue(HCCL_E_INTERNAL));
    res = CommTaskPrepare(keyBuffer, keyLen);
    EXPECT_EQ(res, HCCL_E_INTERNAL);
}

/* ============================ CommFence ============================ */

/**
 * @test Ut_CommFence_When_ThreadIsNull_Expect_ReturnHCCL_E_PTR
 * @brief thread 句柄为 0 时，GetStream 返回 nullptr，CHK_PTR_NULL 返回 HCCL_E_PTR
 */
TEST_F(UtPrimitivesCAdpt, Ut_CommFence_When_ThreadIsNull_Expect_ReturnHCCL_E_PTR)
{
    res = CommFence(0, channel);
    EXPECT_EQ(res, HCCL_E_PTR);
}

/**
 * @test Ut_CommFence_When_StreamIsNull_Expect_ReturnHCCL_E_PTR
 * @brief thread 指向真实 AicpuTsThread 但其 GetStream() 返回 nullptr（未 Init），返回 HCCL_E_PTR
 */
TEST_F(UtPrimitivesCAdpt, Ut_CommFence_When_StreamIsNull_Expect_ReturnHCCL_E_PTR)
{
    res = CommFence(thread, channel);
    EXPECT_EQ(res, HCCL_E_PTR);
}

/**
 * @test Ut_CommFence_When_StreamIsValid_Expect_ReturnHCCL_SUCCESS
 * @brief stream 非空时走正常分支，调用 HcclRemoteFence，返回其结果（覆盖 HcclRemoteFence 调用行）
 */
TEST_F(UtPrimitivesCAdpt, Ut_CommFence_When_StreamIsValid_Expect_ReturnHCCL_SUCCESS)
{
    // 注入非空 stream_，使 GetStream() 返回非空，从而进入 HcclRemoteFence 调用路径。
    // Stream(false) 构造依赖的运行时 API 在 UT 环境均有桩实现，构造与析构均安全。
    threadOnDevice.stream_ = std::make_unique<Hccl::Stream>(false);
    MOCKER_CPP(&HcclRemoteFence).stubs().will(returnValue(HCCL_SUCCESS));
    res = CommFence(thread, channel);
    EXPECT_EQ(res, HCCL_SUCCESS);
}
