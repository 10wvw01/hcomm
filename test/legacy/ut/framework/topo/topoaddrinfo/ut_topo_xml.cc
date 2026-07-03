/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 */

#include "gtest/gtest.h"
#include <mockcpp/mockcpp.hpp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "hal.h"
#include "securec.h"

extern "C" {
    int TestWrapper_ParseXml(void *info);
    unsigned int TestWrapper_BuildNpuBdfTable(char bdfs[64][64]);
    int TestWrapper_RoundRobinMatch(unsigned int, const void*, char*, size_t);
    int TestWrapper_HcaToIp(const char*, char*, size_t);
    void TestWrapper_BuildSimpleXmlInfo(void*, unsigned int, unsigned int);
    unsigned int TestWrapper_GetGroupCount(const void*);
    unsigned int TestWrapper_GetNicCount(const void*);
    const char* TestWrapper_GetNicName(const void*, unsigned int);
    unsigned int TestWrapper_GetGroupNpuCnt(const void*, unsigned int);
    unsigned int TestWrapper_GetGroupNicCnt(const void*, unsigned int);
}
extern "C" int GetRoceIpFromXml(int, char*, size_t);

static struct dcmi_pcie_info_all g_pi[MAX_NPU_COUNT];
static unsigned int g_pc = 0;
extern "C" int mock_pi(int phyId, struct dcmi_pcie_info_all *info) {
    if (phyId >= 0 && (unsigned int)phyId < g_pc) { *info = g_pi[phyId]; return 0; }
    return -1;
}

class TopoXmlTest : public testing::Test {
protected:
    void SetUp() override { remove("/tmp/ut_virtualTopology.xml"); g_pc = 0; memset_s(g_pi, sizeof(g_pi), 0, sizeof(g_pi)); }
    void TearDown() override { remove("/tmp/ut_virtualTopology.xml"); GlobalMockObject::verify(); }
    void W(const char *c) { FILE *fp = fopen("/tmp/ut_virtualTopology.xml", "w"); ASSERT_NE(fp, nullptr); fputs(c, fp); fclose(fp); }
    void S(unsigned int npu, unsigned int pcie) {
        if (npu > 0) MOCKER(hal_get_npu_count).stubs().will(returnValue(npu));
        g_pc = pcie;
        if (pcie > 0) MOCKER(hal_get_device_pcie_info).stubs().with(mockcpp::any(), mockcpp::any()).will(mockcpp::invoke(mock_pi));
    }
};

/* ══════════════════════════════════════════════════════════════
 *  一、XML 解析
 *
 *  解析器行为：
 *    - 多标签同行：内层 while(*t){ t=tagEnd+1; } 逐个处理
 *    - 建组：仅顶层 PCI/UB（父不是 PCI/UB）创建分组
 *    - 嵌套的 PCI/UB（父也是 PCI/UB）不单独建组，其内 NIC/NPU 归入上层组
 * ══════════════════════════════════════════════════════════════ */

/* 1.1 PCIE 基本：1 Bridge + 1 NIC + 2 NPU */
TEST_F(TopoXmlTest, Parse_PCIE_Basic) {
    g_pi[0].domain=0; g_pi[0].bdf_busid=3; g_pi[0].bdf_deviceid=0; g_pi[0].bdf_funcid=0;
    g_pi[1].domain=0; g_pi[1].bdf_busid=4; g_pi[1].bdf_deviceid=0; g_pi[1].bdf_funcid=0;
    S(2,2);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n<pci busid=\"0000:04:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[16384]; memset_s(buf,sizeof(buf),0,sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 1u);
    EXPECT_STREQ(TestWrapper_GetNicName(buf,0), "hrn5_0");
}

/* 1.2 UB 基本：2 组，NIC/NPU 同层 */
TEST_F(TopoXmlTest, Parse_UB_Basic) {
    S(4,0);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<ub>\n<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n<npu chipphyid=\"0\"/>\n<npu chipphyid=\"1\"/>\n</ub>\n"
      "<ub>\n<nic>\n<net name=\"hrn5_1\"/>\n</nic>\n<npu chipphyid=\"2\"/>\n<npu chipphyid=\"3\"/>\n</ub>\n"
      "</cpu>\n</system>\n");
    char buf[16384]; memset_s(buf,sizeof(buf),0,sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 2u);
    unsigned int nicGroups = 0;
    for (unsigned i = 0; i < TestWrapper_GetGroupCount(buf); i++) {
        if (TestWrapper_GetGroupNicCnt(buf, i) > 0) {
            EXPECT_GT(TestWrapper_GetGroupNpuCnt(buf, i), 0u);
            nicGroups++;
        }
    }
    EXPECT_EQ(nicGroups, 2u);
}

/* 1.3 多 Bridge 真实拓扑：2 CPU × 2 Bridge = 4 组，每组 1 NIC + 4 NPU */
TEST_F(TopoXmlTest, Parse_MultiBridge_4Group) {
    S(16,16);
    unsigned int bus[] = {3,4,5,6, 0xc,0xd,0xe,0xf, 0x14,0x15,0x16,0x17, 0x1e,0x1f,0x20,0x21};
    for (int i=0;i<16;i++) { g_pi[i].domain=0; g_pi[i].bdf_busid=bus[i]; }
    W("<system version=\"1\">\n"
      "<cpu numaid=\"0\">\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "  <pci busid=\"0000:02:00.0\">\n    <nic>\n      <net name=\"xscale_3\"/>\n    </nic>\n  </pci>\n"
      "  <pci busid=\"0000:03:00.0\"/>\n  <pci busid=\"0000:04:00.0\"/>\n"
      "  <pci busid=\"0000:05:00.0\"/>\n  <pci busid=\"0000:06:00.0\"/>\n"
      "</pci>\n"
      "<pci busid=\"0000:10:00.0\">\n"
      "  <pci busid=\"0000:11:00.0\">\n    <nic>\n      <net name=\"xscale_4\"/>\n    </nic>\n  </pci>\n"
      "  <pci busid=\"0000:0c:00.0\"/>\n  <pci busid=\"0000:0d:00.0\"/>\n"
      "  <pci busid=\"0000:0e:00.0\"/>\n  <pci busid=\"0000:0f:00.0\"/>\n"
      "</pci>\n</cpu>\n"
      "<cpu numaid=\"1\">\n"
      "<pci busid=\"0000:20:00.0\">\n"
      "  <pci busid=\"0000:21:00.0\">\n    <nic>\n      <net name=\"xscale_1\"/>\n    </nic>\n  </pci>\n"
      "  <pci busid=\"0000:14:00.0\"/>\n  <pci busid=\"0000:15:00.0\"/>\n"
      "  <pci busid=\"0000:16:00.0\"/>\n  <pci busid=\"0000:17:00.0\"/>\n"
      "</pci>\n"
      "<pci busid=\"0000:30:00.0\">\n"
      "  <pci busid=\"0000:31:00.0\">\n    <nic>\n      <net name=\"xscale_2\"/>\n    </nic>\n  </pci>\n"
      "  <pci busid=\"0000:1e:00.0\"/>\n  <pci busid=\"0000:1f:00.0\"/>\n"
      "  <pci busid=\"0000:20:00.0\"/>\n  <pci busid=\"0000:21:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768]; memset_s(buf,sizeof(buf),0,sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetGroupCount(buf), 4u);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 4u);
    /* 每组验证：1 NIC + 4 NPU */
    for (unsigned g = 0; g < TestWrapper_GetGroupCount(buf); g++) {
        EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, g), 4u);
        EXPECT_EQ(TestWrapper_GetGroupNicCnt(buf, g), 1u);
    }
}

/* ─── 异常场景 ─── */

TEST_F(TopoXmlTest, Parse_NoNic) {
    g_pi[0].domain=0; g_pi[0].bdf_busid=3; g_pi[0].bdf_deviceid=0; g_pi[0].bdf_funcid=0;
    g_pi[1].domain=0; g_pi[1].bdf_busid=4; g_pi[1].bdf_deviceid=0; g_pi[1].bdf_funcid=0;
    S(2,2);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n<pci busid=\"0000:01:00.0\">\n<pci busid=\"0000:02:00.0\"/>\n<pci busid=\"0000:03:00.0\"/>\n</pci>\n</cpu>\n</system>\n");
    char buf[16384]; memset_s(buf,sizeof(buf),0,sizeof(buf));
    EXPECT_EQ(TestWrapper_ParseXml(buf), -1);
}
TEST_F(TopoXmlTest, Parse_FileNotFound) {
    char buf[16384]; memset_s(buf,sizeof(buf),0,sizeof(buf));
    EXPECT_EQ(TestWrapper_ParseXml(buf), -1);
}
TEST_F(TopoXmlTest, Parse_EmptyFile) {
    W(""); char buf[16384]; memset_s(buf,sizeof(buf),0,sizeof(buf));
    EXPECT_EQ(TestWrapper_ParseXml(buf), -1);
}
TEST_F(TopoXmlTest, Parse_WithComments) {
    g_pi[0].domain=0; g_pi[0].bdf_busid=3; g_pi[0].bdf_deviceid=0; g_pi[0].bdf_funcid=0;
    g_pi[1].domain=0; g_pi[1].bdf_busid=4; g_pi[1].bdf_deviceid=0; g_pi[1].bdf_funcid=0;
    S(2,2);
    W("<!-- comment -->\n<system version=\"1.0\">\n<cpu numaid=\"0\">\n<pci busid=\"0000:01:00.0\">\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n<pci busid=\"0000:04:00.0\"/>\n</pci>\n</cpu>\n</system>\n");
    char buf[16384]; memset_s(buf,sizeof(buf),0,sizeof(buf));
    EXPECT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 1u);
}

/* ══════════════════════════════════════════════════════════════
 *  二、BDF 匹配
 * ══════════════════════════════════════════════════════════════ */

TEST_F(TopoXmlTest, BdfTable_Normal) {
    for (unsigned i=0;i<8;i++) { g_pi[i].domain=0; g_pi[i].bdf_busid=3+i; g_pi[i].bdf_deviceid=0; g_pi[i].bdf_funcid=0; }
    S(8,8);
    char b[64][64]; memset_s(b,sizeof(b),0,sizeof(b));
    EXPECT_EQ(TestWrapper_BuildNpuBdfTable(b), 8u);
    EXPECT_STREQ(b[0], "0000:03:00.0"); EXPECT_STREQ(b[7], "0000:0a:00.0");
}
TEST_F(TopoXmlTest, BdfTable_PartialFail) {
    g_pi[0].domain=0; g_pi[0].bdf_busid=3; g_pi[0].bdf_deviceid=0; g_pi[0].bdf_funcid=0;
    g_pi[1].domain=0; g_pi[1].bdf_busid=4; g_pi[1].bdf_deviceid=0; g_pi[1].bdf_funcid=0;
    S(4,2);
    char b[64][64]; memset_s(b,sizeof(b),0,sizeof(b));
    EXPECT_EQ(TestWrapper_BuildNpuBdfTable(b), 2u);
    EXPECT_EQ(b[2][0], '\0');
}
TEST_F(TopoXmlTest, BdfTable_NoNpu) {
    MOCKER(hal_get_npu_count).stubs().will(returnValue(0u));
    char b[64][64]; memset_s(b,sizeof(b),0,sizeof(b));
    EXPECT_EQ(TestWrapper_BuildNpuBdfTable(b), 0u);
}

/* ══════════════════════════════════════════════════════════════
 *  三、轮询匹配
 * ══════════════════════════════════════════════════════════════ */

TEST_F(TopoXmlTest, RoundRobin_1to1) {
    MOCKER(hal_get_npu_count).stubs().will(returnValue(4u));
    char *buf = new char[16384]; TestWrapper_BuildSimpleXmlInfo(buf,4,4);
    char h[64]={0};
    EXPECT_EQ(TestWrapper_RoundRobinMatch(0,buf,h,64), 0); EXPECT_STREQ(h,"hrn5_0");
    EXPECT_EQ(TestWrapper_RoundRobinMatch(3,buf,h,64), 0); EXPECT_STREQ(h,"hrn5_3");
    delete[] buf;
}
TEST_F(TopoXmlTest, RoundRobin_ManyToFew) {
    MOCKER(hal_get_npu_count).stubs().will(returnValue(4u));
    char *buf = new char[16384]; TestWrapper_BuildSimpleXmlInfo(buf,2,4);
    char h[64]={0};
    EXPECT_EQ(TestWrapper_RoundRobinMatch(0,buf,h,64), 0); EXPECT_STREQ(h,"hrn5_0");
    EXPECT_EQ(TestWrapper_RoundRobinMatch(1,buf,h,64), 0); EXPECT_STREQ(h,"hrn5_1");
    EXPECT_EQ(TestWrapper_RoundRobinMatch(2,buf,h,64), 0); EXPECT_STREQ(h,"hrn5_0");
    EXPECT_EQ(TestWrapper_RoundRobinMatch(3,buf,h,64), 0); EXPECT_STREQ(h,"hrn5_1");
    delete[] buf;
}
TEST_F(TopoXmlTest, RoundRobin_Consistency) {
    MOCKER(hal_get_npu_count).stubs().will(returnValue(4u));
    char *buf = new char[16384]; TestWrapper_BuildSimpleXmlInfo(buf,2,4);
    char h[4][64];
    for (int i=0;i<4;i++) EXPECT_EQ(TestWrapper_RoundRobinMatch((unsigned)i,buf,h[i],64), 0);
    EXPECT_STREQ(h[0],"hrn5_0"); EXPECT_STREQ(h[1],"hrn5_1");
    EXPECT_STREQ(h[2],"hrn5_0"); EXPECT_STREQ(h[3],"hrn5_1");
    delete[] buf;
}
TEST_F(TopoXmlTest, RoundRobin_SingleNpu) {
    MOCKER(hal_get_npu_count).stubs().will(returnValue(1u));
    char *buf = new char[16384]; TestWrapper_BuildSimpleXmlInfo(buf,4,1);
    char h[64]={0};
    EXPECT_EQ(TestWrapper_RoundRobinMatch(0,buf,h,64), 0); EXPECT_STREQ(h,"hrn5_0");
    delete[] buf;
}
TEST_F(TopoXmlTest, RoundRobin_NoNics) {
    MOCKER(hal_get_npu_count).stubs().will(returnValue(2u));
    char buf[16384]; memset_s(buf,sizeof(buf),0,sizeof(buf));
    char h[64]={0}; EXPECT_EQ(TestWrapper_RoundRobinMatch(0,buf,h,64), -1);
}

/* ══════════════════════════════════════════════════════════════
 *  四、HCA→IP
 * ══════════════════════════════════════════════════════════════ */

TEST_F(TopoXmlTest, HcaToIp_NoHca) { char ip[64]={0}; EXPECT_EQ(TestWrapper_HcaToIp("nonexistent",ip,sizeof(ip)), -1); }
TEST_F(TopoXmlTest, HcaToIp_Empty) { char ip[64]={0}; EXPECT_EQ(TestWrapper_HcaToIp("",ip,sizeof(ip)), -1); }

/* ══════════════════════════════════════════════════════════════
 *  五、集成流程
 * ══════════════════════════════════════════════════════════════ */

TEST_F(TopoXmlTest, Integration_XmlNotFound) { char ip[64]={0}; EXPECT_EQ(GetRoceIpFromXml(0,ip,sizeof(ip)), -1); }
TEST_F(TopoXmlTest, Integration_XmlExistNoHca) {
    g_pi[0].domain=0; g_pi[0].bdf_busid=3; g_pi[0].bdf_deviceid=0; g_pi[0].bdf_funcid=0;
    g_pi[1].domain=0; g_pi[1].bdf_busid=4; g_pi[1].bdf_deviceid=0; g_pi[1].bdf_funcid=0;
    S(2,2);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n<pci busid=\"0000:01:00.0\">\n"
      "<pci busid=\"0000:02:00.0\">\n<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n</pci>\n"
      "<pci busid=\"0000:03:00.0\"/>\n<pci busid=\"0000:04:00.0\"/>\n</pci>\n</cpu>\n</system>\n");
    char ip[64]={0}; EXPECT_EQ(GetRoceIpFromXml(0,ip,sizeof(ip)), -1);
}
TEST_F(TopoXmlTest, Integration_NullParams) {
    EXPECT_EQ(GetRoceIpFromXml(0,NULL,0), -1);
    EXPECT_EQ(GetRoceIpFromXml(-1,NULL,0), -1);
}
