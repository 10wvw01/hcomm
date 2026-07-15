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
#include <mockcpp/mockcpp.hpp>
#define private public
#include "socket.h"
#include "hccp_common.h"
#include "null_ptr_exception.h"
#include "socket_exception.h"
#undef private

#include "batch_connect_context.h"
#include "network_api_exception.h"

using namespace Hccl;
class SocketTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "Socket tests set up." << std::endl;
    }

    static void TearDownTestCase()
    {
        std::cout << "Socket tests tear down." << std::endl;
    }

    virtual void SetUp() {
        socketServer = new Socket(nullptr, localIp, listenPort, remoteIp, tag, SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
        socketClient = new Socket(nullptr, localIp, listenPort, remoteIp, tag, SocketRole::CLIENT, NicType::DEVICE_NIC_TYPE);
        std::cout << "A Test case in Socket SetUP" << std::endl;
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        delete socketServer;
        delete socketClient;
        std::cout << "A Test case in Socket TearDown" << std::endl;
    }
    IpAddress localIp;
    IpAddress remoteIp;
    u32 listenPort = 100;
    std::string tag = "testxxxxx";
    Socket *socketServer;
    Socket *socketClient;
    FdHandle fakeFdHandle = (void *)100;
};

TEST_F(SocketTest, listen_stop_listen_ok)
{
    // Given
    MOCKER(HrtRaSocketListenOneStart).stubs().with(mockcpp::any(), mockcpp::any());
    MOCKER(HrtRaSocketListenOneStop).stubs().with(mockcpp::any());
    // when
    socketServer->Listen();

    socketServer->StopListen();
}

TEST_F(SocketTest, server_connect_ok_then_close)
{
    // Given
    int fakeFdStatus = SOCKET_CONNECTED;
    RaSocketFdHandleParam fakeParam(fakeFdHandle, fakeFdStatus);

    MOCKER(HrtRaBlockGetOneSocket).stubs().with(mockcpp::any(), mockcpp::any()).will(returnValue(fakeParam));
    
    // when
    socketServer->Connect();
    auto status = socketServer->GetStatus();
    // then
    EXPECT_EQ(status, SocketStatus::OK);

    MOCKER(HrtRaSocketCloseOne).stubs().with(mockcpp::any());
    socketServer->Close();
}

TEST_F(SocketTest, server_connect_timeout)
{
    // Given
    int fakeFdStatus = SOCKET_CONNECT_TIMEOUT;
    RaSocketFdHandleParam fakeParam(fakeFdHandle, fakeFdStatus);

    MOCKER(HrtRaBlockGetOneSocket).stubs().with(mockcpp::any(), mockcpp::any()).will(returnValue(fakeParam));

    // when
    socketServer->Connect();

    auto status = socketServer->GetStatus();
    // then
    EXPECT_EQ(status, SocketStatus::TIMEOUT);
}

TEST_F(SocketTest, server_connect_connecting)
{
    // Given
    int fakeFdStatus = SOCKET_CONNECTING;
    RaSocketFdHandleParam fakeParam(fakeFdHandle, fakeFdStatus);

    MOCKER(HrtRaBlockGetOneSocket).stubs().with(mockcpp::any(), mockcpp::any()).will(returnValue(fakeParam));

    // when
    socketServer->Connect();

    auto status = socketServer->GetStatus();
    // then
    EXPECT_EQ(status, SocketStatus::CONNECTING);
}

TEST_F(SocketTest, server_connect_init)
{
    // Given
    int fakeFdStatus = SOCKET_NOT_CONNECTED;
    RaSocketFdHandleParam fakeParam(fakeFdHandle, fakeFdStatus);

    MOCKER(HrtRaBlockGetOneSocket).stubs().with(mockcpp::any(), mockcpp::any()).will(returnValue(fakeParam));

    // when
    socketServer->Connect();

    auto status = socketServer->GetStatus();
    // then
    EXPECT_EQ(status, SocketStatus::INIT);
}

TEST_F(SocketTest, server_connect_ok_then_async_send_recv_close)
{
    // Given
    int fakeFdStatus = SOCKET_CONNECTED;
    RaSocketFdHandleParam fakeParam(fakeFdHandle, fakeFdStatus);

    MOCKER(RaGetOneSocket).stubs()
        .with(mockcpp::any(), mockcpp::any())
        .will(returnValue(fakeParam));
    
    u8 buf[32] = {0};
    RequestHandle fakeReqHandle = 1;
    unsigned long long dataSize = 32;
    MOCKER(HrtRaSocketSendAsync)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), mockcpp::any(), outBound(dataSize))
        .will(returnValue(fakeReqHandle));

    MOCKER(HrtRaSocketRecvAsync)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), mockcpp::any(), outBound(dataSize))
        .will(returnValue(fakeReqHandle));

    // when
    socketServer->Connect();
    auto status = socketServer->GetAsyncStatus();
    // then
    EXPECT_EQ(status, SocketStatus::OK);

    socketServer->SendAsync(buf, dataSize);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::OK);

    socketServer->RecvAsync(buf, dataSize);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::OK);

    MOCKER(HrtRaSocketCloseOne).stubs().with(mockcpp::any());
    socketServer->Close();
}

TEST_F(SocketTest, async_listen_stop_ok)
{
    // Given
    // when
    socketServer->ListenAsync();
    EXPECT_EQ(socketServer->socketStatus, SocketStatus::LISTEN_STARTING);
    EXPECT_EQ(socketClient->GetAsyncStatus(), SocketStatus::OK);

    socketServer->StopListen();
    EXPECT_EQ(socketServer->isListening, false);
}

TEST_F(SocketTest, async_connect_close_ok)
{
    // Given
    int fakeFdStatus = SOCKET_CONNECTED;
    RaSocketFdHandleParam fakeParam(fakeFdHandle, fakeFdStatus);
    MOCKER(HrtRaBlockGetOneSocket).stubs().with(mockcpp::any(), mockcpp::any()).will(returnValue(fakeParam));

    // when
    socketClient->ConnectAsync();
    EXPECT_EQ(socketClient->socketStatus, SocketStatus::CONNECT_STARTING);
    EXPECT_EQ(socketClient->GetAsyncStatus(), SocketStatus::OK);

    socketClient->Close();
    EXPECT_EQ(socketClient->isConnected, false);
}

TEST_F(SocketTest, async_listen_eagain_stop_ok)
{
    // Given
    ReqHandleResult notCompletedResult = ReqHandleResult::NOT_COMPLETED;
    ReqHandleResult sockEAagainResult = ReqHandleResult::SOCK_E_AGAIN;
    ReqHandleResult completedResult = ReqHandleResult::COMPLETED;
    MOCKER(HrtRaGetAsyncReqResult).stubs()
        .will(returnValue(notCompletedResult))
        .then(returnValue(sockEAagainResult))
        .then(returnValue(notCompletedResult))
        .then(returnValue(completedResult));

    // when
    socketServer->ListenAsync();
    EXPECT_EQ(socketServer->socketStatus, SocketStatus::LISTEN_STARTING);
    EXPECT_EQ(socketClient->GetAsyncStatus(), SocketStatus::OK);

    socketServer->StopListen();
    EXPECT_EQ(socketServer->isListening, false);
}

TEST_F(SocketTest, async_connect_eagain_close_ok)
{
    // Given
    ReqHandleResult notCompletedResult = ReqHandleResult::NOT_COMPLETED;
    ReqHandleResult sockEAagainResult = ReqHandleResult::SOCK_E_AGAIN;
    ReqHandleResult completedResult = ReqHandleResult::COMPLETED;
    MOCKER(HrtRaGetAsyncReqResult).stubs()
        .will(returnValue(notCompletedResult))
        .then(returnValue(sockEAagainResult))
        .then(returnValue(notCompletedResult))
        .then(returnValue(completedResult));

    int fakeFdStatus = SOCKET_CONNECTED;
    RaSocketFdHandleParam fakeParam(fakeFdHandle, fakeFdStatus);
    MOCKER(HrtRaBlockGetOneSocket).stubs().with(mockcpp::any(), mockcpp::any()).will(returnValue(fakeParam));

    // when
    socketClient->ConnectAsync();
    EXPECT_EQ(socketClient->GetAsyncStatus(), SocketStatus::CONNECT_STARTING);
    EXPECT_EQ(socketClient->GetAsyncStatus(), SocketStatus::CONNECT_STARTING);
    EXPECT_EQ(socketClient->GetAsyncStatus(), SocketStatus::CONNECT_STARTING);
    EXPECT_EQ(socketClient->GetAsyncStatus(), SocketStatus::OK);

    socketClient->Close();
    EXPECT_EQ(socketClient->isConnected, false);
}

TEST_F(SocketTest, async_listen_error)
{
    // Given
    ReqHandleResult invalidParaResult = ReqHandleResult::INVALID_PARA;
    MOCKER(HrtRaGetAsyncReqResult).stubs()
        .will(returnValue(invalidParaResult));

    // when
    socketServer->ListenAsync();
    EXPECT_THROW(socketServer->GetAsyncStatus(), SocketException);
}

TEST_F(SocketTest, async_connect_error)
{
    // Given
    ReqHandleResult invalidParaResult = ReqHandleResult::INVALID_PARA;
    MOCKER(HrtRaGetAsyncReqResult).stubs()
        .will(returnValue(invalidParaResult));

    // when
    socketClient->ConnectAsync();
    EXPECT_THROW(socketClient->GetAsyncStatus(), SocketException);
}

TEST_F(SocketTest, server_connect_async_ok_then_async_send_recv_close)
{
    // Given
    int fakeFdStatus = SOCKET_CONNECTED;
    RaSocketFdHandleParam fakeParam(fakeFdHandle, fakeFdStatus);

    MOCKER(RaGetOneSocket).stubs()
        .with(mockcpp::any(), mockcpp::any())
        .will(returnValue(fakeParam));
    
    u8 buf[32] = {0};
    RequestHandle fakeReqHandle = 1;
    unsigned long long dataSize = 32;
    MOCKER(HrtRaSocketSendAsync)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), mockcpp::any(), outBound(dataSize))
        .will(returnValue(fakeReqHandle));

    MOCKER(HrtRaSocketRecvAsync)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), mockcpp::any(), outBound(dataSize))
        .will(returnValue(fakeReqHandle));

    // when
    socketServer->ConnectAsync();

    // then
    auto status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::OK);

    socketServer->SendAsync(buf, dataSize);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::OK);

    socketServer->RecvAsync(buf, dataSize);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::OK);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::OK);

    MOCKER(HrtRaSocketCloseOne).stubs().with(mockcpp::any());
    socketServer->Close();
}

TEST_F(SocketTest, server_connect_async_ok_then_async_send_recv_egain_close)
{
    int fakeFdStatus = SOCKET_CONNECTED;
    RaSocketFdHandleParam fakeParam(fakeFdHandle, fakeFdStatus);

    MOCKER(RaGetOneSocket).stubs()
        .with(mockcpp::any(), mockcpp::any())
        .will(returnValue(fakeParam));
    
    u8 buf[32] = {0};
    RequestHandle fakeReqHandle = 1;
    unsigned long long dataSize = 32;
    MOCKER(HrtRaSocketSendAsync)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), mockcpp::any(), outBound(dataSize))
        .will(returnValue(fakeReqHandle));

    MOCKER(HrtRaSocketRecvAsync)
        .stubs()
        .with(mockcpp::any(), mockcpp::any(), mockcpp::any(), outBound(dataSize))
        .will(returnValue(fakeReqHandle));

    // when
    socketServer->ConnectAsync();

    // given
    SocketStatus status;
    ReqHandleResult notCompletedResult = ReqHandleResult::NOT_COMPLETED;
    ReqHandleResult sockEAagainResult = ReqHandleResult::SOCK_E_AGAIN;
    ReqHandleResult completedResult = ReqHandleResult::COMPLETED;
    MOCKER(HrtRaGetAsyncReqResult).stubs()
        .will(returnValue(notCompletedResult)) // send wait
        .then(returnValue(sockEAagainResult))  // send retry
        .then(returnValue(completedResult))    // send done
        .then(returnValue(notCompletedResult)) // recv wait
        .then(returnValue(sockEAagainResult))  // recv retry
        .then(returnValue(completedResult));   // recv done

    // then
    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::OK);
 
    // send test
    socketServer->SendAsync(buf, dataSize);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::SENDING);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::SENDING);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::OK);

    // recv test
    socketServer->RecvAsync(buf, dataSize);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::RECVING);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::RECVING);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::OK);

    status = socketServer->GetAsyncStatus();
    EXPECT_EQ(status, SocketStatus::OK);

    MOCKER(HrtRaSocketCloseOne).stubs().with(mockcpp::any());
    socketServer->Close();
}


TEST_F(SocketTest, send_nullptr)
{
    EXPECT_THROW(socketServer->SendAsync(nullptr, 1), SocketException);
}

TEST_F(SocketTest, recv_nullptr)
{
    EXPECT_THROW(socketServer->RecvAsync(nullptr, 1), SocketException);
}

TEST_F(SocketTest, send_size_zero)
{
    u8 fakeBuf[1] = {0};
    EXPECT_THROW(socketServer->SendAsync(fakeBuf, 0), SocketException);
}

TEST_F(SocketTest, recv_size_zero)
{
    u8 fakeBuf[1] = {0};
    EXPECT_THROW(socketServer->RecvAsync(fakeBuf, 0), SocketException);
}

// 强制项②：SetBatchCtx 置 batchCtx_ 且同时置 socketStatus = CONNECT_STARTING
// （defer connect 跳过了原 ConnectAsync 的置位，须补回）
TEST_F(SocketTest, SetBatchCtx_SetsConnectStarting)
{
    RequestHandle fakeHandle = 0x1234;
    auto ctx = std::make_shared<BatchConnectContext>(fakeHandle);

    socketClient->SetBatchCtx(ctx);

    EXPECT_EQ(socketClient->socketStatus, SocketStatus::CONNECT_STARTING);
}

// 强制项①：batch 分支必须置于 reqHandle==0 判断之前。batch Socket 的 reqHandle 恒 0、batchCtx_ 非空；
// 若分支在后则命中 reqHandle==0→true 成死代码。NOT_COMPLETED→返 false，COMPLETED→返 true。
TEST_F(SocketTest, CheckStartRequestResult_BatchBranchBeforeReqHandleZero)
{
    RequestHandle fakeHandle = 0x1234;
    auto ctx = std::make_shared<BatchConnectContext>(fakeHandle);
    socketClient->SetBatchCtx(ctx);
    EXPECT_EQ(socketClient->reqHandle, static_cast<RequestHandle>(0));

    // 用真实 BatchConnectContext + mock HrtRaGetAsyncReqResult 控制 Poll() 返回值
    ReqHandleResult notCompletedResult = ReqHandleResult::NOT_COMPLETED;
    ReqHandleResult completedResult = ReqHandleResult::COMPLETED;
    MOCKER(HrtRaGetAsyncReqResult).stubs()
        .will(returnValue(notCompletedResult))
        .then(returnValue(completedResult));

    EXPECT_FALSE(socketClient->CheckStartRequestResult());
    EXPECT_TRUE(socketClient->CheckStartRequestResult());
}

// 强制项⑦：异常缓存经 BatchConnectContext::Poll() 处理，batch 分支调 Poll() 即可。
// Poll() 捕获 HrtRaGetAsyncReqResult 内部抛出并转抛 SocketException，CheckStartRequestResult 透传。
TEST_F(SocketTest, CheckStartRequestResult_BatchErrorCachedThrows)
{
    RequestHandle fakeHandle = 0x1234;
    auto ctx = std::make_shared<BatchConnectContext>(fakeHandle);
    socketClient->SetBatchCtx(ctx);

    MOCKER(HrtRaGetAsyncReqResult).stubs()
        .will(throws(NetworkApiException("batch connect async error")));

    EXPECT_THROW(socketClient->CheckStartRequestResult(), SocketException);
}

class BatchConnectContextTest : public testing::Test {
protected:
    void TearDown() override { GlobalMockObject::verify(); }
};

// 首次 COMPLETED 即缓存并 free raw handle；第二次直接读缓存，不再调 HrtRaGetAsyncReqResult
TEST_F(BatchConnectContextTest, PollOnceCacheFree)
{
    // MAKE_ENUM 产生的 ReqHandleResult 是类，须先构造对象再传入 returnValue（直接传枚举值 mockcpp 会返回非法值）
    ReqHandleResult completedResult = ReqHandleResult::COMPLETED;
    ReqHandleResult notCompletedResult = ReqHandleResult::NOT_COMPLETED;
    // 第二次 mock 返 NOT_COMPLETED：若误调 mock 则会得到 NOT_COMPLETED，借此证明走缓存
    MOCKER(HrtRaGetAsyncReqResult).stubs()
        .will(returnValue(completedResult))
        .then(returnValue(notCompletedResult));

    RequestHandle fakeHandle = 0x1234;
    BatchConnectContext ctx(fakeHandle);

    EXPECT_EQ(ctx.Poll(), ReqHandleResult::COMPLETED);
    EXPECT_TRUE(ctx.IsPolled());

    // 读缓存：返回 COMPLETED 而非 mock 的 NOT_COMPLETED
    EXPECT_EQ(ctx.Poll(), ReqHandleResult::COMPLETED);
}

// NOT_COMPLETED 保留 raw handle 可继续 poll，IsPolled 保持 false
TEST_F(BatchConnectContextTest, NotCompletedRetainsRaw)
{
    ReqHandleResult notCompletedResult = ReqHandleResult::NOT_COMPLETED;
    MOCKER(HrtRaGetAsyncReqResult).stubs()
        .will(returnValue(notCompletedResult));

    RequestHandle fakeHandle = 0x5678;
    BatchConnectContext ctx(fakeHandle);

    EXPECT_EQ(ctx.Poll(), ReqHandleResult::NOT_COMPLETED);
    EXPECT_FALSE(ctx.IsPolled());

    // raw 保留，可再次 poll，仍为 NOT_COMPLETED
    EXPECT_EQ(ctx.Poll(), ReqHandleResult::NOT_COMPLETED);
    EXPECT_FALSE(ctx.IsPolled());
}

// HrtRaGetAsyncReqResult 内部 MACRO_THROW：Poll 捕获转抛 SocketException 并缓存错误态；
// 第二次读缓存抛一致异常（不再调 mock，否则返 COMPLETED 不会抛）
TEST_F(BatchConnectContextTest, ErrorCached)
{
    ReqHandleResult completedResult = ReqHandleResult::COMPLETED;
    MOCKER(HrtRaGetAsyncReqResult).stubs()
        .will(throws(NetworkApiException("batch connect async error")))
        .then(returnValue(completedResult));

    RequestHandle fakeHandle = 0x9abc;
    BatchConnectContext ctx(fakeHandle);

    EXPECT_THROW(ctx.Poll(), SocketException);
    EXPECT_TRUE(ctx.IsPolled());

    EXPECT_THROW(ctx.Poll(), SocketException);
}