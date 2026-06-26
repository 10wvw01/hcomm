#include "gtest/gtest.h"
#include "mockcpp/mokc.h"
#include <mockcpp/mockcpp.hpp>

#define private public
#define protected public
#include "aicpu/aicpu_ts_ubg_channel.h"
#include "aicpu/aicpu_ts_ub_channel_base.h"
#undef private
#undef protected
using namespace hcomm;

class AicpuTsUbgChannelTest : public testing::Test {
protected:
    static void SetUpTestCase() {}
    static void TearDownTestCase() {}
    void SetUp() override {}
    void TearDown() override { GlobalMockObject::verify(); }
};

TEST_F(AicpuTsUbgChannelTest, Ut_GetChannelKind_Returns_AICPU_TS_UBG) {
    HcommChannelDesc desc{};
    EndpointHandle ep = reinterpret_cast<EndpointHandle>(0x1);
    AicpuTsUbgChannel ch(ep, desc);

    EXPECT_EQ(ch.GetChannelKind(), HcommChannelKind::AICPU_TS_UBG);
}

TEST_F(AicpuTsUbgChannelTest, Ut_Clean_WithoutInit_Returns_SUCCESS) {
    HcommChannelDesc desc{};
    EndpointHandle ep = reinterpret_cast<EndpointHandle>(0x1);
    AicpuTsUbgChannel ch(ep, desc);

    auto ret = ch.Clean();
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(AicpuTsUbgChannelTest, Ut_Resume_MockedBuilds_Returns_SUCCESS) {
    HcommChannelDesc desc{};
    EndpointHandle ep = reinterpret_cast<EndpointHandle>(0x1);
    AicpuTsUbgChannel ch(ep, desc);

    MOCKER_CPP(&AicpuTsUbgChannel::BuildSocket, HcclResult(AicpuTsUbChannelBase::*)())
        .stubs()
        .with(any())
        .will(returnValue(HCCL_SUCCESS));

    MOCKER_CPP(&AicpuTsUbgChannel::BuildConnection, HcclResult(AicpuTsUbChannelBase::*)())
        .stubs()
        .with(any())
        .will(returnValue(HCCL_SUCCESS));

    MOCKER_CPP(&AicpuTsUbgChannel::BuildUbMemTransport, HcclResult(AicpuTsUbChannelBase::*)())
        .stubs()
        .with(any())
        .will(returnValue(HCCL_SUCCESS));

    auto ret = ch.Resume();
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(AicpuTsUbgChannelTest, Ut_StartListen_When_RoleNotServer_Expect_SUCCESS) {
    HcommChannelDesc desc{};
    desc.role = HCOMM_SOCKET_ROLE_CLIENT;
    EndpointHandle ep = reinterpret_cast<EndpointHandle>(0x1);
    AicpuTsUbgChannel ch(ep, desc);

    auto ret = ch.StartListen();
    EXPECT_EQ(ret, HCCL_SUCCESS);
}
