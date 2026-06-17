/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "gtest/gtest.h"
#include <mockcpp/mokc.h>
#include <mockcpp/mockcpp.hpp>

#include "local_ub_rma_buffer.h"
#include "exchange_ub_buffer_dto.h"
#include "exchange_ipc_buffer_dto.h"
#include "exchange_rdma_buffer_dto.h"
#include "acl/acl_base_rt.h"
#include "binary_stream.h"
#define private public
#define protected public
#include "dev_buffer.h"
#include "rma_buffer.h"
#include "remote_rma_buffer.h"
#include "buffer_type.h"
#undef protected
#undef private

using namespace Hccl;

class RemoteRmaBufferTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "RemoteRmaBuffer tests set up." << std::endl;
    }

    static void TearDownTestCase()
    {
        std::cout << "RemoteRmaBuffer tests tear down." << std::endl;
    }

    virtual void SetUp()
    {
        devBuf = DevBuffer::Create(0x100, 0x100);
        std::cout << "A Test case in RemoteRmaBuffer SetUP." << std::endl;
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        std::cout << "A Test case in RemoteRmaBuffer TearDown." << std::endl;
    }
    std::shared_ptr<DevBuffer> devBuf;
};

TEST_F(RemoteRmaBufferTest, remoterdmarmabuffer_construct_with_dto)
{
    ExchangeRdmaBufferDto dto;
    dto.addr = 0x114;
    dto.size = 0x514;
    dto.rkey = 1919;
    dto.memInfo = "testTag";
    RdmaHandle rdmaHandle = (RdmaHandle)0x1000000;
    RemoteRdmaRmaBuffer buffer(rdmaHandle, dto);
    EXPECT_EQ(dto.addr, buffer.GetAddr());
    EXPECT_EQ(dto.size, buffer.GetSize());
    EXPECT_EQ(dto.rkey, buffer.GetRkey());
    EXPECT_STREQ(dto.memInfo.c_str(), buffer.GetMemInfo().c_str());
};

TEST_F(RemoteRmaBufferTest, remoteubrmabuffer_construct_error)
{
    EXPECT_THROW(RemoteUbRmaBuffer remoteUbRmaBuffer(nullptr), NullPtrException);
};

TEST_F(RemoteRmaBufferTest, remoteubrmabuffer_deserialize_success)
{
    // construct buffer
    BufferType type = BufferType::INPUT;
    void *ptr = nullptr;
    u64 size = 0;
    bool remoteAccess = true;

    std::shared_ptr<DevBuffer> devBuf = DevBuffer::Create(0x100, 0x100);
    Buffer                    *buf    = devBuf.get();

    HcclMemType memType = HcclMemType::HCCL_MEM_TYPE_HOST;
    u32 tokenValue = 1;
    u32 tokenId = 0;
    u64 keySize = 4;
    u8 key[HRT_UB_MEM_KEY_MAX_LEN]{};

    BinaryStream binaryStream;
    binaryStream << buf->GetAddr() << buf->GetSize() << memType << tokenValue << tokenId << keySize << key;
    ExchangeUbBufferDto dto;
    dto.Deserialize(binaryStream);

    RdmaHandle rdmaHandle = (void *)0x1000000;
    RemoteUbRmaBuffer remoteUbRmaBuffer(rdmaHandle, dto);

    UbRmaBufferExchangeData exchangeData;
    exchangeData.addr = buf->GetAddr();
    exchangeData.size = buf->GetSize();
    exchangeData.tokenValue = 1;
    exchangeData.tokenId = 0;
    memcpy_s(exchangeData.key, HRT_UB_MEM_KEY_MAX_LEN, key, HRT_UB_MEM_KEY_MAX_LEN);

    EXPECT_EQ(exchangeData.tokenId, remoteUbRmaBuffer.tokenId);
    EXPECT_EQ(memcmp(remoteUbRmaBuffer.key, exchangeData.key, HRT_UB_MEM_KEY_MAX_LEN), 0);
    EXPECT_EQ(buf->GetAddr(), remoteUbRmaBuffer.addr);
    EXPECT_EQ(buf->GetSize(), remoteUbRmaBuffer.size);
};

TEST_F(RemoteRmaBufferTest, remoterdmarmabuffer_describe_size)
{
    RdmaHandle rdmaHandle = (void *)0x1000000;
    RemoteRdmaRmaBuffer remoteRdmaRmaBuffer(rdmaHandle);

    std::string fakeKeyDesc = "fakeKeyDesc";
    MOCKER(HrtRaGetKeyDescribe).stubs().will(returnValue(fakeKeyDesc));
    remoteRdmaRmaBuffer.Describe();
}

TEST_F(RemoteRmaBufferTest, exchange_ipc_buffer_dto_serialize_deserialize_with_pathMode)
{
    ExchangeIpcBufferDto dto(0x100, 0x200, 0x10, 123, "testMem", 2);
    char testName[RTS_IPC_MEM_NAME_LEN];
    memset(testName, 'A', RTS_IPC_MEM_NAME_LEN);
    (void)memcpy_s(dto.name, RTS_IPC_MEM_NAME_LEN, testName, RTS_IPC_MEM_NAME_LEN);

    BinaryStream stream;
    dto.Serialize(stream);

    ExchangeIpcBufferDto dto2;
    dto2.Deserialize(stream);

    EXPECT_EQ(dto.addr, dto2.addr);
    EXPECT_EQ(dto.size, dto2.size);
    EXPECT_EQ(dto.offset, dto2.offset);
    EXPECT_EQ(dto.pid, dto2.pid);
    EXPECT_EQ(dto.memInfo, dto2.memInfo);
    EXPECT_EQ(dto.pathMode, dto2.pathMode);
    EXPECT_EQ(memcmp(dto.name, dto2.name, RTS_IPC_MEM_NAME_LEN), 0);
}

TEST_F(RemoteRmaBufferTest, exchange_ipc_buffer_dto_describe_with_pathMode)
{
    ExchangeIpcBufferDto dto(0x100, 0x200, 0x10, 123, "testMem", 3);
    std::string desc = dto.Describe();
    EXPECT_TRUE(desc.find("pathMode=3") != std::string::npos);
}

TEST_F(RemoteRmaBufferTest, remote_ipc_rma_buffer_construct_with_dto_same_pid)
{
    ExchangeIpcBufferDto dto(0x1000, 0x200, 0x10, 100, "testMem", 1);
    MOCKER(HrtDeviceGetBareTgid).stubs().will(returnValue(static_cast<s32>(100)));
    MOCKER(HrtMemPrefetchToDevice).stubs().will(returnValue(HCCL_SUCCESS));

    RemoteIpcRmaBuffer buffer(dto);
    EXPECT_EQ(buffer.GetAddr(), 0x1000 + 0x10);
    EXPECT_EQ(buffer.GetSize(), 0x200);
    EXPECT_EQ(buffer.GetPathMode(), 1);

    GlobalMockObject::verify();
}

TEST_F(RemoteRmaBufferTest, remote_ipc_rma_buffer_construct_with_dto_cross_pid_aclrt_success)
{
    ExchangeIpcBufferDto dto(0x1000, 0x200, 0x10, 200, "testMem", 2);
    MOCKER(HrtDeviceGetBareTgid).stubs().will(returnValue(static_cast<s32>(100)));
    MOCKER(aclrtIpcMemSetAttr).stubs().will(returnValue(ACL_SUCCESS));
    MOCKER(HrtIpcOpenMemory).stubs().will(returnValue(reinterpret_cast<void*>(0x5000)));

    RemoteIpcRmaBuffer buffer(dto);
    EXPECT_EQ(buffer.GetAddr(), reinterpret_cast<uintptr_t>(0x5000) + 0x10);
    EXPECT_EQ(buffer.GetSize(), 0x200);
    EXPECT_EQ(buffer.GetPathMode(), 2);

    GlobalMockObject::verify();
}

TEST_F(RemoteRmaBufferTest, remote_ipc_rma_buffer_construct_with_dto_aclrt_not_support)
{
    ExchangeIpcBufferDto dto(0x1000, 0x200, 0x10, 200, "testMem", 0);
    MOCKER(HrtDeviceGetBareTgid).stubs().will(returnValue(static_cast<s32>(100)));
    MOCKER(aclrtIpcMemSetAttr).stubs().will(returnValue(ACL_ERROR_API_NOT_SUPPORT));
    MOCKER(HrtIpcOpenMemory).stubs().will(returnValue(reinterpret_cast<void*>(0x5000)));

    RemoteIpcRmaBuffer buffer(dto);
    EXPECT_EQ(buffer.GetAddr(), reinterpret_cast<uintptr_t>(0x5000) + 0x10);
    EXPECT_EQ(buffer.GetPathMode(), 0);

    GlobalMockObject::verify();
}

TEST_F(RemoteRmaBufferTest, remote_ipc_rma_buffer_construct_with_dto_aclrt_failed)
{
    ExchangeIpcBufferDto dto(0x1000, 0x200, 0x10, 200, "testMem", 1);
    MOCKER(HrtDeviceGetBareTgid).stubs().will(returnValue(static_cast<s32>(100)));
    MOCKER(aclrtIpcMemSetAttr).stubs().will(returnValue(500000));
    RemoteIpcRmaBuffer buffer(dto);
    EXPECT_EQ(buffer.GetAddr(), 0u);
    EXPECT_EQ(buffer.isOpened, false);
    GlobalMockObject::verify();
}
TEST_F(RemoteRmaBufferTest, remote_ipc_rma_buffer_construct_with_tag_aclrt_failed)
{
    ExchangeIpcBufferDto dto(0x1000, 0x200, 0x10, 0, "testMem", 1);
    MOCKER(aclrtIpcMemSetAttr).stubs().will(returnValue(500000));

    RemoteIpcRmaBuffer buffer(dto, "testTag");
    EXPECT_EQ(buffer.GetAddr(), 0u);
    EXPECT_EQ(buffer.isOpened, false);

    GlobalMockObject::verify();
}

TEST_F(RemoteRmaBufferTest, remote_ipc_rma_buffer_describe_with_pathMode)
{
    ExchangeIpcBufferDto dto(0x1000, 0x200, 0x10, 100, "testMem", 2);
    MOCKER(HrtDeviceGetBareTgid).stubs().will(returnValue(static_cast<s32>(100)));
    MOCKER(HrtMemPrefetchToDevice).stubs().will(returnValue(HCCL_SUCCESS));

    RemoteIpcRmaBuffer buffer(dto);
    std::string desc = buffer.Describe();
    EXPECT_TRUE(desc.find("pathMode=2") != std::string::npos);

    GlobalMockObject::verify();
}