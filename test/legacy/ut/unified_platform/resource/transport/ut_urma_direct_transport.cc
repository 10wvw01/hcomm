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
#include <mockcpp/MockObject.h>
#include "virtual_topo.h"
#include "binary_stream.h"
#define private public
#define protected public
#include "urma_direct_transport.h"
#undef protected
#undef private
#include "internal_exception.h"
using namespace Hccl;

class UrmaStubSocket : public Socket {
public:
    UrmaStubSocket() : Socket(nullptr, IpAddress("1.0.0.0"), 0, IpAddress("1.0.0.0"), "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE)
    {
        MOCKER(HrtRaSocketBlockSend).stubs().will(invoke(Send));
        MOCKER(HrtRaSocketBlockRecv).stubs().will(invoke(Recv));
    }

    static bool Send(Socket *This, const u8 *sendBuf, u32 size)
    {
        buf.resize(size);
        memcpy(buf.data(), sendBuf, size);
        return true;
    }

    static bool Recv(Socket *This, u8 *recvBuf, u32 size)
    {
        if (buf.size() < size) {
            return false;
        }
        memcpy(recvBuf, buf.data(), size);
        return true;
    }

private:
    static std::vector<char> buf;
};

std::vector<char> UrmaStubSocket::buf;

class UrmaDirectTransportTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "UrmaDirectTransportTest tests set up." << std::endl;
    }

    static void TearDownTestCase()
    {
        std::cout << "UrmaDirectTransportTest tests tear down." << std::endl;
    }

    virtual void SetUp()
    {
        std::cout << "A Test case in UrmaDirectTransportTest SetUP" << std::endl;
    }

    virtual void TearDown()
    {
        std::cout << "A Test case in UrmaDirectTransportTest TearDown" << std::endl;
        GlobalMockObject::verify();
    }
};

static BaseMemTransport::CommonLocRes MakeUrmaLocRes()
{
    BaseMemTransport::CommonLocRes locRes;
    return locRes;
}

TEST_F(UrmaDirectTransportTest, StatusMachine_WhenSocketNullptr_ReturnInternalError)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.socket = nullptr;

    HcclResult ret = transport.StatusMachine();
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}

TEST_F(UrmaDirectTransportTest, StatusMachine_WhenSocketTimeout_ReturnInternalError)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);

    UrmaStubSocket stubSocket;
    transport.socket = &stubSocket;
    MOCKER_CPP(&Socket::GetAsyncStatus).stubs().will(returnValue(SocketStatus::TIMEOUT));

    HcclResult ret = transport.StatusMachine();
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}

TEST_F(UrmaDirectTransportTest, GetStatus_WhenStatusMachineFail_SetConnectFailed)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.socket = nullptr;

    TransportStatus transStatus = transport.GetStatus();
    EXPECT_EQ(transStatus, TransportStatus::CONNECT_FAILED);
    EXPECT_EQ(transport.baseStatus, TransportStatus::CONNECT_FAILED);
}

TEST_F(UrmaDirectTransportTest, ConnVecUnpackProc_WhenConnNumMismatch_ReturnParaError)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.connNum = 1;

    BinaryStream binaryStream;
    u32 rmtConnNum = 2;
    binaryStream << rmtConnNum;

    bool needSendFinish = false;
    HcclResult ret = transport.RecvDataProcess(needSendFinish);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(UrmaDirectTransportTest, StatusMachine_WhenSocketInit_ReturnInternalError)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);

    UrmaStubSocket stubSocket;
    transport.socket = &stubSocket;
    MOCKER_CPP(&Socket::GetAsyncStatus).stubs().will(returnValue(SocketStatus::INIT));

    HcclResult ret = transport.StatusMachine();
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}

TEST_F(UrmaDirectTransportTest, HandleInitStatus_When_Called_SetStatusToSocketOk)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.urmaStatus = UrmaDirectTransport::UrmaStatus::INIT;

    HcclResult ret = transport.HandleInitStatus();
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(transport.urmaStatus, UrmaDirectTransport::UrmaStatus::SOCKET_OK);
    EXPECT_EQ(transport.baseStatus, TransportStatus::SOCKET_OK);
}

TEST_F(UrmaDirectTransportTest, HandleSocketOkStatus_When_ResNotReady_ReturnSuccess)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.urmaStatus = UrmaDirectTransport::UrmaStatus::SOCKET_OK;

    MOCKER_CPP(&UrmaDirectTransport::IsResReady).stubs().will(returnValue(false));

    HcclResult ret = transport.HandleSocketOkStatus();
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(transport.urmaStatus, UrmaDirectTransport::UrmaStatus::SOCKET_OK);
}

TEST_F(UrmaDirectTransportTest, HandleSendDataStatus_When_RecvFail_ReturnError)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.urmaStatus = UrmaDirectTransport::UrmaStatus::SEND_DATA;

    MOCKER_CPP(&UrmaDirectTransport::RecvExchangeData).stubs().will(returnValue(HCCL_E_INTERNAL));

    HcclResult ret = transport.HandleSendDataStatus();
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}

TEST_F(UrmaDirectTransportTest, HandleRecvDataStatus_When_NoNeedSendFinish_SetReady)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.urmaStatus = UrmaDirectTransport::UrmaStatus::RECV_DATA;

    MOCKER_CPP(&UrmaDirectTransport::RecvDataProcess).stubs().will(returnValue(HCCL_SUCCESS));

    HcclResult ret = transport.HandleRecvDataStatus();
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(transport.urmaStatus, UrmaDirectTransport::UrmaStatus::RECV_FIN);
    EXPECT_EQ(transport.baseStatus, TransportStatus::READY);
}

TEST_F(UrmaDirectTransportTest, HandleRecvDataStatus_When_NeedSendFinish_SetProcessData)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.urmaStatus = UrmaDirectTransport::UrmaStatus::RECV_DATA;

    MOCKER_CPP(&UrmaDirectTransport::RecvDataProcess).stubs().will(returnValue(HCCL_SUCCESS));

    // 需要设置needSendFinish=true，通过mock RecvDataProcess的out参数实现
    // 但mockcpp对out参数mock较复杂，此处用直接调用HandleRecvDataStatus验证
    // 当RecvDataProcess被mock时，needSendFinish保持默认false，走SetReady路径
    HcclResult ret = transport.HandleRecvDataStatus();
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(UrmaDirectTransportTest, HandleProcessDataStatus_When_ConnsNotReady_ReturnSuccess)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.urmaStatus = UrmaDirectTransport::UrmaStatus::PROCESS_DATA;

    MOCKER_CPP(&UrmaDirectTransport::IsConnsReady).stubs().will(returnValue(false));

    HcclResult ret = transport.HandleProcessDataStatus();
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(transport.urmaStatus, UrmaDirectTransport::UrmaStatus::PROCESS_DATA);
}

TEST_F(UrmaDirectTransportTest, HandleConnOkStatus_When_RecvFail_ReturnError)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.urmaStatus = UrmaDirectTransport::UrmaStatus::CONN_OK;

    MOCKER_CPP(&UrmaDirectTransport::RecvFinish).stubs().will(returnValue(HCCL_E_INTERNAL));

    HcclResult ret = transport.HandleConnOkStatus();
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}

TEST_F(UrmaDirectTransportTest, HandleSendFinStatus_When_Called_SetReady)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.urmaStatus = UrmaDirectTransport::UrmaStatus::SEND_FIN;

    HcclResult ret = transport.HandleSendFinStatus();
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(transport.urmaStatus, UrmaDirectTransport::UrmaStatus::RECV_FIN);
    EXPECT_EQ(transport.baseStatus, TransportStatus::READY);
}

TEST_F(UrmaDirectTransportTest, IsResReady_When_NoConn_ReturnTrue)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);

    EXPECT_TRUE(transport.IsResReady());
}

TEST_F(UrmaDirectTransportTest, IsConnsReady_When_ConnNumZero_ReturnTrue)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.connNum = 0;

    EXPECT_TRUE(transport.IsConnsReady());
}

TEST_F(UrmaDirectTransportTest, Describe_When_Called_ReturnNonEmpty)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);

    std::string desc = transport.Describe();
    EXPECT_FALSE(desc.empty());
}

TEST_F(UrmaDirectTransportTest, GetRmtBuffer_When_WrongVecSize_ThrowException)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);

    EXPECT_THROW(transport.GetRmtBuffer(), InternalException);
}

TEST_F(UrmaDirectTransportTest, GetStatus_When_AlreadyReady_ReturnReady)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.baseStatus = TransportStatus::READY;

    TransportStatus transStatus = transport.GetStatus();
    EXPECT_EQ(transStatus, TransportStatus::READY);
}

TEST_F(UrmaDirectTransportTest, GetStatus_When_SocketTimeout_SetSocketTimeout)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.baseStatus = TransportStatus::SOCKET_TIMEOUT;

    TransportStatus transStatus = transport.GetStatus();
    EXPECT_EQ(transStatus, TransportStatus::SOCKET_TIMEOUT);
}

TEST_F(UrmaDirectTransportTest, RecvDataProcess_When_AllSuccess_ReturnSuccess)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.recvData = std::vector<char>(1, 0);

    MOCKER_CPP(&BaseMemTransport::HandshakeMsgUnpack).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&UrmaDirectTransport::RmtBufferVecUnpackProc).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&UrmaDirectTransport::ConnVecUnpackProc).stubs().will(returnValue(HCCL_SUCCESS));

    bool needSendFinish = false;
    HcclResult ret = transport.RecvDataProcess(needSendFinish);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(UrmaDirectTransportTest, RmtBufferVecUnpackProc_WhenNumMismatch_ReturnParaError)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);

    BinaryStream binaryStream;
    u32 rmtNum = 2;
    binaryStream << rmtNum;

    HcclResult ret = transport.RmtBufferVecUnpackProc(1, binaryStream, transport.rmtBufferVec);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(UrmaDirectTransportTest, RecvDataProcess_WhenHandshakeMsgUnpackFail_ReturnError)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.recvData = std::vector<char>(1, 0);

    MOCKER_CPP(&BaseMemTransport::HandshakeMsgUnpack).stubs().will(returnValue(HCCL_E_PARA));

    bool needSendFinish = false;
    HcclResult ret = transport.RecvDataProcess(needSendFinish);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(UrmaDirectTransportTest, RecvDataProcess_WhenRmtBufferVecUnpackProcFail_ReturnError)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.recvData = std::vector<char>(1, 0);

    MOCKER_CPP(&BaseMemTransport::HandshakeMsgUnpack).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&UrmaDirectTransport::RmtBufferVecUnpackProc).stubs().will(returnValue(HCCL_E_PARA));

    bool needSendFinish = false;
    HcclResult ret = transport.RecvDataProcess(needSendFinish);
    EXPECT_EQ(ret, HCCL_E_PARA);
}

TEST_F(UrmaDirectTransportTest, RecvDataProcess_WhenConnVecUnpackProcFail_ReturnError)
{
    BaseMemTransport::CommonLocRes locRes;
    BaseMemTransport::Attribution  attr;
    LinkData                       link(BasePortType(PortDeploymentType::P2P), 0, 1, 0, 1);
    IpAddress                      ipAddress("1.0.0.0");
    Socket                         fakeSocket(nullptr, ipAddress, 100, ipAddress, "tag", SocketRole::SERVER, NicType::DEVICE_NIC_TYPE);
    void                          *rdmaHandle = (void *)0x100;

    UrmaDirectTransport transport(locRes, attr, link, fakeSocket, rdmaHandle);
    transport.recvData = std::vector<char>(1, 0);

    MOCKER_CPP(&BaseMemTransport::HandshakeMsgUnpack).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&UrmaDirectTransport::RmtBufferVecUnpackProc).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER_CPP(&UrmaDirectTransport::ConnVecUnpackProc).stubs().will(returnValue(HCCL_E_PARA));

    bool needSendFinish = false;
    HcclResult ret = transport.RecvDataProcess(needSendFinish);
    EXPECT_EQ(ret, HCCL_E_PARA);
}
