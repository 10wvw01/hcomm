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
#include <dirent.h>
#include <ifaddrs.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <sys/socket.h>

#include "hal.h"
#include "securec.h"

/* ───────── 常量 ───────── */
#ifndef XML_PATH
#define XML_PATH "/var/run/ascend-topologyd/virtualTopology.xml"
#endif
#ifndef HCA_NET_PATH_TEMPLATE
#define HCA_NET_PATH_TEMPLATE "/sys/class/infiniband/%s/device/net"
#endif
#define MAX_PATH_LEN 512
#define MAX_GROUP_CNT 16
#define MAX_HCA_COUNT 64
#define MAX_NAME_LEN 64
#define MAX_IP_STR_LEN 48

/* ───────── 业务结构 ───────── */
typedef struct {
    int npuIds[MAX_NPU_COUNT];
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

/* ─── 硬件枚举 ─── */

static void BuildNpuBdfTable(char bdfs[MAX_NPU_COUNT][MAX_NAME_LEN])
{
    int npuCnt = hal_get_npu_count();
    if (npuCnt <= 0) {
        return;
    }
    if (npuCnt > (int)MAX_NPU_COUNT) {
        npuCnt = (int)MAX_NPU_COUNT;
    }
    for (int phyId = 0; phyId < npuCnt; phyId++) {
        struct dcmi_pcie_info_all pcieInfo;
        if (hal_get_device_pcie_info(phyId, &pcieInfo) == 0) {
            (void)sprintf_s(bdfs[phyId], MAX_NAME_LEN, "%04x:%02x:%02x.%x", pcieInfo.domain, pcieInfo.bdf_busid,
                pcieInfo.bdf_deviceid, pcieInfo.bdf_funcid);
        } else {
            bdfs[phyId][0] = '\0';
        }
    }
}

/* ─── 亲和分组构建 ─── */

static void TryAddNpuByBdf(const TagEntry *e, unsigned int curGroupIdx,
    const char npuBdfs[MAX_NPU_COUNT][MAX_NAME_LEN], XmlInfo *info)
{
    const char *busId = TagFindAttr(e, "busid");
    if (busId == NULL || busId[0] == '\0') {
        return;
    }
    if (curGroupIdx >= MAX_GROUP_CNT) {
        return;
    }
    int npuCnt = hal_get_npu_count();
    unsigned int count = (npuCnt <= 0) ? 0 : (unsigned int)npuCnt;
    if (count > MAX_NPU_COUNT) {
        count = MAX_NPU_COUNT;
    }
    for (unsigned int k = 0; k < count; k++) {
        if (npuBdfs[k][0] == '\0') {
            continue;
        }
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

/* ─── 分组上下文，降低标签处理器的参数传递 ─── */
typedef struct {
    const char (*npuBdfs)[MAX_NAME_LEN];
    XmlInfo *info;
    unsigned int *curGroupIdx;
    unsigned int *groupCount;
    unsigned int *nicCount;
    bool *inGroup;
    int *containerDepth;
} GroupCtx;

static void GroupEnterOrSkip(GroupCtx *ctx, int depth)
{
    if (*ctx->inGroup && depth <= *ctx->containerDepth) {
        *ctx->inGroup = false;
    }
    if (!*ctx->inGroup && *ctx->groupCount < MAX_GROUP_CNT) {
        *ctx->curGroupIdx = *ctx->groupCount;
        (*ctx->groupCount)++;
        *ctx->containerDepth = depth;
        *ctx->inGroup = true;
    }
}

static void HandlePciTag(const TagEntry *e, GroupCtx *ctx)
{
    if (!e->isSelfClose) {
        GroupEnterOrSkip(ctx, e->depth);
        if (*ctx->inGroup) {
            TryAddNpuByBdf(e, *ctx->curGroupIdx, ctx->npuBdfs, ctx->info);
        }
        return;
    }
    if (*ctx->inGroup) {
        TryAddNpuByBdf(e, *ctx->curGroupIdx, ctx->npuBdfs, ctx->info);
    }
}

static void HandleUbTag(const TagEntry *e, GroupCtx *ctx)
{
    if (!e->isSelfClose) {
        GroupEnterOrSkip(ctx, e->depth);
    }
}

static void HandleNpuTag(const TagEntry *e, GroupCtx *ctx)
{
    if (!*ctx->inGroup) {
        return;
    }
    const char *chipId = TagFindAttr(e, "chipphyid");
    if (chipId == NULL) {
        return;
    }
    int phyId = atoi(chipId);
    if (phyId < 0 || phyId >= (int)MAX_NPU_COUNT) {
        return;
    }
    /* 跳过当前进程不可见的设备 */
    int userDevId = -1;
    if (hal_get_userdevid_by_phyid(phyId, &userDevId) != 0) {
        return;
    }
    XmlInfo *info = ctx->info;
    if (info == NULL) {
        return;
    }
    unsigned int gIdx = *ctx->curGroupIdx;
    if (gIdx >= MAX_GROUP_CNT) {
        return;
    }
    AffinityGroup *group = &info->groups[gIdx];
    unsigned int n = group->npuCnt;
    if (n < MAX_NPU_COUNT) {
        group->npuIds[n] = phyId;
        group->npuCnt = n + 1;
    }
}

static void HandleNetTag(const TagEntry *e, GroupCtx *ctx)
{
    if (!*ctx->inGroup) {
        return;
    }
    const char *name = TagFindAttr(e, "name");
    if (name == NULL) {
        return;
    }
    XmlInfo *info = ctx->info;
    if (info == NULL) {
        return;
    }
    /* 去重：同名 NIC 只保留一个 nicIdx，所有引用它的组共用同一索引 */
    unsigned int curCnt = *ctx->nicCount;
    unsigned int nicIdx = 0;
    for (; nicIdx < curCnt; nicIdx++) {
        if (strcmp(info->nicNames[nicIdx], name) == 0) {
            break;
        }
    }
    if (nicIdx >= curCnt) {
        if (nicIdx >= MAX_HCA_COUNT) {
            return;
        }
        if (strcpy_s(info->nicNames[nicIdx], sizeof(info->nicNames[0]), name) != 0) {
            return;
        }
        (*ctx->nicCount)++;
    }
    unsigned int gIdx = *ctx->curGroupIdx;
    if (gIdx >= MAX_GROUP_CNT) {
        return;
    }
    AffinityGroup *group = &info->groups[gIdx];
    unsigned int g = group->nicCnt;
    if (g < MAX_HCA_COUNT) {
        group->nicIdx[g] = nicIdx;
        group->nicCnt = g + 1;
    }
}

static int BuildAffinityGroups(const TagEntry *tags, unsigned int tagCount, XmlInfo *info)
{
    char npuBdfs[MAX_NPU_COUNT][MAX_NAME_LEN] = {{0}};
    BuildNpuBdfTable(npuBdfs);
    memset_s(info, sizeof(*info), 0, sizeof(*info));

    unsigned int curGroupIdx = 0;
    unsigned int groupCount = 0;
    unsigned int nicCount = 0;
    bool inGroup = false;
    int containerDepth = -1;

    GroupCtx ctx = {
        .npuBdfs = (const char (*)[MAX_NAME_LEN])npuBdfs,
        .info = info,
        .curGroupIdx = &curGroupIdx,
        .groupCount = &groupCount,
        .nicCount = &nicCount,
        .inGroup = &inGroup,
        .containerDepth = &containerDepth,
    };

    for (unsigned int i = 0; i < tagCount; i++) {
        const TagEntry *e = &tags[i];

        if (TagIs(e, "pci")) {
            HandlePciTag(e, &ctx);
            continue;
        }
        if (TagIs(e, "ub")) {
            HandleUbTag(e, &ctx);
            continue;
        }
        if (TagIs(e, "npu")) {
            HandleNpuTag(e, &ctx);
            continue;
        }
        if (TagIs(e, "net")) {
            HandleNetTag(e, &ctx);
            continue;
        }
    }

    info->groupCount = groupCount;
    info->nicCount = nicCount;

    if (nicCount == 0) {
        return -1;
    }
    return 0;
}

/* ─── 合成：ParseXml = ParseXmlTags + BuildAffinityGroups ─── */

static int ParseXml(XmlInfo *info)
{
    TagEntry tags[MAX_TAG_ENTRIES];
    unsigned int tagCount = 0;
    if (ParseXmlTags(XML_PATH, tags, &tagCount, MAX_TAG_ENTRIES) != 0) {
        return -1;
    }
    return BuildAffinityGroups(tags, tagCount, info);
}

/* ─── 亲和性查询 ─── */

/* 检查 nicIdx 是否与 npuId 在同一个亲和组中 */
static bool IsNicAffinedToNpu(int npuId, unsigned int nicIdx,
    const AffinityGroup *groups, unsigned int groupCount)
{
    if (groupCount > MAX_GROUP_CNT) {
        groupCount = MAX_GROUP_CNT;
    }
    for (unsigned int g = 0; g < groupCount; g++) {
        unsigned int npuCnt = groups[g].npuCnt;
        unsigned int nicCnt = groups[g].nicCnt;
        if (npuCnt > MAX_NPU_COUNT) {
            npuCnt = MAX_NPU_COUNT;
        }
        if (nicCnt > MAX_HCA_COUNT) {
            nicCnt = MAX_HCA_COUNT;
        }
        bool hasNpu = false;
        bool hasNic = false;
        for (unsigned int ni = 0; ni < npuCnt; ni++) {
            if (groups[g].npuIds[ni] == npuId) {
                hasNpu = true;
                break;
            }
        }
        for (unsigned int ni = 0; ni < nicCnt; ni++) {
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

/* ─── 轮询分发全量 NPU 的 RoCE IP ─── */

static int DispatchIpsRoundRobin(int phyId, const XmlInfo *info,
                            const bool *nicValid,
                            const char nicIps[][MAX_IP_STR_LEN],
                            char *outIp, size_t outLen)
{
    if (phyId < 0) {
        return -1;
    }
    int npuCount = hal_get_npu_count();
    if (npuCount <= 0 || npuCount > (int)MAX_NPU_COUNT) {
        return -1;
    }
    unsigned int nicCount = info->nicCount;
    if (nicCount == 0) {
        return -1;
    }
    const AffinityGroup *groups = info->groups;
    unsigned int groupCount = info->groupCount;

    char assignment[MAX_NPU_COUNT][MAX_IP_STR_LEN];
    (void)memset_s(assignment, sizeof(assignment), 0, sizeof(assignment));

    unsigned int cur = 0;
    for (int npuId = 0; npuId < npuCount; npuId++) {
        for (unsigned int j = cur; j < cur + nicCount; j++) {
            unsigned int nicIdx = j % nicCount;
            if (!nicValid[nicIdx]) {
                continue;
            }
            if (IsNicAffinedToNpu(npuId, nicIdx, groups, groupCount)) {
                (void)strcpy_s(assignment[npuId], sizeof(assignment[0]), nicIps[nicIdx]);
                cur = (j + 1) % nicCount;
                break;
            }
        }
    }

    if (phyId < (int)MAX_NPU_COUNT && assignment[phyId][0] != '\0') {
        return strcpy_s(outIp, outLen, assignment[phyId]);
    }
    return -1;
}

/* ─── 名称 → IP 转换 ─── */

/* 直接以 eth 名查 IP */
static int EthToIp(const char *eth, char *ip, size_t ipLen)
{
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

/* 以 HCA 名查 IP：/sys/class/infiniband/<hca>/device/net/<eth> */
static int HcaToIp(const char *hca, char *ip, size_t ipLen)
{
    char netPath[MAX_PATH_LEN];
    if (sprintf_s(netPath, sizeof(netPath), HCA_NET_PATH_TEMPLATE, hca) < 0) {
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
        (void)strncpy_s(eth, sizeof(eth), entry->d_name, sizeof(eth) - 1);
        break;
    }
    closedir(dir);
    if (eth[0] == '\0') {
        return -1;
    }
    return EthToIp(eth, ip, ipLen);
}

/* name 可能是 eth 名或 HCA 名：先尝试 eth，再尝试 HCA */
static int NameToIp(const char *name, char *ip, size_t ipLen)
{
    if (EthToIp(name, ip, ipLen) == 0) {
        return 0;
    }
    return HcaToIp(name, ip, ipLen);
}

/* ─── 预解析全部 NIC 的 IP → 调用轮询分发 → 直接出 IP ─── */

static int AllocNpuRoceIp(int npuId, const XmlInfo *info, char *ip, size_t ipLen)
{
    char nicIps[MAX_HCA_COUNT][MAX_IP_STR_LEN] = {{0}};
    bool nicValid[MAX_HCA_COUNT] = {false};
    for (unsigned int i = 0; i < info->nicCount; i++) {
        if (NameToIp(info->nicNames[i], nicIps[i], sizeof(nicIps[i])) == 0) {
            nicValid[i] = true;
        }
    }
    return DispatchIpsRoundRobin(npuId, info, nicValid, nicIps, ip, ipLen);
}

/* ─── 对外接口 ─── */

int GetRoceIpFromXml(int npuId, char *ip, size_t ipLen)
{
    if (ip == NULL || ipLen == 0 || npuId < 0) {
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
    return AllocNpuRoceIp(npuId, &info, ip, ipLen);
}
