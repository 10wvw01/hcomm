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
#include <mockcpp/mockcpp.hpp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "hal.h"
#include "securec.h"

extern "C" {
int TestWrapper_ParseXml(void *info);
unsigned int TestWrapper_BuildNpuBdfTable(char bdfs[64][64]);
int TestWrapper_RoundRobinMatch(unsigned int, const void *, char *, size_t);
int TestWrapper_HcaToIp(const char *, char *, size_t);
void TestWrapper_BuildSimpleXmlInfo(void *, unsigned int, unsigned int);
unsigned int TestWrapper_GetGroupCount(const void *);
unsigned int TestWrapper_GetNicCount(const void *);
const char *TestWrapper_GetNicName(const void *, unsigned int);
unsigned int TestWrapper_GetGroupNpuCnt(const void *, unsigned int);
unsigned int TestWrapper_GetGroupNicCnt(const void *, unsigned int);
}
extern "C" int GetRoceIpFromXml(int, char *, size_t);

/* ──────── Mock HAL ──────── */
static struct dcmi_pcie_info_all g_pi[MAX_NPU_COUNT];
static unsigned int g_pc = 0;
extern "C" int mock_pi(int phyId, struct dcmi_pcie_info_all *info)
{
    if (phyId >= 0 && (unsigned int)phyId < g_pc) {
        *info = g_pi[phyId];
        return 0;
    }
    return -1;
}

class NpuNicAffinityTest : public testing::Test {
protected:
    void SetUp() override
    {
        remove("/tmp/ut_virtualTopology.xml");
        g_pc = 0;
        memset_s(g_pi, sizeof(g_pi), 0, sizeof(g_pi));
    }
    void TearDown() override
    {
        remove("/tmp/ut_virtualTopology.xml");
        GlobalMockObject::verify();
    }
    void W(const char *c)
    {
        FILE *fp = fopen("/tmp/ut_virtualTopology.xml", "w");
        ASSERT_NE(fp, nullptr);
        fputs(c, fp);
        fclose(fp);
    }
    void S(unsigned int npu, unsigned int pcie)
    {
        if (npu > 0) {
            MOCKER(hal_get_npu_count).stubs().will(returnValue(npu));
        }
        g_pc = pcie;
        if (pcie > 0) {
            MOCKER(hal_get_device_pcie_info)
                .stubs()
                .with(mockcpp::any(), mockcpp::any())
                .will(mockcpp::invoke(mock_pi));
        }
    }
};

/* ══════════════════════════════════════════════════════════════
 *  PCIE 格式
 * ══════════════════════════════════════════════════════════════ */

TEST_F(NpuNicAffinityTest, PCIE_1Bridge_1Nic_2Npu)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    g_pi[1].domain = 0;
    g_pi[1].bdf_busid = 4;
    g_pi[1].bdf_deviceid = 0;
    g_pi[1].bdf_funcid = 0;
    S(2, 2);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n<pci busid=\"0000:04:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetGroupCount(buf), 1u);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 1u);
    EXPECT_STREQ(TestWrapper_GetNicName(buf, 0), "hrn5_0");
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 2u);
    EXPECT_EQ(TestWrapper_GetGroupNicCnt(buf, 0), 1u);
}

TEST_F(NpuNicAffinityTest, PCIE_MultiBridge_4Group)
{
    S(16, 16);
    unsigned int bus[] = {3, 4, 5, 6, 0xc, 0xd, 0xe, 0xf, 0x14, 0x15, 0x16, 0x17, 0x1e, 0x1f, 0x20, 0x21};
    for (int i = 0; i < 16; i++) {
        g_pi[i].domain = 0;
        g_pi[i].bdf_busid = bus[i];
    }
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
    char buf[65536];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetGroupCount(buf), 4u);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 4u);
}

/* NPU 以非自闭合 <pci busid="..."></pci> 形式出现 */
TEST_F(NpuNicAffinityTest, PCIE_NpuNonSelfClose)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    g_pi[1].domain = 0;
    g_pi[1].bdf_busid = 4;
    g_pi[1].bdf_deviceid = 0;
    g_pi[1].bdf_funcid = 0;
    S(2, 2);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\">\n</pci>\n" /* 非自闭合 NPU */
      "<pci busid=\"0000:04:00.0\">\n</pci>\n" /* 非自闭合 NPU */
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetGroupCount(buf), 1u);
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 2u);
    EXPECT_EQ(TestWrapper_GetGroupNicCnt(buf, 0), 1u);
}

/* PCIE 多层嵌套：只顶层 Bridge 建组 */
TEST_F(NpuNicAffinityTest, PCIE_NestedDepth)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 4;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    S(1, 1);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid=\"0000:00:00.0\">\n" /* Root Port → 不单独建组（非顶层） */
      "<pci busid=\"0000:01:00.0\">\n" /* Switch */
      "<pci busid=\"0000:02:00.0\">\n" /* Bridge → 应建组 */
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:04:00.0\"/>\n"
      "</pci>\n</pci>\n</pci>\n" /* 关闭三层 */
      "</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetGroupCount(buf), 1u);
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 1u);
    EXPECT_EQ(TestWrapper_GetGroupNicCnt(buf, 0), 1u);
}

/* 空 Bridge（无 NIC）：应该返回 -1 */
TEST_F(NpuNicAffinityTest, PCIE_EmptyBridge)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    S(1, 1);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    EXPECT_EQ(TestWrapper_ParseXml(buf), -1);
}

/* ══════════════════════════════════════════════════════════════
 *  UB 格式
 * ══════════════════════════════════════════════════════════════ */

TEST_F(NpuNicAffinityTest, UB_1Group)
{
    S(2, 0);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<ub>\n<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<npu chipphyid=\"0\"/>\n<npu chipphyid=\"1\"/>\n"
      "</ub>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetGroupCount(buf), 1u);
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 2u);
    EXPECT_EQ(TestWrapper_GetGroupNicCnt(buf, 0), 1u);
}

TEST_F(NpuNicAffinityTest, UB_2Group)
{
    S(4, 0);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<ub>\n<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<npu chipphyid=\"0\"/>\n<npu chipphyid=\"1\"/>\n</ub>\n"
      "<ub>\n<nic>\n<net name=\"hrn5_1\"/>\n</nic>\n"
      "<npu chipphyid=\"2\"/>\n<npu chipphyid=\"3\"/>\n</ub>\n"
      "</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetGroupCount(buf), 2u);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 2u);
}

TEST_F(NpuNicAffinityTest, UB_NpuNonSelfClose)
{
    S(2, 0);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<ub>\n<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<npu chipphyid=\"0\">\n</npu>\n" /* 非自闭合 NPU */
      "<npu chipphyid=\"1\">\n</npu>\n" /* 非自闭合 NPU */
      "</ub>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 2u);
}

/* NIC 在子 ub 内：不应单独建组 */
TEST_F(NpuNicAffinityTest, UB_NicInSubUb)
{
    S(2, 0);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<ub>\n"
      "<ub>\n<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n</ub>\n"
      "<npu chipphyid=\"0\"/>\n<npu chipphyid=\"1\"/>\n"
      "</ub>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    /* 子 ub 不建组，所有 NIC/NPU 归入顶层组 */
    EXPECT_EQ(TestWrapper_GetGroupCount(buf), 1u);
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 2u);
    EXPECT_EQ(TestWrapper_GetGroupNicCnt(buf, 0), 1u);
}

/* ══════════════════════════════════════════════════════════════
 *  异常 / 边界
 * ══════════════════════════════════════════════════════════════ */

TEST_F(NpuNicAffinityTest, Error_FileNotFound)
{
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    EXPECT_EQ(TestWrapper_ParseXml(buf), -1);
}
TEST_F(NpuNicAffinityTest, Error_EmptyFile)
{
    W("");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    EXPECT_EQ(TestWrapper_ParseXml(buf), -1);
}
TEST_F(NpuNicAffinityTest, Error_NoNic)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    g_pi[1].domain = 0;
    g_pi[1].bdf_busid = 4;
    g_pi[1].bdf_deviceid = 0;
    g_pi[1].bdf_funcid = 0;
    S(2, 2);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n<pci busid=\"0000:01:00.0\">\n"
      "<pci busid=\"0000:02:00.0\"/>\n<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    EXPECT_EQ(TestWrapper_ParseXml(buf), -1);
}
TEST_F(NpuNicAffinityTest, Error_WithComments)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    g_pi[1].domain = 0;
    g_pi[1].bdf_busid = 4;
    g_pi[1].bdf_deviceid = 0;
    g_pi[1].bdf_funcid = 0;
    S(2, 2);
    W("<!-- comment -->\n<system version=\"1.0\">\n<cpu numaid=\"0\">\n<pci busid=\"0000:01:00.0\">\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n<pci busid=\"0000:04:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    EXPECT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 1u);
}
/* 多标签同行：<nic><net name="x"/></nic> 在一行 */
TEST_F(NpuNicAffinityTest, Error_MultiTagSameLine)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    g_pi[1].domain = 0;
    g_pi[1].bdf_busid = 4;
    g_pi[1].bdf_deviceid = 0;
    g_pi[1].bdf_funcid = 0;
    S(2, 2);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "<nic><net name=\"hrn5_0\"/></nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n<pci busid=\"0000:04:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 1u);
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 2u);
}

/* ══════════════════════════════════════════════════════════════
 *  异常 XML 格式（解析器鲁棒性）
 * ══════════════════════════════════════════════════════════════ */

/* 多余闭合标签：无对应开标签 */
TEST_F(NpuNicAffinityTest, Malformed_ExtraCloseTag)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    S(1, 1);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "</pci>\n" /* 多余闭合，无对应开标签 */
      "<pci busid=\"0000:01:00.0\">\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 1u);
}

/* 未知标签：解析器应跳过，不影响后续正常标签 */
TEST_F(NpuNicAffinityTest, Malformed_UnknownTag)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    S(1, 1);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "<foo bar=\"x\"/>\n" /* 未知标签 */
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 1u);
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 1u);
}

/* 属性无引号：ExtractAttrs 跳过该属性，不崩溃 */
TEST_F(NpuNicAffinityTest, Malformed_AttrNoQuote)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    S(1, 1);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid=0000:03:00.0>\n" /* busid 无引号，解析器跳过此属性 */
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 1u);
    /* 第一个 pci 的 busid 没解析到，NPU 从第二个 pci（自闭合）匹配 */
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 1u);
}

/* 属性无值：ExtractAttrs 跳过，不崩溃 */
TEST_F(NpuNicAffinityTest, Malformed_AttrNoValue)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    S(1, 1);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid>\n" /* busid 无值 */
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetNicCount(buf), 1u);
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 1u);
}

/* 不完整的标签（缺 >）：strchr 返回 NULL，跳过该行 */
TEST_F(NpuNicAffinityTest, Malformed_IncompleteTag)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    S(1, 1);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "<nic>\n<net name=\"hrn5_0\"\n" /* 缺 >，行被跳过 */
      "</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    /* NIC 所在行被跳过 → nicCount=0 → -1 */
    EXPECT_EQ(TestWrapper_ParseXml(buf), -1);
}

/* 空标签：<> 或 </>，GetTagName 返回空，跳过 */
TEST_F(NpuNicAffinityTest, Malformed_EmptyTag)
{
    S(2, 0);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<>\n" /* 空开标签，跳过 */
      "<ub>\n<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<npu chipphyid=\"0\"/>\n"
      "</ub>\n</>\n" /* 空闭标签，跳过 */
      "</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetGroupCount(buf), 1u);
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 1u);
}

/* 自闭合误写为开闭：<pci></pci> 无属性，不匹配 NPU */
TEST_F(NpuNicAffinityTest, Malformed_SelfCloseAsOpenClose)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    S(1, 1);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci>\n</pci>\n" /* 本应自闭合却写成开闭，无 busid→不匹配 */
      "</pci>\n</cpu>\n</system>\n");
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    EXPECT_EQ(TestWrapper_GetGroupNpuCnt(buf, 0), 0u); /* NPU 没匹配上 */
    EXPECT_EQ(TestWrapper_GetGroupNicCnt(buf, 0), 1u);
}

/* ══════════════════════════════════════════════════════════════
 *  BDF 匹配
 * ══════════════════════════════════════════════════════════════ */

TEST_F(NpuNicAffinityTest, BdfTable_Normal)
{
    for (unsigned i = 0; i < 8; i++) {
        g_pi[i].domain = 0;
        g_pi[i].bdf_busid = 3 + i;
        g_pi[i].bdf_deviceid = 0;
        g_pi[i].bdf_funcid = 0;
    }
    S(8, 8);
    char b[64][64];
    memset_s(b, sizeof(b), 0, sizeof(b));
    EXPECT_EQ(TestWrapper_BuildNpuBdfTable(b), 8u);
    EXPECT_STREQ(b[0], "0000:03:00.0");
    EXPECT_STREQ(b[7], "0000:0a:00.0");
}
TEST_F(NpuNicAffinityTest, BdfTable_PartialFail)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    g_pi[1].domain = 0;
    g_pi[1].bdf_busid = 4;
    g_pi[1].bdf_deviceid = 0;
    g_pi[1].bdf_funcid = 0;
    S(4, 2);
    char b[64][64];
    memset_s(b, sizeof(b), 0, sizeof(b));
    EXPECT_EQ(TestWrapper_BuildNpuBdfTable(b), 2u);
    EXPECT_EQ(b[2][0], '\0');
}
TEST_F(NpuNicAffinityTest, BdfTable_NoNpu)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(0u));
    char b[64][64];
    memset_s(b, sizeof(b), 0, sizeof(b));
    EXPECT_EQ(TestWrapper_BuildNpuBdfTable(b), 0u);
}

/* ══════════════════════════════════════════════════════════════
 *  轮询匹配
 * ══════════════════════════════════════════════════════════════ */

TEST_F(NpuNicAffinityTest, RoundRobin_1to1)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(4u));
    char *buf = new char[16384];
    TestWrapper_BuildSimpleXmlInfo(buf, 4, 4);
    char h[64] = {0};
    EXPECT_EQ(TestWrapper_RoundRobinMatch(0, buf, h, 64), 0);
    EXPECT_STREQ(h, "hrn5_0");
    EXPECT_EQ(TestWrapper_RoundRobinMatch(3, buf, h, 64), 0);
    EXPECT_STREQ(h, "hrn5_3");
    delete[] buf;
}
TEST_F(NpuNicAffinityTest, RoundRobin_ManyToFew)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(4u));
    char *buf = new char[16384];
    TestWrapper_BuildSimpleXmlInfo(buf, 2, 4);
    char h[64] = {0};
    EXPECT_EQ(TestWrapper_RoundRobinMatch(0, buf, h, 64), 0);
    EXPECT_STREQ(h, "hrn5_0");
    EXPECT_EQ(TestWrapper_RoundRobinMatch(1, buf, h, 64), 0);
    EXPECT_STREQ(h, "hrn5_1");
    EXPECT_EQ(TestWrapper_RoundRobinMatch(2, buf, h, 64), 0);
    EXPECT_STREQ(h, "hrn5_0");
    EXPECT_EQ(TestWrapper_RoundRobinMatch(3, buf, h, 64), 0);
    EXPECT_STREQ(h, "hrn5_1");
    delete[] buf;
}
TEST_F(NpuNicAffinityTest, RoundRobin_Consistency)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(4u));
    char *buf = new char[16384];
    TestWrapper_BuildSimpleXmlInfo(buf, 2, 4);
    char h[4][64];
    for (int i = 0; i < 4; i++) {
        EXPECT_EQ(TestWrapper_RoundRobinMatch((unsigned)i, buf, h[i], 64), 0);
    }
    EXPECT_STREQ(h[0], "hrn5_0");
    EXPECT_STREQ(h[1], "hrn5_1");
    EXPECT_STREQ(h[2], "hrn5_0");
    EXPECT_STREQ(h[3], "hrn5_1");
    delete[] buf;
}
TEST_F(NpuNicAffinityTest, RoundRobin_SingleNpu)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(1u));
    char *buf = new char[16384];
    TestWrapper_BuildSimpleXmlInfo(buf, 4, 1);
    char h[64] = {0};
    EXPECT_EQ(TestWrapper_RoundRobinMatch(0, buf, h, 64), 0);
    EXPECT_STREQ(h, "hrn5_0");
    delete[] buf;
}
TEST_F(NpuNicAffinityTest, RoundRobin_NoNics)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(2u));
    char buf[16384];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    char h[64] = {0};
    EXPECT_EQ(TestWrapper_RoundRobinMatch(0, buf, h, 64), -1);
}

/* ══════════════════════════════════════════════════════════════
 *  HCA→IP
 * ══════════════════════════════════════════════════════════════ */

TEST_F(NpuNicAffinityTest, HcaToIp_NoHca)
{
    char ip[64] = {0};
    EXPECT_EQ(TestWrapper_HcaToIp("nonexistent", ip, sizeof(ip)), -1);
}
TEST_F(NpuNicAffinityTest, HcaToIp_Empty)
{
    char ip[64] = {0};
    EXPECT_EQ(TestWrapper_HcaToIp("", ip, sizeof(ip)), -1);
}

/* ══════════════════════════════════════════════════════════════
 *  集成流程
 * ══════════════════════════════════════════════════════════════ */

TEST_F(NpuNicAffinityTest, Integration_XmlNotFound)
{
    char ip[64] = {0};
    EXPECT_EQ(GetRoceIpFromXml(0, ip, sizeof(ip)), -1);
}
/* 集成测试分两步验证：解析+匹配成功，最终失败在 HcaToIp（无硬件） */
TEST_F(NpuNicAffinityTest, Integration_XmlExistNoHca)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    g_pi[1].domain = 0;
    g_pi[1].bdf_busid = 4;
    g_pi[1].bdf_deviceid = 0;
    g_pi[1].bdf_funcid = 0;
    S(2, 2);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n<pci busid=\"0000:01:00.0\">\n"
      "<pci busid=\"0000:02:00.0\">\n<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n</pci>\n"
      "<pci busid=\"0000:03:00.0\"/>\n<pci busid=\"0000:04:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    /* 第1步：验证解析+匹配成功（NPU 和 NIC 在同一组） */
    char buf[32768];
    memset_s(buf, sizeof(buf), 0, sizeof(buf));
    ASSERT_EQ(TestWrapper_ParseXml(buf), 0);
    ASSERT_GT(TestWrapper_GetGroupNpuCnt(buf, 0), 0u);
    ASSERT_GT(TestWrapper_GetGroupNicCnt(buf, 0), 0u);
    /* 第2步：验证 GetRoceIpFromXml 因 HcaToIp 失败（非解析/匹配原因） */
    char ip[64] = {0};
    EXPECT_EQ(GetRoceIpFromXml(0, ip, sizeof(ip)), -1);
}
TEST_F(NpuNicAffinityTest, Integration_NullParams)
{
    EXPECT_EQ(GetRoceIpFromXml(0, NULL, 0), -1);
    EXPECT_EQ(GetRoceIpFromXml(-1, NULL, 0), -1);
}
