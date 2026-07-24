/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef HCCL_DL_NEW_PROF_FUNCTION_LITE_H
#define HCCL_DL_NEW_PROF_FUNCTION_LITE_H

#include <functional>
#include <mutex>
#include <dlfcn.h>
#include <hccl/hccl_types.h>
#include "aprof_pub.h"

namespace Hccl {

class DlNewProfFunctionLite {
public:
    virtual ~DlNewProfFunctionLite();
    static DlNewProfFunctionLite &GetInstance();
    HcclResult DlProfFunctionInit();

    std::function<int32_t(uint32_t, const void*, uint32_t)> dlReportAdditionalInfo{};
    std::function<int32_t(uint32_t, const void*, uint32_t)> dlReportBatchAdditionalInfo{};
    std::function<uint64_t(const char*, size_t)> dlStr2Id{};
    std::function<int32_t(uint32_t, ProfCommandHandle)> dlRegisterCallback{};
    std::function<int32_t(uint64_t)> dlCheckFeatureIsOn{};

private:
    DlNewProfFunctionLite();
    HcclResult LoadMsProfapi();
    HcclResult LoadAdProfapi();
    void StubInit();

    bool initializedFlag_{false};
    void *msHandle_{};
    void *adHandle_{};
    std::mutex handleMutex_;
    DlNewProfFunctionLite(const DlNewProfFunctionLite&) = delete;
    DlNewProfFunctionLite &operator=(const DlNewProfFunctionLite&) = delete;
};

} // namespace Hccl
#endif
