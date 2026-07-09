#include "gtest/gtest.h"
#include "gmock/gmock.h"
#include "stub/mock_acl_rt.h"
#include "stub/mock_c_sec.h"
#include "stub/mock_metadef.h"

using ::testing::_;
using ::testing::Return;

class UtNewTest : public ::testing::Test {
protected:
    MockAclRt mockAclRt;
    MockCSec mockCSec;
    MockMetadef mockMetadef;

    void SetUp() override {
        g_mockAclRt = &mockAclRt;
        g_mockCSec = &mockCSec;
        g_mockMetadef = &mockMetadef;

        ON_CALL(mockAclRt, aclrtSetDevice(_)).WillByDefault(Return(ACL_SUCCESS));
        ON_CALL(mockAclRt, aclrtMalloc(_, _, _)).WillByDefault(Return(ACL_SUCCESS));
        ON_CALL(mockAclRt, aclrtFree(_)).WillByDefault(Return(ACL_SUCCESS));
        ON_CALL(mockAclRt, aclrtCreateStream(_)).WillByDefault(Return(ACL_SUCCESS));
        ON_CALL(mockAclRt, aclrtDestroyStream(_)).WillByDefault(Return(ACL_SUCCESS));
        ON_CALL(mockAclRt, aclrtSynchronizeStream(_)).WillByDefault(Return(ACL_SUCCESS));
        ON_CALL(mockAclRt, aclrtCreateContext(_, _)).WillByDefault(Return(ACL_SUCCESS));
        ON_CALL(mockAclRt, aclrtDestroyContext(_)).WillByDefault(Return(ACL_SUCCESS));
        ON_CALL(mockAclRt, aclrtGetDevice(_)).WillByDefault(Return(ACL_SUCCESS));
        ON_CALL(mockAclRt, aclrtGetDeviceCount(_)).WillByDefault(Return(ACL_SUCCESS));
        ON_CALL(mockAclRt, aclrtMemcpy(_, _, _, _, _)).WillByDefault(Return(ACL_SUCCESS));
    }

    void TearDown() override {
        g_mockAclRt = nullptr;
        g_mockCSec = nullptr;
        g_mockMetadef = nullptr;
    }
};

TEST_F(UtNewTest, AclRtSetDeviceSuccess)
{
    EXPECT_CALL(mockAclRt, aclrtSetDevice(0)).WillOnce(Return(ACL_SUCCESS));
    EXPECT_EQ(aclrtSetDevice(0), ACL_SUCCESS);
}

TEST_F(UtNewTest, AclRtSetDeviceFail)
{
    EXPECT_CALL(mockAclRt, aclrtSetDevice(1)).WillOnce(Return(ACL_ERROR_RT_PARAM_INVALID));
    EXPECT_EQ(aclrtSetDevice(1), ACL_ERROR_RT_PARAM_INVALID);
}

TEST_F(UtNewTest, AclRtMallocSuccess)
{
    void *ptr = nullptr;
    EXPECT_CALL(mockAclRt, aclrtMalloc(&ptr, 1024, ACL_MEM_MALLOC_HUGE_FIRST))
        .WillOnce(Return(ACL_SUCCESS));
    EXPECT_EQ(aclrtMalloc(&ptr, 1024, ACL_MEM_MALLOC_HUGE_FIRST), ACL_SUCCESS);
}

TEST_F(UtNewTest, AclRtNullMockReturnsSuccess)
{
    g_mockAclRt = nullptr;
    EXPECT_EQ(aclrtSetDevice(0), ACL_SUCCESS);
    EXPECT_EQ(aclrtCreateStream(nullptr), ACL_SUCCESS);
    EXPECT_EQ(aclrtFree(nullptr), ACL_SUCCESS);
}

TEST_F(UtNewTest, CSecMemcpySuccess)
{
    char buf[32] = {0};
    char src[] = "hello";
    ON_CALL(mockCSec, memcpy_s(_, _, _, _)).WillByDefault(Return(0));
    EXPECT_CALL(mockCSec, memcpy_s(_, _, _, _)).WillOnce(Return(0));
    EXPECT_EQ(memcpy_s(buf, sizeof(buf), src, strlen(src) + 1), 0);
}

TEST_F(UtNewTest, CSecNullMockFallback)
{
    g_mockCSec = nullptr;
    char buf[32] = {0};
    char src[] = "hello";
    EXPECT_EQ(memcpy_s(buf, sizeof(buf), src, strlen(src) + 1), 0);
    EXPECT_STREQ(buf, "hello");
}
