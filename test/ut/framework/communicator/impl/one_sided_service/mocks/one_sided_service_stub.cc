/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "one_sided_service_stub.h"
#include "hccl_comm_pub.h"
#include "hccl_one_sided_service.h"
#include <hccl/hccl_one_sided_services.h>

// HcclEnableMemAccessV2 在 hccl_llt 中是 weak 符号且无定义，提供 stub 定义避免调用时 crash
extern "C" HcclResult HcclEnableMemAccessV2(HcclComm comm, HcclMemDesc *remoteMemDesc, HcclMem *remoteMem)
{
    return HCCL_SUCCESS;
}

// 测试全局变量：由测试用例设置，控制各函数返回值
hccl::IHcclOneSidedService* g_testService = nullptr;
void* g_testCommV2 = nullptr;
bool g_testV2Support = false;
bool g_testV2SupportSet = false;

HcclResult hccl::hcclComm::GetOneSidedService(IHcclOneSidedService **service)
{
    *service = g_testService;
    return HCCL_SUCCESS;
}

void* hccl::hcclComm::GetCommunicatorV2()
{
    return g_testCommV2;
}

HcclResult hrtGetHcclV2Support(bool *isSupport)
{
    if (g_testV2SupportSet) {
        *isSupport = g_testV2Support;
        return HCCL_SUCCESS;
    }
    *isSupport = false;
    return HCCL_SUCCESS;
}

void hccl::HcclOneSidedService::EnableMemAccess(const HcclMemDesc &remoteMemDesc, HcclMem &remoteMem)
{
}
