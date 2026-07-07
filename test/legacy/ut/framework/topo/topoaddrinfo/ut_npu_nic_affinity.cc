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
#include <sys/stat.h>
#include <errno.h>
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <unistd.h>
#include "npu_nic_affinity.h"
#include "rank_info_types.h"
#include "hal.h"
#include "securec.h"

/* ──────── Wrap getifaddrs / freeifaddrs ──────── */

static struct ifaddrs *g_fakeIfaddr = NULL;

extern "C" int __wrap_getifaddrs(struct ifaddrs **ifap)
{
    *ifap = g_fakeIfaddr;
    return 0;
}

extern "C" void __wrap_freeifaddrs(struct ifaddrs *ifa)
{
    /* 我们的假数据是静态管理的，不需要释放 */
}

static void SetupFakeNet(const char *ethName, const char *ipStr)
{
    if (g_fakeIfaddr != NULL) {
        free(g_fakeIfaddr->ifa_name);
        free(g_fakeIfaddr->ifa_addr);
        free(g_fakeIfaddr);
        g_fakeIfaddr = NULL;
    }

    struct ifaddrs *ifa = (struct ifaddrs *)calloc(1, sizeof(struct ifaddrs));
    ASSERT_NE(ifa, nullptr);
    ifa->ifa_next = NULL;
    ifa->ifa_name = strdup(ethName);
    ASSERT_NE(ifa->ifa_name, nullptr);
    ifa->ifa_flags = IFF_UP;
    ifa->ifa_addr = (struct sockaddr *)calloc(1, sizeof(struct sockaddr_in));
    ASSERT_NE(ifa->ifa_addr, nullptr);
    struct sockaddr_in *sin = (struct sockaddr_in *)ifa->ifa_addr;
    sin->sin_family = AF_INET;
    inet_pton(AF_INET, ipStr, &sin->sin_addr);
    g_fakeIfaddr = ifa;
}

static void TeardownFakeNet()
{
    if (g_fakeIfaddr != NULL) {
        free(g_fakeIfaddr->ifa_name);
        free(g_fakeIfaddr->ifa_addr);
        free(g_fakeIfaddr);
        g_fakeIfaddr = NULL;
    }
}

/* ──────── 创建 /tmp/ut_hca/<hca>/device/net/<eth> ──────── */
static void SetupFakeHca(const char *hca, const char *eth)
{
    char path[512];
    sprintf_s(path, sizeof(path), "/tmp/ut_hca/%s/device/net", hca);
    char p[512];
    strncpy_s(p, sizeof(p), path, sizeof(p) - 1);
    for (char *c = p + 1; *c; c++) {
        if (*c == '/') {
            *c = '\0';
            mkdir(p, 0755);
            *c = '/';
        }
    }
    mkdir(p, 0755);
    char ethPath[576];
    sprintf_s(ethPath, sizeof(ethPath), "%s/%s", path, eth);
    mkdir(ethPath, 0755);
}

static void TeardownFakeHca()
{
    char cmd[256];
    sprintf_s(cmd, sizeof(cmd), "rm -rf /tmp/ut_hca");
    system(cmd);
}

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
        SetupFakeHca("hrn5_0", "eth0");
        SetupFakeNet("eth0", "10.0.0.1");
    }
    void TearDown() override
    {
        remove("/tmp/ut_virtualTopology.xml");
        TeardownFakeHca();
        TeardownFakeNet();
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
    /* 校验 GetRoceIpFromXml 成功并返回期望 IP */
    void AssertRoceIpOk(unsigned int npuId, const char *expectIp)
    {
        char ip[64] = {0};
        EXPECT_EQ(GetRoceIpFromXml(npuId, ip, sizeof(ip)), 0);
        EXPECT_STREQ(ip, expectIp);
    }
    /* 校验 GetRoceIpFromXml 失败 */
    void AssertRoceIpFail(unsigned int npuId)
    {
        char ip[64] = {0};
        EXPECT_EQ(GetRoceIpFromXml(npuId, ip, sizeof(ip)), -1);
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
    AssertRoceIpOk(0, "10.0.0.1");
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
    SetupFakeHca("xscale_1", "eth0");
    SetupFakeHca("xscale_2", "eth0");
    SetupFakeHca("xscale_3", "eth0");
    SetupFakeHca("xscale_4", "eth0");
    AssertRoceIpOk(0, "10.0.0.1");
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
      "<pci busid=\"0000:03:00.0\">\n</pci>\n"
      "<pci busid=\"0000:04:00.0\">\n</pci>\n"
      "</pci>\n</cpu>\n</system>\n");
    AssertRoceIpOk(0, "10.0.0.1");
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
      "<pci busid=\"0000:00:00.0\">\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "<pci busid=\"0000:02:00.0\">\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:04:00.0\"/>\n"
      "</pci>\n</pci>\n</pci>\n"
      "</cpu>\n</system>\n");
    AssertRoceIpOk(0, "10.0.0.1");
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
    AssertRoceIpFail(0);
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
    AssertRoceIpOk(0, "10.0.0.1");
}

TEST_F(NpuNicAffinityTest, UB_2Group)
{
    SetupFakeHca("hrn5_1", "eth0");
    S(4, 0);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<ub>\n<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<npu chipphyid=\"0\"/>\n<npu chipphyid=\"1\"/>\n</ub>\n"
      "<ub>\n<nic>\n<net name=\"hrn5_1\"/>\n</nic>\n"
      "<npu chipphyid=\"2\"/>\n<npu chipphyid=\"3\"/>\n</ub>\n"
      "</cpu>\n</system>\n");
    AssertRoceIpOk(0, "10.0.0.1");
    AssertRoceIpOk(2, "10.0.0.1");
}

TEST_F(NpuNicAffinityTest, UB_NpuNonSelfClose)
{
    S(2, 0);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<ub>\n<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<npu chipphyid=\"0\">\n</npu>\n"
      "<npu chipphyid=\"1\">\n</npu>\n"
      "</ub>\n</cpu>\n</system>\n");
    AssertRoceIpOk(0, "10.0.0.1");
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
    AssertRoceIpOk(0, "10.0.0.1");
}

/* ══════════════════════════════════════════════════════════════
 *  异常 / 边界
 * ══════════════════════════════════════════════════════════════ */

TEST_F(NpuNicAffinityTest, Error_FileNotFound)
{
    AssertRoceIpFail(0);
}

TEST_F(NpuNicAffinityTest, Error_EmptyFile)
{
    W("");
    AssertRoceIpFail(0);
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
    AssertRoceIpFail(0);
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
    AssertRoceIpOk(0, "10.0.0.1");
}

/* 多标签同行：<nic><net name="x"/></nic> 在一行 */
TEST_F(NpuNicAffinityTest, MultiTagSameLine)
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
    AssertRoceIpOk(0, "10.0.0.1");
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
      "</pci>\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    AssertRoceIpOk(0, "10.0.0.1");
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
      "<foo bar=\"x\"/>\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    AssertRoceIpOk(0, "10.0.0.1");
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
      "<pci busid=0000:03:00.0>\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    AssertRoceIpOk(0, "10.0.0.1");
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
      "<pci busid>\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    AssertRoceIpOk(0, "10.0.0.1");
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
      "<nic>\n<net name=\"hrn5_0\"\n"
      "</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    AssertRoceIpFail(0);
}

/* 空标签：<> 或 </>，GetTagName 返回空，跳过 */
TEST_F(NpuNicAffinityTest, Malformed_EmptyTag)
{
    S(2, 0);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<>\n"
      "<ub>\n<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<npu chipphyid=\"0\"/>\n"
      "</ub>\n</>\n"
      "</cpu>\n</system>\n");
    AssertRoceIpOk(0, "10.0.0.1");
}

/* ══════════════════════════════════════════════════════════════
 *  空参数
 * ══════════════════════════════════════════════════════════════ */

TEST_F(NpuNicAffinityTest, NullParams)
{
    EXPECT_EQ(GetRoceIpFromXml(0, NULL, 0), -1);
    EXPECT_EQ(GetRoceIpFromXml(-1, NULL, 0), -1);
}

/* ══════════════════════════════════════════════════════════════
 *  ProcessLayerRoce 入口
 * ══════════════════════════════════════════════════════════════ */

TEST_F(NpuNicAffinityTest, ProcessLayerRoce_Success)
{
    g_pi[0].domain = 0;
    g_pi[0].bdf_busid = 3;
    g_pi[0].bdf_deviceid = 0;
    g_pi[0].bdf_funcid = 0;
    S(1, 1);
    W("<system version=\"1.0\">\n<cpu numaid=\"0\">\n"
      "<pci busid=\"0000:01:00.0\">\n"
      "<nic>\n<net name=\"hrn5_0\"/>\n</nic>\n"
      "<pci busid=\"0000:03:00.0\"/>\n"
      "</pci>\n</cpu>\n</system>\n");
    NetLayer layer;
    memset_s(&layer, sizeof(layer), 0, sizeof(layer));
    EXPECT_EQ(ProcessLayerRoce(0, &layer), 0);
    EXPECT_EQ(layer.net_layer, 3);
    EXPECT_STREQ(layer.net_type, "CLOS");
    EXPECT_STREQ(layer.net_instance_id, "cluster");
    EXPECT_EQ(layer.addr_count, 1);
    EXPECT_STREQ(layer.rank_addr_list[0].addr, "10.0.0.1");
    EXPECT_STREQ(layer.rank_addr_list[0].plane_id, "plane0");
    EXPECT_STREQ(layer.rank_addr_list[0].ports[0], "d2h");
}

TEST_F(NpuNicAffinityTest, ProcessLayerRoce_FileNotFound)
{
    NetLayer layer;
    memset_s(&layer, sizeof(layer), 0, sizeof(layer));
    EXPECT_EQ(ProcessLayerRoce(0, &layer), -1);
}
