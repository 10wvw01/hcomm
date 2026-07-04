/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

/* 测试路径覆盖 */
#define XML_PATH "/tmp/ut_virtualTopology.xml"

/* log.h 中 constexpr/函数在 namespace Hccl 内，宏展开需要 using */
namespace Hccl {
}
using namespace Hccl;

/* 包含两个源文件，使所有 static 函数在当前编译单元可见 */
#include "xml_parser.c"
#include "npu_nic_affinity.c"

/* 测试包装函数 — 暴露内部 static 函数 */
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
    for (unsigned int i = 0; i < nicCnt && i < MAX_HCA_COUNT; i++)
        (void)sprintf_s(xinfo->nicNames[i], MAX_NAME_LEN, "hrn5_%u", i);
    xinfo->nicCount = nicCnt;
    xinfo->groupCount = 1;
    for (unsigned int i = 0; i < npuCnt && i < MAX_NPU_COUNT; i++)
        xinfo->groups[0].npuIds[i] = i;
    xinfo->groups[0].npuCnt = npuCnt;
    for (unsigned int i = 0; i < nicCnt && i < MAX_HCA_COUNT; i++)
        xinfo->groups[0].nicIdx[i] = i;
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
    if (idx >= ((const XmlInfo *)info)->nicCount) {
        return NULL;
    }
    return ((const XmlInfo *)info)->nicNames[idx];
}

unsigned int TestWrapper_GetGroupNpuCnt(const void *info, unsigned int groupIdx)
{
    if (groupIdx >= ((const XmlInfo *)info)->groupCount) {
        return 0;
    }
    return ((const XmlInfo *)info)->groups[groupIdx].npuCnt;
}

unsigned int TestWrapper_GetGroupNicCnt(const void *info, unsigned int groupIdx)
{
    if (groupIdx >= ((const XmlInfo *)info)->groupCount) {
        return 0;
    }
    return ((const XmlInfo *)info)->groups[groupIdx].nicCnt;
}

} /* extern "C" */
