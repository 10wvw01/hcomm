/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * @file xml_parser.h
 * @brief XML 标签解析器 — 纯语法层，不涉及任何业务语义
 */

#ifndef XML_PARSER_H
#define XML_PARSER_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ─── 标签类型枚举 ─── */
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

/* ─── 单条标签解析结果 ─── */
typedef struct {
    XmlTag    type;
    bool      isSelfClose;
    int       depth;           /* 嵌套深度（开标签+1，闭标签-1） */
    /* 已提取的属性（未提取的属性不丢失，但本层不关心） */
    char      busId[64];
    char      chipphyid[64];
    char      netName[64];
} TagEntry;

#define MAX_TAG_ENTRIES 1024

/**
 * 解析 XML 文件，提取所有标签到 TagEntry 数组。
 * @param xmlPath  XML 文件路径
 * @param tags    输出数组
 * @param tagCount 输出标签数
 * @param maxTags 数组容量
 * @return 0=成功, -1=失败
 */
int ParseXmlTags(const char *xmlPath, TagEntry *tags, int *tagCount, int maxTags);

#ifdef __cplusplus
}
#endif

#endif /* XML_PARSER_H */
