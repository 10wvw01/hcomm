/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "hccl_bin_handle_mgr.h"
#include <cstring>
#include "log.h"
#include "launch_aicpu.h"
#include "launch_device.h"

namespace hccl {

HcclResult HcclBinHandleMgr::HcclBinHandleInit()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (binHcclHandle_ != nullptr) {
        HCCL_DEBUG("[%s] HcclBin already Init", __func__);
        return HCCL_SUCCESS;
    }
    std::string hcclJsonPath;
    CHK_RET(GetKernelFilePath(hcclJsonPath));
    hcclJsonPath += "libscatter_aicpu_kernel.json";
    HCCL_DEBUG("[%s] HcclBinHandleInit", __func__);

    HcclResult ret
        = LoadBinaryFromFile(hcclJsonPath.c_str(), ACL_RT_BINARY_LOAD_OPT_CPU_KERNEL_MODE, 0, binHcclHandle_);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[%s]errNo[0x%016llx]load aicpu file fail, path[%s] optionType[%u] cpuKernelMode[%u].",
            __func__, ret, hcclJsonPath.c_str(), ACL_RT_BINARY_LOAD_OPT_CPU_KERNEL_MODE, 0),
        ret);

    HCCL_INFO("[%s]load aicpu file success, path[%s] optionType[%u] cpuKernelMode[%u].",
        __func__, hcclJsonPath.c_str(), ACL_RT_BINARY_LOAD_OPT_CPU_KERNEL_MODE, 0);
    return ret;
}

HcclResult HcclBinHandleMgr::GetHcclBinHandle(aclrtBinHandle &binHcclHandle)
{
    HCCL_DEBUG("[%s] GetHcclBinHandle", __func__);
    if (binHcclHandle_ == nullptr) {
        CHK_RET(HcclBinHandleInit());
    }
    binHcclHandle = binHcclHandle_;
    return HCCL_SUCCESS;
}

HcclResult HcclBinHandleMgr::HcclBinUnLoad()
{
    if (binHcclHandle_ == nullptr) {
        HCCL_RUN_WARNING("[%s] binHcclHandle is nullptr", __func__);
        return HCCL_SUCCESS;
    }

    HCCL_DEBUG("[%s]aclrtBinaryUnLoad binHcclHandle", __func__);
    aclError ret = aclrtBinaryUnLoad(binHcclHandle_);
    if (ret != 0) {
        HCCL_RUN_WARNING("[%s]aclrtBinaryUnLoad faild, aclRet[%d]", __func__, ret);
        return HCCL_E_INTERNAL;
    }
    binHcclHandle_ = nullptr;
    return HCCL_SUCCESS;
}

HcclBinHandleMgr::~HcclBinHandleMgr()
{
    if (binHcclHandle_ == nullptr) {
        return;
    }
    HcclBinUnLoad();
}
} // namespace hccl
