/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * @brief 将 topo_xml.c 纳入 C++ 编译单元并暴露内部函数给测试。
 *
 * 编译为 C++ 使 log.h 中的 <iostream> / namespace Hccl 正常生效。
 * extern "C" 包装函数让 ut_topo_xml.cc 可以通过 C 符号链接调用。
 *
 * topo_xml.c 不从 all_source_code 编译（避免重复定义），
 * 所有符号由本文件提供。
 */

/* 测试路径覆盖 — 可写目录 */
#define XML_PATH "/tmp/ut_virtualTopology.xml"

/* log.h 在 namespace Hccl 中声明类型/常量，宏展开需要 using */
namespace Hccl {}  /* 前向声明 namespace（log.h 中会 reopen） */
using namespace Hccl;

#include "topo_xml.c"

/* ═══════════════════════════════════════════════
 *  测试包装函数 — 暴露内部 static 函数
 * ═══════════════════════════════════════════════ */

extern "C" {

int TestWrapper_ParseXml(void *info)
{
    return ParseXml((XmlInfo *)info);
}

unsigned int TestWrapper_BuildNpuBdfTable(char bdfs[64][64])
{
    return BuildNpuBdfTable(bdfs);
}

int TestWrapper_RoundRobinMatch(unsigned int phyId, const void *info, char *outHca, size_t outLen)
{
    return RoundRobinMatch(phyId, (const XmlInfo *)info, outHca, outLen);
}

int TestWrapper_HcaToIp(const char *hca, char *ip, size_t ipLen)
{
    return HcaToIp(hca, ip, ipLen);
}

void TestWrapper_BuildSimpleXmlInfo(void *info, unsigned int nicCnt, unsigned int npuCnt)
{
    XmlInfo *xinfo = (XmlInfo *)info;
    (void)memset_s(xinfo, sizeof(*xinfo), 0, sizeof(*xinfo));
    for (unsigned int i = 0; i < nicCnt && i < MAX_HCA_COUNT; i++) {
        (void)sprintf_s(xinfo->nicNames[i], MAX_NAME_LEN, "hrn5_%u", i);
    }
    xinfo->nicCount = nicCnt;
    xinfo->groupCount = 1;
    for (unsigned int i = 0; i < npuCnt && i < MAX_NPU_COUNT; i++) {
        xinfo->groups[0].npuIds[i] = i;
    }
    xinfo->groups[0].npuCnt = npuCnt;
    for (unsigned int i = 0; i < nicCnt && i < MAX_HCA_COUNT; i++) {
        xinfo->groups[0].nicIdx[i] = i;
    }
    xinfo->groups[0].nicCnt = nicCnt;
}

unsigned int TestWrapper_GetGroupCount(const void *info)
{
    return ((const XmlInfo *)info)->groupCount;
}

unsigned int TestWrapper_GetNicCount(const void *info)
{
    return ((const XmlInfo *)info)->nicCount;
}

const char *TestWrapper_GetNicName(const void *info, unsigned int idx)
{
    if (idx >= ((const XmlInfo *)info)->nicCount) return NULL;
    return ((const XmlInfo *)info)->nicNames[idx];
}

unsigned int TestWrapper_GetGroupNpuCnt(const void *info, unsigned int groupIdx)
{
    if (groupIdx >= ((const XmlInfo *)info)->groupCount) return 0;
    return ((const XmlInfo *)info)->groups[groupIdx].npuCnt;
}

unsigned int TestWrapper_GetGroupNicCnt(const void *info, unsigned int groupIdx)
{
    if (groupIdx >= ((const XmlInfo *)info)->groupCount) return 0;
    return ((const XmlInfo *)info)->groups[groupIdx].nicCnt;
}

}  /* extern "C" */
