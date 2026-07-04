/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "xml_parser.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "securec.h"

#define MAX_LINE_LEN 4096

/* ─── 工具函数 ─── */

static bool IsSelfClose(const char *tag)
{
    size_t n = strlen(tag);
    while (n > 0 && (tag[n - 1] == '\n' || tag[n - 1] == '\r')) {
        n--;
    }
    return n >= 2 && tag[n - 2] == '/';
}

static void GetTagName(const char *tag, char *name, size_t len)
{
    if (name == NULL || len == 0) {
        return;
    }
    const char *p = tag + 1;
    if (*p == '/') {
        p++;
    }
    const char *start = p;
    while (*p != '\0' && *p != ' ' && *p != '>' && *p != '/') {
        p++;
    }
    size_t n = (size_t)(p - start);
    if (n >= len) {
        n = len - 1;
    }
    (void)strncpy_s(name, len, start, n);
    name[n] = '\0';
}

static void ExtractAttrs(const char *tag, TagEntry *e)
{
    int ac = e->attrCount;
    const char *scan = tag;
    while (ac < MAX_ATTRS_PER_TAG) {
        scan = strchr(scan, ' ');
        if (scan == NULL) {
            break;
        }
        scan++;
        if (*scan == '\0') {
            break;
        }
        const char *eq = strchr(scan, '=');
        if (eq == NULL || eq <= scan) {
            break;
        }
        size_t nlen = (size_t)(eq - scan);
        if (nlen >= MAX_ATTR_NAME_LEN) {
            nlen = MAX_ATTR_NAME_LEN - 1;
        }
        (void)strncpy_s(e->attrs[ac].name, sizeof(e->attrs[ac].name), scan, nlen);

        const char *vq = strchr(eq, '\"');
        if (vq == NULL) {
            break;
        }
        vq++;
        const char *ve = strchr(vq, '\"');
        if (ve == NULL) {
            break;
        }
        size_t vlen = (size_t)(ve - vq);
        if (vlen >= MAX_ATTR_VAL_LEN) {
            vlen = MAX_ATTR_VAL_LEN - 1;
        }
        (void)strncpy_s(e->attrs[ac].value, sizeof(e->attrs[ac].value), vq, vlen);
        ac++;
        scan = ve + 1;
    }
    e->attrCount = ac;
}

/* ─── 核心解析函数 ─── */

int ParseXmlTags(const char *xmlPath, TagEntry *tags, unsigned int *tagCount, unsigned int maxTags)
{
    *tagCount = 0;

    FILE *fp = fopen(xmlPath, "rb");
    if (fp == NULL) {
        return -1;
    }

    struct stat st;
    if (fstat(fileno(fp), &st) != 0 || st.st_size == 0) {
        fclose(fp);
        return -1;
    }

    int dc = 0;
    unsigned int cnt = 0;
    char line[MAX_LINE_LEN];

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *t = line;
        while (*t != '\0') {
            while (*t != '\0' && isspace((unsigned char)*t)) {
                t++;
            }
            if (*t == '\0' || strncmp(t, "<!--", 4) == 0) {
                break;
            }

            char *tagEnd = strchr(t, '>');
            if (tagEnd == NULL) {
                break;
            }

            bool isClose = (t[0] == '<' && t[1] == '/');
            if (isClose) {
                /* 闭合标签：更新深度（不低于 0），不输出 TagEntry */
                if (dc > 0) {
                    dc--;
                }
                t = tagEnd + 1;
                continue;
            }

            if (t[0] == '<') {
                char name[MAX_TAG_NAME_LEN];
                GetTagName(t, name, sizeof(name));
                if (name[0] == '\0') {
                    t = tagEnd + 1;
                    continue;
                }

                bool selfClose = IsSelfClose(t);
                if (cnt < maxTags) {
                    TagEntry *e = &tags[cnt];
                    memset_s(e, sizeof(*e), 0, sizeof(*e));
                    (void)strcpy_s(e->tagName, sizeof(e->tagName), name);
                    e->isSelfClose = selfClose;
                    e->depth = dc;
                    ExtractAttrs(t, e);
                    cnt++;
                }

                if (!selfClose) {
                    dc++;
                }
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
