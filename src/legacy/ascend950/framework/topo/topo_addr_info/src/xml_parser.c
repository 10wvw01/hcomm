/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * @file xml_parser.c
 * @brief XML 标签解析器 — 纯语法层
 *
 * 只做标签解析，不涉及任何业务语义。
 * 支持：自闭合/开闭配对/多标签同行/注释/属性提取
 */

#include "xml_parser.h"
#include "securec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>

/* ─── 行缓冲区 ─── */
#define MAX_LINE_LEN 4096

/* ─── 工具函数（static，不暴露） ─── */

static bool IsSelfClose(const char *tag)
{
    size_t n = strlen(tag);
    while (n > 0 && (tag[n - 1] == '\n' || tag[n - 1] == '\r')) n--;
    return n >= 2 && tag[n - 2] == '/';
}

static void GetTagName(const char *tag, char *name, size_t len)
{
    if (name == NULL || len == 0) return;
    const char *p = tag + 1;
    if (*p == '/') p++;
    const char *start = p;
    while (*p != '\0' && *p != ' ' && *p != '>' && *p != '/') p++;
    size_t n = (size_t)(p - start);
    if (n >= len) n = len - 1;
    (void)strncpy_s(name, len, start, n);
    name[n] = '\0';
}

static int GetAttr(const char *tag, const char *attr, char *val, size_t valLen)
{
    if (val == NULL || valLen == 0) return -1;
    char pat[64];
    if (sprintf_s(pat, sizeof(pat), "%s=\"", attr) < 0) return -1;
    const char *p = strstr(tag, pat);
    if (p == NULL) return -1;
    p += strlen(pat);
    const char *e = strchr(p, '\"');
    if (e == NULL) return -1;
    size_t n = (size_t)(e - p);
    if (n >= valLen) n = valLen - 1;
    (void)strncpy_s(val, valLen, p, n);
    val[n] = '\0';
    return 0;
}

static XmlTag ResolveTag(const char *name)
{
    if (strcmp(name, "system") == 0) return TAG_SYSTEM;
    if (strcmp(name, "cpu") == 0) return TAG_CPU;
    if (strcmp(name, "ub") == 0) return TAG_UB;
    if (strcmp(name, "pci") == 0) return TAG_PCI;
    if (strcmp(name, "nic") == 0) return TAG_NIC;
    if (strcmp(name, "net") == 0) return TAG_NET;
    if (strcmp(name, "npu") == 0) return TAG_NPU;
    return TAG_NONE;
}

/* ─── 核心解析函数 ─── */

int ParseXmlTags(const char *xmlPath, TagEntry *tags, int *tagCount, int maxTags)
{
    *tagCount = 0;

    FILE *fp = fopen(xmlPath, "rb");
    if (fp == NULL) return -1;

    struct stat st;
    if (fstat(fileno(fp), &st) != 0 || st.st_size == 0) {
        fclose(fp);
        return -1;
    }

    int dc = 0;
    int cnt = 0;
    char line[MAX_LINE_LEN];

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *t = line;
        while (*t != '\0') {
            while (*t != '\0' && isspace((unsigned char)*t)) t++;
            if (*t == '\0' || strncmp(t, "<!--", 4) == 0) break;

            char *tagEnd = strchr(t, '>');
            if (tagEnd == NULL) break;

            bool isClose = (t[0] == '<' && t[1] == '/');
            if (isClose) {
                /* 闭合标签：更新深度，不输出 TagEntry */
                char name[64];
                GetTagName(t, name, sizeof(name));
                XmlTag type = ResolveTag(name);
                (void)type;
                dc--;
                t = tagEnd + 1;
                continue;
            }

            if (t[0] == '<') {
                char name[64];
                GetTagName(t, name, sizeof(name));
                XmlTag type = ResolveTag(name);
                if (type == TAG_NONE) { t = tagEnd + 1; continue; }

                bool selfClose = IsSelfClose(t);
                if (cnt < maxTags) {
                    TagEntry *e = &tags[cnt];
                    memset_s(e, sizeof(*e), 0, sizeof(*e));
                    e->type = type;
                    e->isSelfClose = selfClose;
                    e->depth = dc;
                    if (type == TAG_PCI) GetAttr(t, "busid", e->busId, sizeof(e->busId));
                    if (type == TAG_NPU) GetAttr(t, "chipphyid", e->chipphyid, sizeof(e->chipphyid));
                    if (type == TAG_NET) GetAttr(t, "name", e->netName, sizeof(e->netName));
                    cnt++;
                }

                if (!selfClose) dc++;
                t = tagEnd + 1;
                continue;
            }
            break;
        }
    }

    fclose(fp);
    *tagCount = cnt;
    return (cnt > 0) ? 0 : -1;
}
