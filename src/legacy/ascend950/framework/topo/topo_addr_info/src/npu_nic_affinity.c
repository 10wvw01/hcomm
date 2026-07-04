/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "npu_nic_affinity.h"
#include "xml_parser.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <sys/socket.h>
#include <sys/stat.h>

#include "hal.h"
#include "securec.h"

/* ───────── 常量 ───────── */
#ifndef XML_PATH
#define XML_PATH "/var/run/ascend-topologyd/virtualTopology.xml"
#endif
#define MAX_PATH_LEN 512
#define MAX_GROUP_CNT 16
#define MAX_HCA_COUNT 64
#define MAX_NAME_LEN 64

/* ───────── 业务结构 ───────── */
typedef struct {
    unsigned int npuIds[MAX_NPU_COUNT];
    unsigned int npuCnt;
    unsigned int nicIdx[MAX_HCA_COUNT];
    unsigned int nicCnt;
} AffinityGroup;

typedef struct {
    char nicNames[MAX_HCA_COUNT][MAX_NAME_LEN];
    unsigned int nicCount;
    AffinityGroup groups[MAX_GROUP_CNT];
    unsigned int groupCount;
} XmlInfo;

static bool TagIs(const TagEntry *e, const char *name)
{
    return strcmp(e->tagName, name) == 0;
}

/* ══════════════════════════════════════════════════════════════
 *  硬件枚举
 * ══════════════════════════════════════════════════════════════ */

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
            if (sprintf_s(bdfs[phyId], MAX_NAME_LEN, "%04x:%02x:%02x.%x", pcieInfo.domain, pcieInfo.bdf_busid,
                    pcieInfo.bdf_deviceid, pcieInfo.bdf_funcid)
                < 0) {
                bdfs[phyId][0] = '\0';
            }
            count++;
        } else {
            bdfs[phyId][0] = '\0';
        }
    }
    return count;
}

/* ══════════════════════════════════════════════════════════════
 *  亲和分组构建
 * ══════════════════════════════════════════════════════════════ */

static void TryAddNpuByBdf(const TagEntry *e, unsigned int curGroupIdx, const char npuBdfs[MAX_NPU_COUNT][MAX_NAME_LEN],
    unsigned int npuBdfCount, XmlInfo *info)
{
    const char *busId = TagFindAttr(e, "busid");
    if (busId == NULL) {
        return;
    }
    for (unsigned int k = 0; k < npuBdfCount; k++) {
        if (strcmp(busId, npuBdfs[k]) == 0) {
            unsigned int n = info->groups[curGroupIdx].npuCnt;
            if (n < MAX_NPU_COUNT) {
                info->groups[curGroupIdx].npuIds[n] = k;
                info->groups[curGroupIdx].npuCnt = n + 1;
            }
            break;
        }
    }
}

/* 检查容器边界，必要时关闭当前组并创建新组 */
static void HandleContainer(
    const TagEntry *e, bool *inGroup, unsigned int *curGroupIdx, unsigned int *groupCount, int *containerDepth)
{
    if (*inGroup && e->depth <= *containerDepth) {
        *inGroup = false;
    }
    if (!(*inGroup)) {
        if (*groupCount < MAX_GROUP_CNT) {
            *curGroupIdx = *groupCount;
            (*groupCount)++;
            *containerDepth = e->depth;
            *inGroup = true;
        }
    }
}

static int BuildAffinityGroups(const TagEntry *tags, unsigned int tagCount, XmlInfo *info)
{
    char npuBdfs[MAX_NPU_COUNT][MAX_NAME_LEN];
    unsigned int npuBdfCount = BuildNpuBdfTable(npuBdfs);
    memset_s(info, sizeof(*info), 0, sizeof(*info));

    unsigned int curGroupIdx = 0;
    unsigned int groupCount = 0;
    unsigned int nicCount = 0;
    bool inGroup = false;
    int containerDepth = -1;

    for (unsigned int i = 0; i < tagCount; i++) {
        const TagEntry *e = &tags[i];

        if (TagIs(e, "pci")) {
            if (e->isSelfClose) {
                if (inGroup) {
                    TryAddNpuByBdf(e, curGroupIdx, npuBdfs, npuBdfCount, info);
                }
                continue;
            }
            HandleContainer(e, &inGroup, &curGroupIdx, &groupCount, &containerDepth);
            if (inGroup) {
                TryAddNpuByBdf(e, curGroupIdx, npuBdfs, npuBdfCount, info);
            }
            continue;
        }

        if (TagIs(e, "ub")) {
            if (!e->isSelfClose) {
                HandleContainer(e, &inGroup, &curGroupIdx, &groupCount, &containerDepth);
            }
            continue;
        }

        if (TagIs(e, "npu") && inGroup) {
            const char *chipId = TagFindAttr(e, "chipphyid");
            if (chipId != NULL) {
                int phyId = atoi(chipId);
                if (phyId >= 0 && (unsigned int)phyId < MAX_NPU_COUNT) {
                    unsigned int n = info->groups[curGroupIdx].npuCnt;
                    if (n < MAX_NPU_COUNT) {
                        info->groups[curGroupIdx].npuIds[n] = (unsigned int)phyId;
                        info->groups[curGroupIdx].npuCnt = n + 1;
                    }
                }
            }
            continue;
        }

        if (TagIs(e, "net") && inGroup) {
            const char *name = TagFindAttr(e, "name");
            if (name != NULL && nicCount < MAX_HCA_COUNT) {
                if (strcpy_s(info->nicNames[nicCount], sizeof(info->nicNames[0]), name) != 0) {
                    continue;
                }
                unsigned int g = info->groups[curGroupIdx].nicCnt;
                if (g < MAX_HCA_COUNT) {
                    info->groups[curGroupIdx].nicIdx[g] = nicCount;
                    info->groups[curGroupIdx].nicCnt = g + 1;
                }
                nicCount++;
            }
            continue;
        }
    }

    info->groupCount = groupCount;
    info->nicCount = nicCount;
    return (nicCount == 0) ? -1 : 0;
}

/* ───────── 合成：ParseXml = ParseXmlTags + BuildAffinityGroups ───────── */

static int ParseXml(XmlInfo *info)
{
    TagEntry tags[MAX_TAG_ENTRIES];
    unsigned int tagCount = 0;
    if (ParseXmlTags(XML_PATH, tags, &tagCount, MAX_TAG_ENTRIES) != 0) {
        return -1;
    }
    return BuildAffinityGroups(tags, tagCount, info);
}

/* ───────── 轮询匹配 ───────── */

/* 检查 NPU 与 NIC 是否在同一亲和组内 */
static bool IsAffined(unsigned int npuId, unsigned int nicIdx, const AffinityGroup *groups, unsigned int groupCount,
    const unsigned int *groupNpuCnt, const unsigned int *groupNicCnt)
{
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
            return true;
        }
    }
    return false;
}

static int RoundRobinMatch(unsigned int phyId, const XmlInfo *info, char *outHca, size_t outLen)
{
    unsigned int npuCount = hal_get_npu_count();
    if (npuCount == 0 || npuCount > MAX_NPU_COUNT) {
        return -1;
    }
    unsigned int nicCount = info->nicCount;
    if (nicCount == 0) {
        return -1;
    }
    const AffinityGroup *groups = info->groups;
    unsigned int groupCount = info->groupCount;

    unsigned int groupNpuCnt[MAX_GROUP_CNT];
    unsigned int groupNicCnt[MAX_GROUP_CNT];
    for (unsigned int g = 0; g < groupCount; g++) {
        groupNpuCnt[g] = groups[g].npuCnt;
        groupNicCnt[g] = groups[g].nicCnt;
    }

    char assignment[MAX_NPU_COUNT][MAX_NAME_LEN];
    if (memset_s(assignment, sizeof(assignment), 0, sizeof(assignment)) != 0) {
        return -1;
    }

    unsigned int cur = 0;
    for (unsigned int npuId = 0; npuId < npuCount; npuId++) {
        for (unsigned int j = cur; j < cur + nicCount; j++) {
            unsigned int nicIdx = j % nicCount;
            if (IsAffined(npuId, nicIdx, groups, groupCount, groupNpuCnt, groupNicCnt)) {
                if (strcpy_s(assignment[npuId], sizeof(assignment[0]), info->nicNames[nicIdx]) != 0) {
                    return -1;
                }
                cur = (j + 1) % nicCount;
                break;
            }
        }
    }

    if (phyId < MAX_NPU_COUNT && assignment[phyId][0] != '\0') {
        return strcpy_s(outHca, outLen, assignment[phyId]);
    }
    return -1;
}

/* ───────── HCA→IP 转换 ───────── */

static int HcaToIp(const char *hca, char *ip, size_t ipLen)
{
    char netPath[MAX_PATH_LEN];
    if (sprintf_s(netPath, sizeof(netPath), "/sys/class/infiniband/%s/device/net", hca) < 0) {
        return -1;
    }
    DIR *dir = opendir(netPath);
    if (dir == NULL) {
        return -1;
    }
    char eth[MAX_NAME_LEN] = {0};
    struct dirent *entry = NULL;
    while ((entry = readdir(dir)) != NULL) {
        if (entry->d_name[0] == '.') {
            continue;
        }
        if (strncpy_s(eth, sizeof(eth), entry->d_name, sizeof(eth) - 1) != 0) {
            break;
        }
        break;
    }
    closedir(dir);
    if (eth[0] == '\0') {
        return -1;
    }
    struct ifaddrs *ifaddr = NULL;
    if (getifaddrs(&ifaddr) == -1) {
        return -1;
    }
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
            freeifaddrs(ifaddr);
            return 0;
        }
    }
    freeifaddrs(ifaddr);
    return -1;
}

/* ───────── 对外接口 ───────── */

int GetRoceIpFromXml(int npuId, char *ip, size_t ipLen)
{
    if (ip == NULL || ipLen == 0) {
        return -1;
    }
    XmlInfo info;
    if (memset_s(&info, sizeof(info), 0, sizeof(info)) != 0) {
        return -1;
    }
    if (ParseXml(&info) != 0) {
        return -1;
    }
    if (info.nicCount == 0) {
        return -1;
    }
    char hca[MAX_NAME_LEN] = {0};
    if (RoundRobinMatch((unsigned int)npuId, &info, hca, sizeof(hca)) != 0) {
        return -1;
    }
    if (HcaToIp(hca, ip, ipLen) != 0) {
        return -1;
    }
    return 0;
}
