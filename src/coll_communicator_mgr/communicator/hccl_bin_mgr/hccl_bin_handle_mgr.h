/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef HCCL_BIN_HANDLE_MGR_H
#define HCCL_BIN_HANDLE_MGR_H

#include <mutex>
#include <string>
#include <hccl/hccl_types.h>
#include "acl/acl_rt.h"

namespace hccl {

class HcclBinHandleMgr {
public:
    HcclResult GetHcclBinHandle(aclrtBinHandle &binHcclHandle);
    ~HcclBinHandleMgr();

private:
    HcclResult HcclBinHandleInit();
    HcclResult HcclBinUnLoad();

    aclrtBinHandle binHcclHandle_ = nullptr;
    std::mutex mutex_;
};

} // namespace hccl

#endif // HCCL_BIN_HANDLE_MGR_H
