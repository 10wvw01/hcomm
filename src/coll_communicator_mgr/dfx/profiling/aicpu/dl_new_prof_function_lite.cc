/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "dl_new_prof_function_lite.h"
#include "log.h"

namespace Hccl {

DlNewProfFunctionLite &DlNewProfFunctionLite::GetInstance()
{
    static DlNewProfFunctionLite instance;
    return instance;
}

DlNewProfFunctionLite::DlNewProfFunctionLite()
{
    StubInit();
}

DlNewProfFunctionLite::~DlNewProfFunctionLite()
{
    if (msHandle_ != nullptr) {
        (void)dlclose(msHandle_);
        msHandle_ = nullptr;
    }
    if (adHandle_ != nullptr) {
        (void)dlclose(adHandle_);
        adHandle_ = nullptr;
    }
}

void DlNewProfFunctionLite::StubInit()
{
    dlReportAdditionalInfo = nullptr;
    dlReportBatchAdditionalInfo = nullptr;
    dlStr2Id = nullptr;
    dlRegisterCallback = nullptr;
    dlCheckFeatureIsOn = nullptr;
}

HcclResult DlNewProfFunctionLite::LoadMsProfapi()
{
    msHandle_ = dlopen("libprofapi.so", RTLD_NOW);
    if (msHandle_ == nullptr) {
        HCCL_INFO("[DlNewProfFunctionLite] dlopen libprofapi.so failed");
        return HCCL_E_INTERNAL;
    }

    using MsReportAdditionalInfoFunc = int32_t (*)(uint32_t, const VOID_PTR, uint32_t);
    auto msReportAdditionalInfo = reinterpret_cast<MsReportAdditionalInfoFunc>(
        dlsym(msHandle_, "MsprofReportAdditionalInfo"));
    if (msReportAdditionalInfo != nullptr) {
        dlReportAdditionalInfo = [msReportAdditionalInfo](uint32_t flag, const void* data,
                                                           uint32_t len) -> int32_t {
            return msReportAdditionalInfo(flag, const_cast<void*>(data), len);
        };
    }

    using MsReportBatchAdditionalInfoFunc = int32_t (*)(uint32_t, const VOID_PTR, uint32_t);
    auto msReportBatchAdditionalInfo = reinterpret_cast<MsReportBatchAdditionalInfoFunc>(
        dlsym(msHandle_, "MsprofReportBatchAdditionalInfo"));
    if (msReportBatchAdditionalInfo != nullptr) {
        HCCL_INFO("[DlNewProfFunctionLite] MsprofReportBatchAdditionalInfo found");
        dlReportBatchAdditionalInfo = [msReportBatchAdditionalInfo](uint32_t flag, const void* data,
                                                                     uint32_t len) -> int32_t {
            return msReportBatchAdditionalInfo(flag, const_cast<void*>(data), len);
        };
    }

    using MsStr2IdFunc = uint64_t (*)(const char*, size_t);
    auto msStr2Id = reinterpret_cast<MsStr2IdFunc>(dlsym(msHandle_, "MsprofStr2Id"));
    if (msStr2Id != nullptr) {
        dlStr2Id = msStr2Id;
    }

    using MsRegisterCallbackFunc = int32_t (*)(uint32_t, ProfCommandHandle);
    auto msRegisterCallback = reinterpret_cast<MsRegisterCallbackFunc>(
        dlsym(msHandle_, "MsprofRegisterCallback"));
    if (msRegisterCallback != nullptr) {
        dlRegisterCallback = msRegisterCallback;
    }

    return HCCL_SUCCESS;
}

HcclResult DlNewProfFunctionLite::LoadAdProfapi()
{
    adHandle_ = dlopen("libascend_devprof.so", RTLD_NOW);
    if (adHandle_ == nullptr) {
        HCCL_INFO("[DlNewProfFunctionLite] dlopen libascend_devprof.so failed");
        return HCCL_E_INTERNAL;
    }

    using AdReportAdditionalInfoFunc = int32_t (*)(uint32_t, const void*, uint32_t);
    auto adReportAdditionalInfo = reinterpret_cast<AdReportAdditionalInfoFunc>(
        dlsym(adHandle_, "AdprofReportAdditionalInfo"));
    if (adReportAdditionalInfo != nullptr && !dlReportAdditionalInfo) {
        dlReportAdditionalInfo = adReportAdditionalInfo;
    }

    using AdReportBatchAdditionalInfoFunc = int32_t (*)(uint32_t, const void*, uint32_t);
    auto adReportBatchAdditionalInfo = reinterpret_cast<AdReportBatchAdditionalInfoFunc>(
        dlsym(adHandle_, "AdprofReportBatchAdditionalInfo"));
    if (adReportBatchAdditionalInfo != nullptr && !dlReportBatchAdditionalInfo) {
        dlReportBatchAdditionalInfo = adReportBatchAdditionalInfo;
    }

    using AdStr2IdFunc = uint64_t (*)(const char*, size_t);
    auto adStr2Id = reinterpret_cast<AdStr2IdFunc>(dlsym(adHandle_, "AdprofStr2Id"));
    if (adStr2Id == nullptr) {
        adStr2Id = reinterpret_cast<AdStr2IdFunc>(dlsym(adHandle_, "AdprofGetHashId"));
    }
    if (adStr2Id != nullptr && !dlStr2Id) {
        dlStr2Id = adStr2Id;
    }

    using AdCheckFeatureIsOnFunc = int32_t (*)(uint64_t);
    auto adCheckFeatureIsOn = reinterpret_cast<AdCheckFeatureIsOnFunc>(
        dlsym(adHandle_, "AdprofCheckFeatureIsOn"));
    if (adCheckFeatureIsOn != nullptr) {
        dlCheckFeatureIsOn = adCheckFeatureIsOn;
    }

    using AdRegisterCallbackFunc = int32_t (*)(uint32_t, ProfCommandHandle);
    auto adRegisterCallback = reinterpret_cast<AdRegisterCallbackFunc>(
        dlsym(adHandle_, "AdprofRegisterCallback"));
    if (adRegisterCallback != nullptr && !dlRegisterCallback) {
        dlRegisterCallback = adRegisterCallback;
    }

    return HCCL_SUCCESS;
}

HcclResult DlNewProfFunctionLite::DlProfFunctionInit()
{
    if (initializedFlag_) {
        return HCCL_SUCCESS;
    }

    std::lock_guard<std::mutex> lock(handleMutex_);
    if (initializedFlag_) {
        return HCCL_SUCCESS;
    }
    (void)LoadMsProfapi();
    (void)LoadAdProfapi();
    initializedFlag_ = true;
    return HCCL_SUCCESS;
}

} // namespace Hccl
