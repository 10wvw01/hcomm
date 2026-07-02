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
 * @file topo_xml.c
 * @brief 从 virtualTopology.xml 解析 NPU 与 NIC 的拓扑关系，获取 NPU 对应的 RoCE IP。
 *
 * 功能流程：
 *   1. 解析 XML，按 PCIe 子树或 UB 组构建 NPU 与 NIC 的亲和分组（AffinityGroup）
 *   2. 轮询匹配算法（RoundRobinMatch）：所有NPU与NIC按亲和关系均匀分配
 *   3. HCA名→eth名→IP（HcaToIp）：通过 /sys/class/infiniband/ 获取IP
 *
 * XML 格式支持两种：
 *   - PCIE 格式：同一 <pci> 父节点下的 NIC 和 NPU 亲和
 *   - UB 格式：同一 <ub> 组内的 NIC 和 NPU 亲和
 */

#include "topo_xml.h"
#include "securec.h"
#include "hal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <sys/socket.h>

/* ───────── 常量 ───────── */
#ifndef XML_PATH
#define XML_PATH        "/var/run/ascend-topologyd/virtualTopology.xml"
#endif
#define MAX_PATH_LEN    512
#define MAX_LINE_LEN    4096
#define MAX_STACK_DEPTH 32
#define MAX_GROUP_CNT   16
#define MAX_HCA_COUNT   64
#define MAX_NAME_LEN    64

/* ───────── 内部结构 ───────── */

/* XML 标签类型 */
typedef enum {
    TAG_NONE = 0,
    TAG_SYSTEM,
    TAG_CPU,
    TAG_PCI,
    TAG_NIC,
    TAG_NET,
    TAG_NPU,
    TAG_UB,
} XmlTag;

/* 解析过程中的一个分组（一个 PCIe 桥下的资源 / 一个 UB 组） */
typedef struct {
    unsigned int npuIds[MAX_NPU_COUNT];  /* 组内 NPU phyId 列表 */
    unsigned int npuCnt;
    unsigned int nicIdx[MAX_HCA_COUNT];  /* 组内 NIC 索引（指向全局 nicNames） */
    unsigned int nicCnt;
} AffinityGroup;

/* XML 解析结果（栈上使用，无需持久化） */
typedef struct {
    char nicNames[MAX_HCA_COUNT][MAX_NAME_LEN];
    unsigned int nicCount;

    AffinityGroup groups[MAX_GROUP_CNT];
    unsigned int groupCount;

} XmlInfo;

/* ══════════════════════════════════════════════════
 *              简易 XML 标签解析工具
 *
 * 不依赖外部 XML 库，手工解析标签结构。
 * 只处理本需求需要的标签类型和格式，不做通用 XML 解析。
 * ══════════════════════════════════════════════════ */

/**
 * 从标签字符串中提取标签名。
 * 例如 <pci busid="0000:93:00.00"> → "pci"
 *
 * 逐字符扫描，跳过 '<'，在遇到空格、'>'、'/' 或结束符时停下。
 */
static void GetTagName(const char *tag, char *name, size_t len)
{
    if (name == NULL || len == 0) {
        return;
    }
    const char *p = tag + 1;
    while (*p != '\0' && *p != ' ' && *p != '>' && *p != '/') {
        p++;
    }
    size_t n = (size_t)(p - tag - 1);
    if (n >= len) {
        n = len - 1;
    }
    (void)strncpy_s(name, len, tag + 1, n);
    name[n] = '\0';
}

/**
 * 从标签字符串中提取指定属性的值。
 * 例如 GetAttr(tag, "busid", val, len) → val="0000:93:00.00"
 *
 * 原理：在 tag 中搜索 'attr=\"'，然后提取到下一个引号之间的内容。
 */
static int GetAttr(const char *tag, const char *attr, char *val, size_t valLen)
{
    if (val == NULL || valLen == 0) {
        return -1;
    }
    char pat[MAX_NAME_LEN];
    int ret = sprintf_s(pat, sizeof(pat), "%s=\"", attr);
    if (ret < 0) {
        return -1;
    }
    const char *p = strstr(tag, pat);
    if (p == NULL) {
        return -1;
    }
    p += strlen(pat);
    const char *e = strchr(p, '\"');
    if (e == NULL) {
        return -1;
    }
    size_t n = (size_t)(e - p);
    if (n >= valLen) {
        n = valLen - 1;
    }
    (void)strncpy_s(val, valLen, p, n);
    val[n] = '\0';
    return 0;
}

/**
 * 将标签名字符串映射为枚举。
 * 只识别本需求涉及的标签类型，其他标签返回 TAG_NONE。
 */
static XmlTag ResolveTag(const char *name)
{
    if (strcmp(name, "system") == 0) {
        return TAG_SYSTEM;
    }
    if (strcmp(name, "cpu") == 0) {
        return TAG_CPU;
    }
    if (strcmp(name, "ub") == 0) {
        return TAG_UB;
    }
    if (strcmp(name, "pci") == 0) {
        return TAG_PCI;
    }
    if (strcmp(name, "nic") == 0) {
        return TAG_NIC;
    }
    if (strcmp(name, "net") == 0) {
        return TAG_NET;
    }
    if (strcmp(name, "npu") == 0) {
        return TAG_NPU;
    }
    return TAG_NONE;
}

/**
 * 向亲和分组中添加一张 NIC（通过 NIC 在 nicNames 数组中的下标）。
 * 返回 true=成功，false=分组已满或不可用。
 */
static bool AddNicToGroup(AffinityGroup *g, unsigned int nicIdx)
{
    unsigned int n = g->nicCnt;
    if (n >= MAX_HCA_COUNT) {
        return false;
    }
    g->nicIdx[n] = nicIdx;
    g->nicCnt = n + 1;
    return true;
}

/**
 * 向亲和分组中添加一颗 NPU（通过 phyId）。
 * 返回 true=成功，false=分组已满或不可用。
 */
static bool AddNpuToGroup(AffinityGroup *g, unsigned int phyId)
{
    unsigned int n = g->npuCnt;
    if (n >= MAX_NPU_COUNT) {
        return false;
    }
    g->npuIds[n] = phyId;
    g->npuCnt = n + 1;
    return true;
}

/**
 * 将标签压入深度栈（仅非自闭合标签，且不超出栈容量）。
 */
static inline void PushTag(bool selfClose, XmlTag *depth, unsigned int *top, XmlTag tag)
{
    if (!selfClose && *top < MAX_STACK_DEPTH) {
        depth[*top] = tag;
        (*top)++;
    }
}

/**
 * 从硬件枚举所有 NPU 的 PCIe BDF。
 * 每颗 NPU 的 phyId 即为数组下标。
 * 返回解析到的 NPU 数量。
 */
static unsigned int BuildNpuBdfTable(char bdfs[MAX_NPU_COUNT][MAX_NAME_LEN])
{
    unsigned int count = 0;
    unsigned int npuCnt = hal_get_npu_count();
    if (npuCnt > MAX_NPU_COUNT) {
        npuCnt = MAX_NPU_COUNT;
    }
    for (unsigned int phyId = 0; phyId < npuCnt; phyId++) {
        struct dcmi_pcie_info_all pcieInfo;
        if (hal_get_device_pcie_info(phyId, &pcieInfo) == 0) {
            (void)sprintf_s(bdfs[phyId], MAX_NAME_LEN,
                "%04x:%02x:%02x.%x", pcieInfo.domain,
                pcieInfo.bdf_busid, pcieInfo.bdf_deviceid, pcieInfo.bdf_funcid);
            count++;
        } else {
            bdfs[phyId][0] = '\0';
        }
    }
    return count;
}

/* ───────── XML 解析 ───────── */

/**
 * 解析 XML 文件，构建 NPU 与 NIC 的亲和分组。
 *
 * 可重入（reentrant）：所有状态来自栈上局部变量和入参 info，
 * 不使用全局/静态变量，多线程传入不同 info 并发调用安全。
 *
 * XML 的标签结构对应物理拓扑的层次关系：
 *
 * PCIE 格式（NPU 由 PCIe vendor/device ID 标识）：
 *   <pci busid="0000:93:00.00">          ← PCIe 桥/交换器，作为一个亲和分组
 *     <pci ...><nic><net name="hrn5"/></nic></pci>   ← 挂在桥下的 NIC
 *     <pci ... vendor="19e5" device="0xd806"/>        ← 挂在桥下的 NPU
 *   </pci>
 *   → 该 <pci> 下的 NIC 和 NPU 被判定为"亲和"（同一 PCIe 子树）
 *
 * UB 格式（NPU 由 chipphyid 标识）：
 *   <ub>                                   ← 作为一个亲和分组
 *     <ub><nic><net name="hrn5_0"/></nic></ub>
 *     <ub><npu chipphyid="0"/></ub>
 *   </ub>
 *   → 该 <ub> 组内的 NIC 和 NPU 亲和
 *
 * 解析方式：逐行扫描，用 depth 栈维护当前标签路径。
 * PCI/UB 作分组容器，NIC/NPU 作为组内成员加入。
 */

static int ParseXml(XmlInfo *info)
{
    FILE *fp = fopen(XML_PATH, "rb");
    if (fp == NULL) {
        fprintf(stderr, "[topo_xml] XML not found: %s\n", XML_PATH);
        return -1;
    }

    struct stat st;
    if (fstat(fileno(fp), &st) != 0 || st.st_size == 0) {
        fclose(fp);
        return -1;
    }

    /*
     * 解析策略：
     * 全程使用局部计数器/数组，解析完成后再提交到 info。
     * 避免直接操作 info 内的字段做 check-then-act，防止重入问题。
     */
    XmlTag depth[MAX_STACK_DEPTH];
    unsigned int top = 0;

    /* 局部累计器：解析完一次性提交到 info */
    char localNicNames[MAX_HCA_COUNT][MAX_NAME_LEN];
    unsigned int localNicCount = 0;
    AffinityGroup localGroups[MAX_GROUP_CNT] = {0};
    unsigned int localGroupCount = 0;

    bool inGroup = false;
    unsigned int curGroupIdx = 0;       /* 当前活跃分组的索引（仅 inGroup=true 时有效） */

    /* PCIE 格式 NPU BDF 表：从硬件获取每颗 NPU 的 PCIe BDF */
    char npuBdfs[MAX_NPU_COUNT][MAX_NAME_LEN];
    unsigned int npuBdfCount = BuildNpuBdfTable(npuBdfs);

    char line[MAX_LINE_LEN];

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *t = line;
        /* 内层循环：同一行可能有多个标签（如 <nic><net name="x"/></nic>） */
        while (*t != '\0') {
            /* 跳过空白字符 */
            while (*t != '\0' && isspace((unsigned char)*t)) {
                t++;
            }
            /* 本行已无有效内容，或注释 → 读下一行 */
            if (*t == '\0' || strncmp(t, "<!--", 4) == 0) {
                break;
            }

            /* 定位当前标签的结束位置 '>'，无则说明行格式异常 */
            char *tagEnd = strchr(t, '>');
            if (tagEnd == NULL) {
                break;
            }

            /* ── 闭合标签 </xxx> ── */
            if (t[0] == '<' && t[1] == '/') {
                char name[MAX_NAME_LEN];
                GetTagName(t, name, sizeof(name));
                XmlTag tag = ResolveTag(name);

                /* 退出分组容器：只有顶层 PCI/UB 关闭时才清除 inGroup
                 * 嵌套 PCI 桥（父也是 PCI/UB）不应影响分组 */
                if ((tag == TAG_PCI || tag == TAG_UB) &&
                    top > 0 && depth[top - 1] == tag) {
                    bool parentIsGroup = (top >= 2) &&
                        (depth[top - 2] == TAG_PCI || depth[top - 2] == TAG_UB);
                    bool wasInGroup = inGroup;
                    if (!parentIsGroup) {
                        inGroup = false;
                    }
                    fprintf(stderr, "  GROUP_CLOSE: %s top=%u parentIsGroup=%d inGroup %d->%d\n",
                            (tag == TAG_PCI ? "PCI" : "UB"), top, parentIsGroup, wasInGroup, inGroup);
                }
                if (top > 0 && depth[top - 1] == tag) {
                    top--;
                }
                t = tagEnd + 1;
                continue;
            }

            /* ── 开标签或自闭合标签 ── */
            if (t[0] == '<') {
                char name[MAX_NAME_LEN];
                GetTagName(t, name, sizeof(name));
                XmlTag tag = ResolveTag(name);
                /* 自闭合判断：'/' 在 '>' 之前，如 <net name="x"/> */
                bool selfClose = (tagEnd > t && *(tagEnd - 1) == '/');

                /* PCI / UB：作为分组容器（亲和关系的边界）
                 * 一个 <pci> 或 <ub> 下的所有 NIC 和 NPU 属于同一亲和组。
                 * 注意：只有顶层 PCI/UB（父标签不是 PCI/UB）才创建分组，
                 * 嵌套的 PCI 桥/UB 不单独建组，其 NIC/NPU 归入顶层组。 */
                if (tag == TAG_PCI || tag == TAG_UB) {
                    if (!selfClose) {
                        bool parentIsGroup = (top >= 1) &&
                            (depth[top - 1] == TAG_PCI || depth[top - 1] == TAG_UB);
                        if (!parentIsGroup && localGroupCount < MAX_GROUP_CNT) {
                            curGroupIdx = localGroupCount;
                            localGroupCount++;
                            inGroup = true;
                            fprintf(stderr, "  GROUP_OPEN: %s %u -> group %u (parentIsGroup=%d top=%u)\n",
                                    (tag == TAG_PCI ? "PCI" : "UB"), localGroupCount - 1, curGroupIdx, parentIsGroup, top);
                        }
                        PushTag(selfClose, depth, &top, tag);
                    } else {
                        /* 自闭合 PCI → 检查是否是 NPU（PCIE 格式） */
                        char busId[MAX_NAME_LEN] = {0};
                        int attrRet = GetAttr(t, "busid", busId, sizeof(busId));
                        fprintf(stderr, "  SELF_PCI: inGroup=%d curGrp=%u busid=[%s] GetAttr=%d npuCnt=%u\n",
                                inGroup, curGroupIdx, busId, attrRet, npuBdfCount);
                        if (inGroup && attrRet == 0) {
                            for (unsigned int k = 0; k < npuBdfCount; k++) {
                                fprintf(stderr, "    bdfs[%u]=[%s]\n", k, npuBdfs[k]);
                                if (strcmp(busId, npuBdfs[k]) == 0) {
                                    AddNpuToGroup(&localGroups[curGroupIdx], k);
                                    fprintf(stderr, "    => MATCHED npu %u added to group %u\n", k, curGroupIdx);
                                    break;
                                }
                            }
                        }
                    }
                    t = tagEnd + 1;
                    continue;
                }

                /* NIC：网络接口控制器，被 NET 标签包裹 */
                if (tag == TAG_NIC) {
                    PushTag(selfClose, depth, &top, tag);
                    t = tagEnd + 1;
                    continue;
                }

                /* NET：HCA/网卡名。格式 <net name="hrn5_0"/>
                 * 提取 name → 加入 NIC 列表 → 加入当前亲和分组 */
                if (tag == TAG_NET && selfClose) {
                    char hca[MAX_NAME_LEN] = {0};
                    if (inGroup && GetAttr(t, "name", hca, sizeof(hca)) == 0) {
                        unsigned int idx = localNicCount;
                        if (idx < MAX_HCA_COUNT) {
                            (void)strcpy_s(localNicNames[idx],
                                            sizeof(localNicNames[0]), hca);
                            localNicCount++;
                            AddNicToGroup(&localGroups[curGroupIdx], idx);
                        }
                    }
                    /* NET 是 NIC 的子标签，处理完后自动闭合 NIC */
                    if (top > 0 && depth[top - 1] == TAG_NIC) {
                        top--;
                    }
                    t = tagEnd + 1;
                    continue;
                }

                /* NPU（UB 格式）：<npu chipphyid="0"/>
                 * chipphyid 即 NPU 的物理 ID（phyId） */
                if (tag == TAG_NPU && selfClose) {
                    char idStr[MAX_NAME_LEN] = {0};
                    if (inGroup && GetAttr(t, "chipphyid", idStr, sizeof(idStr)) == 0) {
                        int phyId = atoi(idStr);
                        if (phyId >= 0 && (unsigned int)phyId < MAX_NPU_COUNT) {
                            AddNpuToGroup(&localGroups[curGroupIdx], (unsigned int)phyId);
                        }
                    }
                    t = tagEnd + 1;
                    continue;
                }

                /* 其他非自闭合标签压入栈，维持当前路径 */
                PushTag(selfClose, depth, &top, tag);
                t = tagEnd + 1;
                continue;
            }
            break;
        }
    }

    fclose(fp);

    if (localNicCount == 0) {
        fprintf(stderr, "[topo_xml] no NIC found in XML (groups=%u)\n", localGroupCount);
        return -1;
    }

    /* 调试：输出每个亲和组的 NPU/NIC 详情 */
    fprintf(stderr, "[topo_xml] parsed OK: %u groups, %u NICs, %u NPUs total\n",
            localGroupCount, localNicCount, npuBdfCount);
    for (unsigned int gi = 0; gi < localGroupCount; gi++) {
        fprintf(stderr, "  group[%u]: npuCnt=%u [", gi, localGroups[gi].npuCnt);
        for (unsigned int ni = 0; ni < localGroups[gi].npuCnt; ni++) {
            fprintf(stderr, "%s%u", (ni > 0 ? "," : ""), localGroups[gi].npuIds[ni]);
        }
        fprintf(stderr, "] nicCnt=%u [", localGroups[gi].nicCnt);
        for (unsigned int ni = 0; ni < localGroups[gi].nicCnt; ni++) {
            fprintf(stderr, "%s%s", (ni > 0 ? "," : ""), localNicNames[localGroups[gi].nicIdx[ni]]);
        }
        fprintf(stderr, "]\n");
    }

    /* 解析完成，将局部结果提交到 info */
    info->nicCount = localNicCount;
    (void)memcpy_s(info->nicNames, sizeof(info->nicNames),
                   localNicNames, sizeof(localNicNames));
    info->groupCount = localGroupCount;
    (void)memcpy_s(info->groups, sizeof(info->groups),
                   localGroups, sizeof(localGroups));

    fprintf(stderr, "[topo_xml] parsed OK: %u groups, %u NICs\n",
              info->groupCount, info->nicCount);
    return 0;
}

/* ───────── 枚举本机所有 NPU ───────── */

static int GetAllNpuPhyIds(unsigned int *ids, unsigned int *cnt)
{
    unsigned int n = hal_get_npu_count();
    if (n <= 0 || n > MAX_NPU_COUNT) {
        return -1;
    }
    for (unsigned int i = 0; i < n; i++) {
        ids[i] = i;
    }
    *cnt = n;
    return 0;
}

/**
 * 将 HCA（RDMA 网卡）名转换为 IP 地址。
 *
 * 1825 DPU 等 RDMA 设备在 /sys/class/infiniband/ 下注册为 HCA。
 * 但 IP 是在关联的 eth 网卡上，两者通过 device/net 目录关联。
 *
 * 转换链路：
 *   hca名（如 "hrn5_0"）
 *   → /sys/class/infiniband/hrn5_0/device/net/ 目录下的第一个 eth 名
 *   → getifaddrs() 查询该 eth 的 IPv4 地址
 */

static int HcaToIp(const char *hca, char *ip, size_t ipLen)
{
    char netPath[MAX_PATH_LEN];
    int ret = sprintf_s(netPath, sizeof(netPath),
                        "/sys/class/infiniband/%s/device/net", hca);
    if (ret < 0) {
        return -1;
    }

    DIR *dir = opendir(netPath);
    if (dir == NULL) {
        return -1;
    }

    char eth[MAX_NAME_LEN] = {0};
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.') {
            continue;
        }
        (void)strncpy_s(eth, sizeof(eth), entry->d_name, sizeof(eth) - 1);
        break;
    }
    closedir(dir);
    /* 未找到有效的 eth 设备名 */
    if (eth[0] == '\0') {
        return -1;
    }

    /* getifaddrs 查 IP */
    struct ifaddrs *ifaddr = NULL;
    if (getifaddrs(&ifaddr) == -1) {
        return -1;
    }

    int found = -1;
    for (struct ifaddrs *ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr == NULL || ifa->ifa_name == NULL) {
            continue;
        }
        if (strcmp(ifa->ifa_name, eth) != 0) {
            continue;
        }
        if (ifa->ifa_addr->sa_family != AF_INET) {
            continue;
        }
        struct sockaddr_in *sin = (struct sockaddr_in *)ifa->ifa_addr;
        if (inet_ntop(AF_INET, &sin->sin_addr, ip, (socklen_t)ipLen) != NULL) {
            found = 0;
            break;
        }
    }
    freeifaddrs(ifaddr);
    return found;
}

/**
 * 轮询匹配算法：将 NIC 均匀分配给 NPU。
 *
 * 输入：
 *   - phyId：本进程绑定的 NPU 物理 ID
 *   - info：XML 解析结果（含亲和分组）
 *   - outHca/outLen：输出缓冲区，接收匹配到的 HCA 名
 *
 * 算法：
 *   1. 获取本机所有 NPU 的 phyId（0,1,2,...）
 *   2. 对每颗 NPU（按 phyId 升序），从上次分到的 NIC 的下一张开始轮询
 *   3. 找到与当前 NPU 亲和（同一 PCIe/UB 分组）的 NIC 就分配给它
 *   4. 更新游标 cur，确保下一颗 NPU 不会分到同一张 NIC
 *   5. 所有进程独立运行，输入相同（所有 NPU + 所有 NIC + 同一份 XML），
 *      输出一致，无需跨进程同步。
 *
 * 这样在多对多亲和（如 4×NPU 2×NIC 全连接）场景下，
 * NIC 会被均匀分配：NPU0↔NIC0, NPU1↔NIC1, NPU2↔NIC0, NPU3↔NIC1
 */

static int RoundRobinMatch(unsigned int phyId, const XmlInfo *info,
                           char *outHca, size_t outLen)
{
    unsigned int phyIds[MAX_NPU_COUNT];
    unsigned int npuCount = 0;
    if (GetAllNpuPhyIds(phyIds, &npuCount) != 0) {
        return -1;
    }

    /* 按 phyId 升序（phyIds 本身就是 0,1,2,...） */
    unsigned int nicCount = info->nicCount;
    if (nicCount == 0) {
        return -1;
    }
    unsigned int groupCount = info->groupCount;

    /* 快照每组的 NPU/NIC 计数到局部数组 */
    const AffinityGroup *groups = info->groups;
    unsigned int groupNpuCnt[MAX_GROUP_CNT];
    unsigned int groupNicCnt[MAX_GROUP_CNT];
    for (unsigned int g = 0; g < groupCount; g++) {
        groupNpuCnt[g] = groups[g].npuCnt;
        groupNicCnt[g] = groups[g].nicCnt;
    }

    char assignment[MAX_NPU_COUNT][MAX_NAME_LEN];
    (void)memset_s(assignment, sizeof(assignment), 0, sizeof(assignment));

    unsigned int cur = 0;
    for (unsigned int i = 0; i < npuCount; i++) {
        unsigned int npuId = phyIds[i];

        for (unsigned int j = cur; j < cur + nicCount; j++) {
            unsigned int nicIdx = j % nicCount;

            /* 检查亲和性：NPU 和 NIC 是否在同一分组 */
            bool affined = false;
            for (unsigned int g = 0; g < groupCount; g++) {
                bool hasNpu = false;
                bool hasNic = false;
                for (unsigned int ni = 0; ni < groupNpuCnt[g]; ni++) {
                    if (groups[g].npuIds[ni] == npuId) {
                        hasNpu = true;
                        break;
                    }
                }
                for (unsigned int ni = 0; ni < groupNicCnt[g]; ni++) {
                    if (groups[g].nicIdx[ni] == nicIdx) {
                        hasNic = true;
                        break;
                    }
                }
                if (hasNpu && hasNic) {
                    affined = true;
                    fprintf(stderr, "  MATCH: npu[%u] <-> nic[%s] (group %u, nicIdx %u)\n",
                            npuId, info->nicNames[nicIdx], g, nicIdx);
                    break;
                }
            }

            if (affined && npuId < MAX_NPU_COUNT && nicIdx < MAX_HCA_COUNT) {
                (void)strcpy_s(assignment[npuId], sizeof(assignment[0]),
                               info->nicNames[nicIdx]);
                cur = (j + 1) % nicCount;
                break;
            }
        }
        if (assignment[npuId][0] == '\0') {
            fprintf(stderr, "  NO MATCH: npu[%u] has no affined NIC\n", npuId);
        }
    }
    fprintf(stderr, "  target npuId=%u assigned NIC=[%s]\n", phyId, assignment[phyId]);

    if (phyId < MAX_NPU_COUNT && assignment[phyId][0] != '\0') {
        return strcpy_s(outHca, outLen, assignment[phyId]);
    }
    return -1;
}

/**
 * 对外接口：从 XML 获取指定 NPU 的 RoCE IP。
 *
 * 调用链路：
 *   product_card.c / product_server.c / product_pod.c
 *     → GetRoceIpFromXml(npuId, ip, ipLen)
 *       → ParseXml(&info)           解析 XML → 亲和分组
 *       → RoundRobinMatch(npuId..)  轮询匹配 → HCA 名
 *       → HcaToIp(hca, ip, ipLen)   HCA → eth → IP
 *
 * @param npuId  NPU 物理 ID
 * @param ip     输出 IP 字符串缓冲区
 * @param ipLen  缓冲区大小
 * @return 0=成功, -1=失败
 */

int GetRoceIpFromXml(int npuId, char *ip, size_t ipLen)
{
    if (ip == NULL || ipLen == 0) {
        return -1;
    }

    XmlInfo info;
    (void)memset_s(&info, sizeof(info), 0, sizeof(info));
    if (ParseXml(&info) != 0) {
        return -1;
    }
    if (info.nicCount == 0) {
        return -1;
    }

    char hca[MAX_NAME_LEN] = {0};
    if (RoundRobinMatch((unsigned int)npuId, &info, hca, sizeof(hca)) != 0) {
        fprintf(stderr, "[GetRoceIpFromXml] npuId[%d] no NIC matched\n", npuId);
        return -1;
    }

    if (HcaToIp(hca, ip, ipLen) != 0) {
        fprintf(stderr, "[GetRoceIpFromXml] npuId[%d] hca[%s] no IP\n", npuId, hca);
        return -1;
    }

    fprintf(stderr, "[GetRoceIpFromXml] npuId[%d] -> hca[%s] -> ip[%s]\n", npuId, hca, ip);
    return 0;
}
