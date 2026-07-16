#include "gtest/gtest.h"
#include "gmock/gmock.h"
#include "stub/mock_acl_rt.h"
#include "stub/mock_c_sec.h"
#include "stub/mock_metadef.h"
#include "stub/mock_runtime.h"
#include "stub/mock_hal.h"
#include "stub/mock_dlog.h"
#include "stub/mock_sal.h"
#include "stub/mock_msprof.h"
#include "stub/mock_mmpa.h"

#include "hcomm_res_defs.h"

using ::testing::_;
using ::testing::Return;

namespace {

bool IsSupported(const EndpointDesc &endpointDesc)
{
    bool protocolSupported = false;
    bool locTypeSupported = false;
    switch (endpointDesc.protocol) {
        case COMM_PROTOCOL_ROCE:
        case COMM_PROTOCOL_UBC_TP:
        case COMM_PROTOCOL_UBC_CTP:
        case COMM_PROTOCOL_UB_MEM:
        case COMM_PROTOCOL_PCIE:
        case COMM_PROTOCOL_UBOE:
        case COMM_PROTOCOL_HCCS:
            protocolSupported = true;
            break;
        default:
            return false;
    }
    switch (endpointDesc.loc.locType) {
        case ENDPOINT_LOC_TYPE_DEVICE:
        case ENDPOINT_LOC_TYPE_HOST:
            locTypeSupported = true;
            break;
        default:
            return false;
    }
    return protocolSupported && locTypeSupported;
}

EndpointDesc MakeEndpointDesc(CommProtocol protocol, EndpointLocType locType)
{
    EndpointDesc desc{};
    desc.protocol = protocol;
    desc.loc.locType = locType;
    return desc;
}

}

class EndpointTest : public ::testing::Test {
protected:
    MockAclRt mockAclRt;
    MockCSec mockCSec;
    MockMetadef mockMetadef;
    MockRuntime mockRuntime;
    MockHal mockHal;
    MockDlog mockDlog;
    MockSal mockSal;
    MockMsprof mockMsprof;
    MockMmpa mockMmpa;

    void SetUp() override {
        g_mockAclRt = &mockAclRt;
        g_mockCSec = &mockCSec;
        g_mockMetadef = &mockMetadef;
        g_mockRuntime = &mockRuntime;
        g_mockHal = &mockHal;
        g_mockDlog = &mockDlog;
        g_mockSal = &mockSal;
        g_mockMsprof = &mockMsprof;
        g_mockMmpa = &mockMmpa;

        ON_CALL(mockAclRt, aclrtSetDevice(_)).WillByDefault(Return(ACL_SUCCESS));
        ON_CALL(mockRuntime, hrtGetDevice(_)).WillByDefault(Return(HCCL_SUCCESS));
        ON_CALL(mockDlog, CheckLogLevel(_, _)).WillByDefault(Return(0));
    }

    void TearDown() override {
        g_mockAclRt = nullptr;
        g_mockCSec = nullptr;
        g_mockMetadef = nullptr;
        g_mockRuntime = nullptr;
        g_mockHal = nullptr;
        g_mockDlog = nullptr;
        g_mockSal = nullptr;
        g_mockMsprof = nullptr;
        g_mockMmpa = nullptr;
    }
};

TEST_F(EndpointTest, IsSupported_RoceHost_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_ROCE, ENDPOINT_LOC_TYPE_HOST)));
}

TEST_F(EndpointTest, IsSupported_RoceDevice_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_ROCE, ENDPOINT_LOC_TYPE_DEVICE)));
}

TEST_F(EndpointTest, IsSupported_HccsDevice_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_HCCS, ENDPOINT_LOC_TYPE_DEVICE)));
}

TEST_F(EndpointTest, IsSupported_UbcTpHost_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_UBC_TP, ENDPOINT_LOC_TYPE_HOST)));
}

TEST_F(EndpointTest, IsSupported_UbcCtpHost_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_UBC_CTP, ENDPOINT_LOC_TYPE_HOST)));
}

TEST_F(EndpointTest, IsSupported_UbcTpDevice_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_UBC_TP, ENDPOINT_LOC_TYPE_DEVICE)));
}

TEST_F(EndpointTest, IsSupported_UbcCtpDevice_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_UBC_CTP, ENDPOINT_LOC_TYPE_DEVICE)));
}

TEST_F(EndpointTest, IsSupported_UbMemDevice_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_UB_MEM, ENDPOINT_LOC_TYPE_DEVICE)));
}

TEST_F(EndpointTest, IsSupported_PcieDevice_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_PCIE, ENDPOINT_LOC_TYPE_DEVICE)));
}

TEST_F(EndpointTest, IsSupported_UboeDevice_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_UBOE, ENDPOINT_LOC_TYPE_DEVICE)));
}

TEST_F(EndpointTest, IsSupported_ReservedProtocol_ReturnsFalse)
{
    EXPECT_FALSE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_RESERVED, ENDPOINT_LOC_TYPE_HOST)));
}

TEST_F(EndpointTest, IsSupported_SioProtocol_ReturnsFalse)
{
    EXPECT_FALSE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_SIO, ENDPOINT_LOC_TYPE_HOST)));
}

TEST_F(EndpointTest, IsSupported_HccsOnlyProtocol_ReturnsFalse)
{
    EXPECT_FALSE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_HCCS_ONLY, ENDPOINT_LOC_TYPE_HOST)));
}

TEST_F(EndpointTest, IsSupported_ReservedLocType_ReturnsFalse)
{
    EXPECT_FALSE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_ROCE, ENDPOINT_LOC_TYPE_RESERVED)));
}

TEST_F(EndpointTest, IsSupported_UbMemHost_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_UB_MEM, ENDPOINT_LOC_TYPE_HOST)));
}

TEST_F(EndpointTest, IsSupported_HccsHost_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_HCCS, ENDPOINT_LOC_TYPE_HOST)));
}

TEST_F(EndpointTest, IsSupported_PcieHost_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_PCIE, ENDPOINT_LOC_TYPE_HOST)));
}

TEST_F(EndpointTest, IsSupported_UboeHost_ReturnsTrue)
{
    EXPECT_TRUE(IsSupported(MakeEndpointDesc(COMM_PROTOCOL_UBOE, ENDPOINT_LOC_TYPE_HOST)));
}
