/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

/**
 * @file ut_topo_xml.cc
 * @brief topo_xml.c 单元测试 — 覆盖 XML 解析、BDF 匹配、轮询匹配、HCA→IP、集成流程
 *
 * 通过 #include "topo_xml.c" 将源码纳入测试编译单元，
 * 使所有 static 函数在测试中可被直接调用。
 *
 * XML 文件路径通过编译宏 OVERRIDE_XML_PATH 重定向到 /tmp/，
 * 避免依赖 /var/run/ascend-topologyd/ 目录权限。
 */

#include "gtest/gtest.h"
#include <mockcpp/mockcpp.hpp>

/* 测试模式：将 XML 路径重定向到 /tmp/ 以避免权限问题 */
#define XML_PATH "/tmp/ut_virtualTopology.xml"

/* 将源文件纳入测试编译单元，使 static 函数可测 */
extern "C" {
#include "topo_xml.c"
}

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>

/* ───────── 测试辅助 ───────── */

static struct dcmi_pcie_info_all g_mockPcieInfo[MAX_NPU_COUNT];
static unsigned int g_mockPcieCount = 0;
static unsigned int g_mockNpuCount = 0;

extern "C" int mock_get_device_pcie_info(int phyId, struct dcmi_pcie_info_all *info)
{
    if (phyId >= 0 && (unsigned int)phyId < g_mockPcieCount) {
        *info = g_mockPcieInfo[phyId];
        return 0;
    }
    return -1;
}

class TopoXmlTest : public testing::Test {
protected:
    void SetUp() override
    {
        /* 清除之前的测试 XML */
        (void)remove(XML_PATH);
        /* 重置 mock 数据 */
        g_mockNpuCount = 0;
        g_mockPcieCount = 0;
        (void)memset_s(g_mockPcieInfo, sizeof(g_mockPcieInfo), 0, sizeof(g_mockPcieInfo));
    }

    void TearDown() override
    {
        (void)remove(XML_PATH);
        GlobalMockObject::verify();
    }

    /* 写入测试 XML 文件 */
    void WriteXml(const char *content)
    {
        FILE *fp = fopen(XML_PATH, "w");
        ASSERT_NE(fp, nullptr) << "Cannot write test XML file";
        fputs(content, fp);
        fclose(fp);
    }

    /* 设置 BDF mock 表 */
    void SetupBdfTable()
    {
        if (g_mockNpuCount > 0) {
            MOCKER(hal_get_npu_count).stubs().will(returnValue(g_mockNpuCount));
        }
        if (g_mockPcieCount > 0) {
            MOCKER(hal_get_device_pcie_info).stubs()
                .with(mockcpp::any(), mockcpp::any())
                .will(mockcpp::invoke(mock_get_device_pcie_info));
        }
    }

    /* 构造一个简单的 XmlInfo，跳过文件解析直接测试 RoundRobinMatch */
    void BuildSimpleXmlInfo(XmlInfo *info, unsigned int nicCnt, unsigned int npuCnt)
    {
        (void)memset_s(info, sizeof(*info), 0, sizeof(*info));
        for (unsigned int i = 0; i < nicCnt && i < MAX_HCA_COUNT; i++) {
            (void)sprintf_s(info->nicNames[i], MAX_NAME_LEN, "hrn5_%u", i);
        }
        info->nicCount = nicCnt;
        info->groupCount = 1;
        for (unsigned int i = 0; i < npuCnt && i < MAX_NPU_COUNT; i++) {
            info->groups[0].npuIds[i] = i;
        }
        info->groups[0].npuCnt = npuCnt;
        for (unsigned int i = 0; i < nicCnt && i < MAX_HCA_COUNT; i++) {
            info->groups[0].nicIdx[i] = i;
        }
        info->groups[0].nicCnt = nicCnt;
    }
};

/* ══════════════════════════════════════════════════════════════
 *  一、XML 解析用例
 * ══════════════════════════════════════════════════════════════ */

/* 1.1 正常 PCIE 格式 */
TEST_F(TopoXmlTest, XmlParse_PCIE_Basic)
{
    g_mockNpuCount = 2;
    g_mockPcieCount = 2;
    g_mockPcieInfo[0].domain = 0; g_mockPcieInfo[0].bdf_busid = 3;
    g_mockPcieInfo[0].bdf_deviceid = 0; g_mockPcieInfo[0].bdf_funcid = 0;
    g_mockPcieInfo[1].domain = 0; g_mockPcieInfo[1].bdf_busid = 4;
    g_mockPcieInfo[1].bdf_deviceid = 0; g_mockPcieInfo[1].bdf_funcid = 0;

    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:01:00.0\">\n"
        "    <pci busid=\"0000:02:00.0\"><nic><net name=\"hrn5_0\"/></nic></pci>\n"
        "    <pci busid=\"0000:03:00.0\"/>\n"
        "    <pci busid=\"0000:04:00.0\"/>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 1u);
    EXPECT_EQ(info.nicCount, 1u);
    EXPECT_STREQ(info.nicNames[0], "hrn5_0");
    EXPECT_EQ(info.groups[0].npuCnt, 2u);
    EXPECT_EQ(info.groups[0].nicCnt, 1u);
}

/* 1.2 正常 UB 格式 */
TEST_F(TopoXmlTest, XmlParse_UB_Basic)
{
    g_mockNpuCount = 4;
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <ub>\n"
        "    <ub><nic><net name=\"hrn5_0\"/></nic></ub>\n"
        "    <ub><npu chipphyid=\"0\"/></ub>\n"
        "    <ub><npu chipphyid=\"1\"/></ub>\n"
        "  </ub>\n"
        "  <ub>\n"
        "    <ub><nic><net name=\"hrn5_1\"/></nic></ub>\n"
        "    <ub><npu chipphyid=\"2\"/></ub>\n"
        "    <ub><npu chipphyid=\"3\"/></ub>\n"
        "  </ub>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 2u);
    EXPECT_EQ(info.nicCount, 2u);
    EXPECT_STREQ(info.nicNames[0], "hrn5_0");
    EXPECT_STREQ(info.nicNames[1], "hrn5_1");
    EXPECT_EQ(info.groups[0].npuCnt, 2u);   /* 组0: NPU0, NPU1 */
    EXPECT_EQ(info.groups[0].nicCnt, 1u);   /* 组0: hrn5_0 */
    EXPECT_EQ(info.groups[1].npuCnt, 2u);   /* 组1: NPU2, NPU3 */
    EXPECT_EQ(info.groups[1].nicCnt, 1u);   /* 组1: hrn5_1 */
}

/* 1.5 复杂 PCIE 层级拓扑 */
TEST_F(TopoXmlTest, XmlParse_PCIE_ComplexMultiBridge)
{
    g_mockNpuCount = 8;
    g_mockPcieCount = 8;
    unsigned int bus[] = {4, 5, 6, 7, 0xa, 0xb, 0xd, 0xe};
    for (int i = 0; i < 8; i++) {
        g_mockPcieInfo[i].domain = 0;
        g_mockPcieInfo[i].bdf_busid = bus[i];
        g_mockPcieInfo[i].bdf_deviceid = 0;
        g_mockPcieInfo[i].bdf_funcid = 0;
    }
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:00:00.0\">\n"
        "    <pci busid=\"0000:01:00.0\">\n"
        "      <pci busid=\"0000:02:00.0\"><nic><net name=\"hrn5_0\"/></nic></pci>\n"
        "      <pci busid=\"0000:03:00.0\"><nic><net name=\"hrn5_1\"/></nic></pci>\n"
        "      <pci busid=\"0000:04:00.0\"/>\n"
        "      <pci busid=\"0000:05:00.0\"/>\n"
        "    </pci>\n"
        "    <pci busid=\"0000:08:00.0\">\n"
        "      <pci busid=\"0000:09:00.0\"><nic><net name=\"hrn5_2\"/></nic></pci>\n"
        "      <pci busid=\"0000:0a:00.0\"/>\n"
        "      <pci busid=\"0000:0b:00.0\"/>\n"
        "    </pci>\n"
        "    <pci busid=\"0000:0c:00.0\">\n"
        "      <pci busid=\"0000:0d:00.0\"/>\n"
        "      <pci busid=\"0000:0e:00.0\"/>\n"
        "    </pci>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 3u);
    EXPECT_EQ(info.nicCount, 3u);
    /* 桥1: 2 NIC + 4 NPU */
    EXPECT_EQ(info.groups[0].npuCnt, 4u);
    EXPECT_EQ(info.groups[0].nicCnt, 2u);
    /* 桥2: 1 NIC + 2 NPU */
    EXPECT_EQ(info.groups[1].npuCnt, 2u);
    EXPECT_EQ(info.groups[1].nicCnt, 1u);
    /* 桥3: 0 NIC + 2 NPU */
    EXPECT_EQ(info.groups[2].npuCnt, 2u);
    EXPECT_EQ(info.groups[2].nicCnt, 0u);
}

/* 1.7 嵌套 PCIe Switch 层次 */
TEST_F(TopoXmlTest, XmlParse_NestedPcieSwitch)
{
    g_mockNpuCount = 1;
    g_mockPcieCount = 1;
    g_mockPcieInfo[0].domain = 0; g_mockPcieInfo[0].bdf_busid = 4;
    g_mockPcieInfo[0].bdf_deviceid = 0; g_mockPcieInfo[0].bdf_funcid = 0;
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:00:00.0\">\n"
        "    <pci busid=\"0000:01:00.0\">\n"
        "      <pci busid=\"0000:02:00.0\">\n"
        "        <pci busid=\"0000:03:00.0\"><nic><net name=\"hrn5_0\"/></nic></pci>\n"
        "        <pci busid=\"0000:04:00.0\"/>\n"
        "      </pci>\n"
        "    </pci>\n"
        "    <pci busid=\"0000:05:00.0\">\n"
        "      <nic><net name=\"hrn5_1\"/></nic>\n"
        "    </pci>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 2u);
    EXPECT_EQ(info.nicCount, 2u);
    /* 组1: NIC1 无同组 NPU */
    EXPECT_EQ(info.groups[1].npuCnt, 0u);
    EXPECT_EQ(info.groups[1].nicCnt, 1u);
}

/* 1.8 单颗 NPU + 多张 NIC */
TEST_F(TopoXmlTest, XmlParse_SingleNpuMultiNic)
{
    g_mockNpuCount = 1;
    g_mockPcieCount = 1;
    g_mockPcieInfo[0].domain = 0; g_mockPcieInfo[0].bdf_busid = 6;
    g_mockPcieInfo[0].bdf_deviceid = 0; g_mockPcieInfo[0].bdf_funcid = 0;
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:01:00.0\">\n"
        "    <pci busid=\"0000:02:00.0\"><nic><net name=\"hrn5_0\"/></nic></pci>\n"
        "    <pci busid=\"0000:03:00.0\"><nic><net name=\"hrn5_1\"/></nic></pci>\n"
        "    <pci busid=\"0000:04:00.0\"><nic><net name=\"hrn5_2\"/></nic></pci>\n"
        "    <pci busid=\"0000:05:00.0\"><nic><net name=\"hrn5_3\"/></nic></pci>\n"
        "    <pci busid=\"0000:06:00.0\"/>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 1u);
    EXPECT_EQ(info.nicCount, 4u);
    EXPECT_EQ(info.groups[0].npuCnt, 1u);
    EXPECT_EQ(info.groups[0].nicCnt, 4u);
}

/* 1.9 多 CPU NUMA 节点 */
TEST_F(TopoXmlTest, XmlParse_MultiCpuNuma)
{
    g_mockNpuCount = 4;
    g_mockPcieCount = 4;
    unsigned int bus[] = {3, 4, 0x103, 0x104};
    for (int i = 0; i < 4; i++) {
        g_mockPcieInfo[i].domain = (i < 2) ? 0 : 1;
        g_mockPcieInfo[i].bdf_busid = bus[i];
        g_mockPcieInfo[i].bdf_deviceid = 0;
        g_mockPcieInfo[i].bdf_funcid = 0;
    }
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:01:00.0\">\n"
        "    <pci busid=\"0000:02:00.0\"><nic><net name=\"hrn5_0\"/></nic></pci>\n"
        "    <pci busid=\"0000:03:00.0\"/>\n"
        "    <pci busid=\"0000:04:00.0\"/>\n"
        "  </pci>\n"
        "</cpu>\n"
        "<cpu numaid=\"1\">\n"
        "  <pci busid=\"0001:01:00.0\">\n"
        "    <pci busid=\"0001:02:00.0\"><nic><net name=\"hrn5_1\"/></nic></pci>\n"
        "    <pci busid=\"0001:03:00.0\"/>\n"
        "    <pci busid=\"0001:04:00.0\"/>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 2u);
    EXPECT_EQ(info.nicCount, 2u);
}

/* 1.10 Kunpeng 双 Switch 不对称 */
TEST_F(TopoXmlTest, XmlParse_KunpengDualSwitch)
{
    g_mockNpuCount = 6;
    g_mockPcieCount = 6;
    unsigned int bus[] = {6, 7, 8, 9, 0x83, 0x84};
    for (int i = 0; i < 6; i++) {
        g_mockPcieInfo[i].domain = 0;
        g_mockPcieInfo[i].bdf_busid = bus[i];
        g_mockPcieInfo[i].bdf_deviceid = 0;
        g_mockPcieInfo[i].bdf_funcid = 0;
    }
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:00:00.0\">\n"
        "    <pci busid=\"0000:01:00.0\">\n"
        "      <pci busid=\"0000:02:00.0\"><nic><net name=\"hrn5_0\"/></nic></pci>\n"
        "      <pci busid=\"0000:03:00.0\"><nic><net name=\"hrn5_1\"/></nic></pci>\n"
        "      <pci busid=\"0000:04:00.0\"><nic><net name=\"hrn5_2\"/></nic></pci>\n"
        "      <pci busid=\"0000:05:00.0\"><nic><net name=\"hrn5_3\"/></nic></pci>\n"
        "      <pci busid=\"0000:06:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "      <pci busid=\"0000:07:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "      <pci busid=\"0000:08:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "      <pci busid=\"0000:09:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "    </pci>\n"
        "  </pci>\n"
        "  <pci busid=\"0000:00:00.0\">\n"
        "    <pci busid=\"0000:80:00.0\">\n"
        "      <pci busid=\"0000:81:00.0\"><nic><net name=\"hrn5_4\"/></nic></pci>\n"
        "      <pci busid=\"0000:82:00.0\"><nic><net name=\"hrn5_5\"/></nic></pci>\n"
        "      <pci busid=\"0000:83:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "      <pci busid=\"0000:84:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "    </pci>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 2u);
    EXPECT_EQ(info.nicCount, 6u);
    EXPECT_EQ(info.groups[0].npuCnt, 4u);
    EXPECT_EQ(info.groups[0].nicCnt, 4u);
    EXPECT_EQ(info.groups[1].npuCnt, 2u);
    EXPECT_EQ(info.groups[1].nicCnt, 2u);
}

/* 1.11 跨 NUMA 非对称 */
TEST_F(TopoXmlTest, XmlParse_CrossNumaAsymmetric)
{
    g_mockNpuCount = 6;
    g_mockPcieCount = 6;
    unsigned int domain[] = {0, 0, 1, 1, 2, 2};
    unsigned int bus[] = {4, 5, 3, 4, 2, 3};
    for (int i = 0; i < 6; i++) {
        g_mockPcieInfo[i].domain = domain[i];
        g_mockPcieInfo[i].bdf_busid = bus[i];
        g_mockPcieInfo[i].bdf_deviceid = 0;
        g_mockPcieInfo[i].bdf_funcid = 0;
    }
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:01:00.0\">\n"
        "    <pci busid=\"0000:02:00.0\"><nic><net name=\"hrn5_0\"/></nic></pci>\n"
        "    <pci busid=\"0000:03:00.0\"><nic><net name=\"hrn5_1\"/></nic></pci>\n"
        "    <pci busid=\"0000:04:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "    <pci busid=\"0000:05:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "  </pci>\n"
        "</cpu>\n"
        "<cpu numaid=\"1\">\n"
        "  <pci busid=\"0001:01:00.0\">\n"
        "    <pci busid=\"0001:02:00.0\"><nic><net name=\"hrn5_2\"/></nic></pci>\n"
        "    <pci busid=\"0001:03:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "    <pci busid=\"0001:04:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "  </pci>\n"
        "</cpu>\n"
        "<cpu numaid=\"2\">\n"
        "  <pci busid=\"0002:01:00.0\">\n"
        "    <pci busid=\"0002:02:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "    <pci busid=\"0002:03:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 3u);
    /* CPU0: 2 NIC + 2 NPU */
    EXPECT_EQ(info.groups[0].npuCnt, 2u);
    EXPECT_EQ(info.groups[0].nicCnt, 2u);
    /* CPU1: 1 NIC + 2 NPU */
    EXPECT_EQ(info.groups[1].npuCnt, 2u);
    EXPECT_EQ(info.groups[1].nicCnt, 1u);
    /* CPU2: 0 NIC + 2 NPU */
    EXPECT_EQ(info.groups[2].npuCnt, 2u);
    EXPECT_EQ(info.groups[2].nicCnt, 0u);
}

/* 1.12 Atlas 双级交换 + 直连 1825 */
TEST_F(TopoXmlTest, XmlParse_AtlasDualLevelSwitch)
{
    g_mockNpuCount = 5;
    g_mockPcieCount = 5;
    unsigned int bus[] = {5, 6, 8, 9, 0x12};
    for (int i = 0; i < 5; i++) {
        g_mockPcieInfo[i].domain = 0;
        g_mockPcieInfo[i].bdf_busid = bus[i];
        g_mockPcieInfo[i].bdf_deviceid = 0;
        g_mockPcieInfo[i].bdf_funcid = 0;
    }
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:00:00.0\">\n"
        "    <pci busid=\"0000:01:00.0\">\n"
        "      <pci busid=\"0000:02:00.0\">\n"
        "        <pci busid=\"0000:03:00.0\"><nic><net name=\"hrn5_0\"/></nic></pci>\n"
        "        <pci busid=\"0000:04:00.0\"><nic><net name=\"hrn5_1\"/></nic></pci>\n"
        "        <pci busid=\"0000:05:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "        <pci busid=\"0000:06:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "      </pci>\n"
        "      <pci busid=\"0000:07:00.0\">\n"
        "        <pci busid=\"0000:08:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "        <pci busid=\"0000:09:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "      </pci>\n"
        "      <pci busid=\"0000:0a:00.0\"><nic><net name=\"hrn5_2\"/></nic></pci>\n"
        "    </pci>\n"
        "    <pci busid=\"0000:10:00.0\">\n"
        "      <pci busid=\"0000:11:00.0\"><nic><net name=\"hrn5_3\"/></nic></pci>\n"
        "      <pci busid=\"0000:12:00.0\" vendor=\"19e5\" device=\"0xd806\"/>\n"
        "    </pci>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 4u);
    /* 组0: 2 NIC + 2 NPU */
    EXPECT_EQ(info.groups[0].npuCnt, 2u);
    EXPECT_EQ(info.groups[0].nicCnt, 2u);
    /* 组1: 0 NIC + 2 NPU */
    EXPECT_EQ(info.groups[1].npuCnt, 2u);
    EXPECT_EQ(info.groups[1].nicCnt, 0u);
    /* 组2: NIC2 独立无 NPU */
    EXPECT_EQ(info.groups[2].npuCnt, 0u);
    EXPECT_EQ(info.groups[2].nicCnt, 1u);
    /* 组3: 1 NIC + 1 NPU */
    EXPECT_EQ(info.groups[3].npuCnt, 1u);
    EXPECT_EQ(info.groups[3].nicCnt, 1u);
}

/* 1.14 PCIE 纯 BDF 匹配（不带 vendor/device） */
TEST_F(TopoXmlTest, XmlParse_PciePureBdf)
{
    g_mockNpuCount = 4;
    g_mockPcieCount = 4;
    unsigned int bus[] = {3, 4, 5, 6};
    for (int i = 0; i < 4; i++) {
        g_mockPcieInfo[i].domain = 0;
        g_mockPcieInfo[i].bdf_busid = bus[i];
        g_mockPcieInfo[i].bdf_deviceid = 0;
        g_mockPcieInfo[i].bdf_funcid = 0;
    }
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:01:00.0\">\n"
        "    <pci busid=\"0000:02:00.0\"><nic><net name=\"hrn5_0\"/></nic></pci>\n"
        "    <pci busid=\"0000:03:00.0\"/>\n"
        "    <pci busid=\"0000:04:00.0\"/>\n"
        "    <pci busid=\"0000:05:00.0\"/>\n"
        "    <pci busid=\"0000:06:00.0\"/>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 1u);
    EXPECT_EQ(info.groups[0].npuCnt, 4u);
    EXPECT_EQ(info.groups[0].nicCnt, 1u);
}

/* 1.15 UB 组内 NIC 远多于 NPU */
TEST_F(TopoXmlTest, XmlParse_UbNicExcess)
{
    g_mockNpuCount = 2;
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <ub>\n"
        "    <ub><nic><net name=\"eth0\"/></nic></ub>\n"
        "    <ub><nic><net name=\"eth1\"/></nic></ub>\n"
        "    <ub><nic><net name=\"eth2\"/></nic></ub>\n"
        "    <ub><nic><net name=\"eth3\"/></nic></ub>\n"
        "    <ub><nic><net name=\"eth4\"/></nic></ub>\n"
        "    <ub><npu chipphyid=\"0\"/></ub>\n"
        "    <ub><npu chipphyid=\"1\"/></ub>\n"
        "  </ub>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 1u);
    EXPECT_EQ(info.nicCount, 5u);
    EXPECT_EQ(info.groups[0].npuCnt, 2u);
    EXPECT_EQ(info.groups[0].nicCnt, 5u);
}

/* 1.16 多级 UB 嵌套 */
TEST_F(TopoXmlTest, XmlParse_UbNested)
{
    g_mockNpuCount = 3;
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <ub>\n"
        "    <ub>\n"
        "      <ub><nic><net name=\"hrn5_0\"/></nic></ub>\n"
        "      <ub><npu chipphyid=\"0\"/></ub>\n"
        "    </ub>\n"
        "    <ub>\n"
        "      <ub><nic><net name=\"hrn5_1\"/></nic></ub>\n"
        "      <ub><npu chipphyid=\"1\"/></ub>\n"
        "    </ub>\n"
        "  </ub>\n"
        "  <ub>\n"
        "    <ub><nic><net name=\"hrn5_2\"/></nic></ub>\n"
        "    <ub><npu chipphyid=\"2\"/></ub>\n"
        "  </ub>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 2u);
    EXPECT_EQ(info.nicCount, 3u);
    /* 组0: 中间层嵌套不改组归属 */
    EXPECT_EQ(info.groups[0].npuCnt, 2u);
    EXPECT_EQ(info.groups[0].nicCnt, 2u);
}

/* 1.17 UB 组间 NIC 名重复 */
TEST_F(TopoXmlTest, XmlParse_UbGroupNameDedup)
{
    g_mockNpuCount = 8;
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <ub>\n"
        "    <ub><nic><net name=\"hrn5_0\"/></nic></ub>\n"
        "    <ub><nic><net name=\"hrn5_1\"/></nic></ub>\n"
        "    <ub><npu chipphyid=\"0\"/></ub>\n"
        "    <ub><npu chipphyid=\"1\"/></ub>\n"
        "  </ub>\n"
        "  <ub>\n"
        "    <ub><nic><net name=\"hrn5_0\"/></nic></ub>\n"
        "    <ub><nic><net name=\"hrn5_1\"/></nic></ub>\n"
        "    <ub><npu chipphyid=\"4\"/></ub>\n"
        "    <ub><npu chipphyid=\"5\"/></ub>\n"
        "  </ub>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groupCount, 2u);
    EXPECT_EQ(info.nicCount, 4u);
    /* 组间 NIC 名虽然都是 hrn5_0/hrn5_1，但在 nicNames 中索引不同 */
    EXPECT_STREQ(info.nicNames[0], "hrn5_0");
    EXPECT_STREQ(info.nicNames[1], "hrn5_1");
    EXPECT_STREQ(info.nicNames[2], "hrn5_0");
    EXPECT_STREQ(info.nicNames[3], "hrn5_1");
}

/* ───────── 异常场景 ───────── */

TEST_F(TopoXmlTest, XmlParse_FileNotFound)
{
    /* 不创建 XML 文件 */
    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, -1);
}

TEST_F(TopoXmlTest, XmlParse_EmptyFile)
{
    WriteXml("");
    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, -1);
}

TEST_F(TopoXmlTest, XmlParse_NoNic)
{
    g_mockNpuCount = 2;
    g_mockPcieCount = 2;
    g_mockPcieInfo[0].domain = 0; g_mockPcieInfo[0].bdf_busid = 3;
    g_mockPcieInfo[0].bdf_deviceid = 0; g_mockPcieInfo[0].bdf_funcid = 0;
    g_mockPcieInfo[1].domain = 0; g_mockPcieInfo[1].bdf_busid = 4;
    g_mockPcieInfo[1].bdf_deviceid = 0; g_mockPcieInfo[1].bdf_funcid = 0;
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:01:00.0\">\n"
        "    <pci busid=\"0000:02:00.0\"/>\n"
        "    <pci busid=\"0000:03:00.0\"/>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, -1);  /* NIC=0 → ParseXml 返回 -1 */
}

TEST_F(TopoXmlTest, XmlParse_WithComments)
{
    g_mockNpuCount = 2;
    g_mockPcieCount = 2;
    g_mockPcieInfo[0].domain = 0; g_mockPcieInfo[0].bdf_busid = 3;
    g_mockPcieInfo[0].bdf_deviceid = 0; g_mockPcieInfo[0].bdf_funcid = 0;
    g_mockPcieInfo[1].domain = 0; g_mockPcieInfo[1].bdf_busid = 4;
    g_mockPcieInfo[1].bdf_deviceid = 0; g_mockPcieInfo[1].bdf_funcid = 0;
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<!-- this is a comment -->\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:01:00.0\">\n"
        "    <pci busid=\"0000:02:00.0\"><nic><net name=\"hrn5_0\"/></nic></pci>\n"
        "    <pci busid=\"0000:03:00.0\"/>\n"
        "    <!-- NPU1 -->\n"
        "    <pci busid=\"0000:04:00.0\"/>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    int ret = ParseXml(&info);
    EXPECT_EQ(ret, 0);
    EXPECT_EQ(info.groups[0].npuCnt, 2u);
}

/* ══════════════════════════════════════════════════════════════
 *  二、BDF 匹配用例
 * ══════════════════════════════════════════════════════════════ */

TEST_F(TopoXmlTest, BdfTable_Normal)
{
    g_mockNpuCount = 8;
    g_mockPcieCount = 8;
    for (unsigned int i = 0; i < 8; i++) {
        g_mockPcieInfo[i].domain = 0;
        g_mockPcieInfo[i].bdf_busid = 3 + i;
        g_mockPcieInfo[i].bdf_deviceid = 0;
        g_mockPcieInfo[i].bdf_funcid = 0;
    }
    MOCKER(hal_get_npu_count).stubs().will(returnValue(g_mockNpuCount));
    MOCKER(hal_get_device_pcie_info).stubs()
        .with(mockcpp::any(), mockcpp::any())
        .will(mockcpp::invoke(mock_get_device_pcie_info));

    char bdfs[MAX_NPU_COUNT][MAX_NAME_LEN];
    unsigned int count = BuildNpuBdfTable(bdfs);
    EXPECT_EQ(count, 8u);
    EXPECT_STREQ(bdfs[0], "0000:03:00.0");
    EXPECT_STREQ(bdfs[7], "0000:0a:00.0");
}

TEST_F(TopoXmlTest, BdfTable_PartialFail)
{
    g_mockNpuCount = 4;
    g_mockPcieCount = 2;  /* 只有前 2 颗 NPU 有 PCIe 信息 */
    g_mockPcieInfo[0].domain = 0; g_mockPcieInfo[0].bdf_busid = 3;
    g_mockPcieInfo[1].domain = 0; g_mockPcieInfo[1].bdf_busid = 4;
    MOCKER(hal_get_npu_count).stubs().will(returnValue(g_mockNpuCount));
    MOCKER(hal_get_device_pcie_info).stubs()
        .with(mockcpp::any(), mockcpp::any())
        .will(mockcpp::invoke(mock_get_device_pcie_info));

    char bdfs[MAX_NPU_COUNT][MAX_NAME_LEN];
    unsigned int count = BuildNpuBdfTable(bdfs);
    EXPECT_EQ(count, 2u);
    EXPECT_STREQ(bdfs[0], "0000:03:00.0");
    EXPECT_STREQ(bdfs[1], "0000:04:00.0");
    EXPECT_EQ(bdfs[2][0], '\0');  /* phyId=2 无 BDF */
    EXPECT_EQ(bdfs[3][0], '\0');
}

TEST_F(TopoXmlTest, BdfTable_NoNpu)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(0u));

    char bdfs[MAX_NPU_COUNT][MAX_NAME_LEN];
    unsigned int count = BuildNpuBdfTable(bdfs);
    EXPECT_EQ(count, 0u);
}

/* ══════════════════════════════════════════════════════════════
 *  三、轮询匹配用例（直接构造 XmlInfo，不依赖文件解析）
 * ══════════════════════════════════════════════════════════════ */

/* 3.1 1:1 映射 */
TEST_F(TopoXmlTest, RoundRobin_1to1)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(4u));

    XmlInfo info;
    BuildSimpleXmlInfo(&info, 4, 4); /* 4 NIC + 4 NPU, 全连接 */

    char hca[MAX_NAME_LEN] = {0};
    int ret = RoundRobinMatch(0, &info, hca, sizeof(hca));
    EXPECT_EQ(ret, 0);
    EXPECT_STREQ(hca, "hrn5_0");

    ret = RoundRobinMatch(3, &info, hca, sizeof(hca));
    EXPECT_EQ(ret, 0);
    EXPECT_STREQ(hca, "hrn5_3");
}

/* 3.2 多对多均匀分配（NIC < NPU） */
TEST_F(TopoXmlTest, RoundRobin_ManyToFew)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(4u));

    XmlInfo info;
    BuildSimpleXmlInfo(&info, 2, 4); /* 2 NIC + 4 NPU */

    char hca[MAX_NAME_LEN] = {0};
    EXPECT_EQ(RoundRobinMatch(0, &info, hca, sizeof(hca)), 0);
    EXPECT_STREQ(hca, "hrn5_0");
    EXPECT_EQ(RoundRobinMatch(1, &info, hca, sizeof(hca)), 0);
    EXPECT_STREQ(hca, "hrn5_1");
    EXPECT_EQ(RoundRobinMatch(2, &info, hca, sizeof(hca)), 0);
    EXPECT_STREQ(hca, "hrn5_0");
    EXPECT_EQ(RoundRobinMatch(3, &info, hca, sizeof(hca)), 0);
    EXPECT_STREQ(hca, "hrn5_1");
}

/* 3.3 亲和分组限制 */
TEST_F(TopoXmlTest, RoundRobin_Grouped)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(8u));

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    info.nicCount = 4;
    (void)strcpy_s(info.nicNames[0], MAX_NAME_LEN, "hrn5_0");
    (void)strcpy_s(info.nicNames[1], MAX_NAME_LEN, "hrn5_1");
    (void)strcpy_s(info.nicNames[2], MAX_NAME_LEN, "hrn5_2");
    (void)strcpy_s(info.nicNames[3], MAX_NAME_LEN, "hrn5_3");
    info.groupCount = 2;
    /* 组0: {NPU0,NPU1, NIC0,NIC1} */
    info.groups[0].npuIds[0] = 0; info.groups[0].npuIds[1] = 1;
    info.groups[0].npuCnt = 2;
    info.groups[0].nicIdx[0] = 0; info.groups[0].nicIdx[1] = 1;
    info.groups[0].nicCnt = 2;
    /* 组1: {NPU2,NPU3, NIC2,NIC3} */
    info.groups[1].npuIds[0] = 2; info.groups[1].npuIds[1] = 3;
    info.groups[1].npuCnt = 2;
    info.groups[1].nicIdx[0] = 2; info.groups[1].nicIdx[1] = 3;
    info.groups[1].nicCnt = 2;

    char hca[MAX_NAME_LEN] = {0};
    EXPECT_EQ(RoundRobinMatch(0, &info, hca, sizeof(hca)), 0);
    EXPECT_STREQ(hca, "hrn5_0");
    EXPECT_EQ(RoundRobinMatch(1, &info, hca, sizeof(hca)), 0);
    EXPECT_STREQ(hca, "hrn5_1");
    EXPECT_EQ(RoundRobinMatch(2, &info, hca, sizeof(hca)), 0);
    EXPECT_STREQ(hca, "hrn5_2");
    EXPECT_EQ(RoundRobinMatch(3, &info, hca, sizeof(hca)), 0);
    EXPECT_STREQ(hca, "hrn5_3");
}

/* 3.4 部分 NPU 无亲和 NIC */
TEST_F(TopoXmlTest, RoundRobin_NoAffinity)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(4u));

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    info.nicCount = 2;
    (void)strcpy_s(info.nicNames[0], MAX_NAME_LEN, "hrn5_0");
    (void)strcpy_s(info.nicNames[1], MAX_NAME_LEN, "hrn5_1");
    info.groupCount = 1;
    /* 只有 NPU0 有亲和 NIC */
    info.groups[0].npuIds[0] = 0;
    info.groups[0].npuCnt = 1;
    info.groups[0].nicIdx[0] = 0;
    info.groups[0].nicCnt = 1;

    char hca[MAX_NAME_LEN] = {0};
    EXPECT_EQ(RoundRobinMatch(0, &info, hca, sizeof(hca)), 0);       /* NPU0 有 */
    EXPECT_STREQ(hca, "hrn5_0");
    EXPECT_EQ(RoundRobinMatch(1, &info, hca, sizeof(hca)), -1);      /* NPU1 无 */
    EXPECT_EQ(RoundRobinMatch(2, &info, hca, sizeof(hca)), -1);      /* NPU2 无 */
}

/* 3.5 单 NPU + 多 NIC */
TEST_F(TopoXmlTest, RoundRobin_SingleNpu)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(1u));

    XmlInfo info;
    BuildSimpleXmlInfo(&info, 4, 1); /* 1 NPU + 4 NIC */

    char hca[MAX_NAME_LEN] = {0};
    EXPECT_EQ(RoundRobinMatch(0, &info, hca, sizeof(hca)), 0);
    EXPECT_STREQ(hca, "hrn5_0");  /* 取第一个 */
}

/* 3.6 nicCount == 0 */
TEST_F(TopoXmlTest, RoundRobin_NoNics)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(2u));

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    info.nicCount = 0;
    info.groupCount = 1;

    char hca[MAX_NAME_LEN] = {0};
    int ret = RoundRobinMatch(0, &info, hca, sizeof(hca));
    EXPECT_EQ(ret, -1);
}

/* 3.7 多进程一致性验证 */
TEST_F(TopoXmlTest, RoundRobin_Consistency)
{
    MOCKER(hal_get_npu_count).stubs().will(returnValue(4u));

    XmlInfo info;
    BuildSimpleXmlInfo(&info, 2, 4); /* 2 NIC + 4 NPU — 模拟多进程 */

    /* 4 个"进程"各自算自己的 NPU，结果必须一致 */
    char result[4][MAX_NAME_LEN];
    for (int i = 0; i < 4; i++) {
        EXPECT_EQ(RoundRobinMatch((unsigned int)i, &info, result[i], MAX_NAME_LEN), 0);
    }
    /* NPU0→hrn5_0, NPU1→hrn5_1, NPU2→hrn5_0, NPU3→hrn5_1 */
    EXPECT_STREQ(result[0], "hrn5_0");
    EXPECT_STREQ(result[1], "hrn5_1");
    EXPECT_STREQ(result[2], "hrn5_0");
    EXPECT_STREQ(result[3], "hrn5_1");
}

/* ══════════════════════════════════════════════════════════════
 *  四、HCA→IP 用例
 * ══════════════════════════════════════════════════════════════ */

TEST_F(TopoXmlTest, HcaToIp_NoSuchHca)
{
    char ip[64] = {0};
    int ret = HcaToIp("nonexistent_hca", ip, sizeof(ip));
    EXPECT_EQ(ret, -1); /* sysfs 路径不存在 */
}

TEST_F(TopoXmlTest, HcaToIp_EmptyName)
{
    char ip[64] = {0};
    int ret = HcaToIp("", ip, sizeof(ip));
    EXPECT_EQ(ret, -1);
}

/* ══════════════════════════════════════════════════════════════
 *  五、集成流程用例
 * ══════════════════════════════════════════════════════════════ */

TEST_F(TopoXmlTest, Integration_XmlNotFound)
{
    char ip[64] = {0};
    int ret = GetRoceIpFromXml(0, ip, sizeof(ip));
    EXPECT_EQ(ret, -1);  /* XML 不存在 → 返回 -1 */
}

TEST_F(TopoXmlTest, Integration_XmlExistNoHca)
{
    g_mockNpuCount = 2;
    g_mockPcieCount = 2;
    g_mockPcieInfo[0].domain = 0; g_mockPcieInfo[0].bdf_busid = 3;
    g_mockPcieInfo[0].bdf_deviceid = 0; g_mockPcieInfo[0].bdf_funcid = 0;
    g_mockPcieInfo[1].domain = 0; g_mockPcieInfo[1].bdf_busid = 4;
    g_mockPcieInfo[1].bdf_deviceid = 0; g_mockPcieInfo[1].bdf_funcid = 0;
    SetupBdfTable();
    WriteXml(
        "<system version=\"1.0\">\n"
        "<cpu numaid=\"0\">\n"
        "  <pci busid=\"0000:01:00.0\">\n"
        "    <pci busid=\"0000:02:00.0\"><nic><net name=\"hrn5_0\"/></nic></pci>\n"
        "    <pci busid=\"0000:03:00.0\"/>\n"
        "    <pci busid=\"0000:04:00.0\"/>\n"
        "  </pci>\n"
        "</cpu>\n"
        "</system>\n");

    char ip[64] = {0};
    int ret = GetRoceIpFromXml(0, ip, sizeof(ip));
    /* XML 存在 + 匹配成功 + 但 HCA 无对应 InfiniBand 设备 → HcaToIp 失败 */
    EXPECT_EQ(ret, -1);
}

TEST_F(TopoXmlTest, Integration_NullParams)
{
    int ret = GetRoceIpFromXml(0, NULL, 0);
    EXPECT_EQ(ret, -1);
    ret = GetRoceIpFromXml(-1, NULL, 0);
    EXPECT_EQ(ret, -1);
}
