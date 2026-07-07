/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "dev_aicpu_ts_roce_channel_v2.h"
#include "adapter_rts_common.h"
#include "log.h"
#include "aicpu_res_package_helper.h"

namespace Hccl {

DevAicpuTsRoceChannelV2::DevAicpuTsRoceChannelV2(std::vector<char> &uniqueId)
{
    auto transport = std::make_unique<RoceTransportLiteImpl>(uniqueId);
    ChannelHandle handle = reinterpret_cast<ChannelHandle>(transport.get());
    std::lock_guard<std::mutex> lock(mutex_);
    slots_.emplace(handle, std::move(transport));
}

DevAicpuTsRoceChannelV2::~DevAicpuTsRoceChannelV2()
{
    slots_.clear();
}

std::string DevAicpuTsRoceChannelV2::Describe() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = slots_.begin();
    if (it != slots_.end() && it->second != nullptr) {
        return it->second->Describe();
    }
    return "DevAicpuTsRoceChannelV2[transport=nullptr]";
}

HcclResult DevAicpuTsRoceChannelV2::Create(const void *blob, u64 blobBytes,
    const HcommDeviceInfo &deviceInfo, ChannelHandle &outHandle)
{
    CHK_PTR_NULL(blob);
    CHK_PRT_RET(blobBytes == 0,
        HCCL_ERROR("[DevAicpuTsRoceChannelV2][Create] blobBytes is 0"), HCCL_E_PARA);

    std::vector<char> data(blobBytes);
    CHK_SAFETY_FUNC_RET(memcpy_s(data.data(), data.size(), blob, blobBytes));

    Hccl::AicpuResPackageHelper helper;
    auto dataVec = helper.ParsePackedData(data);

    Hccl::AicpuResMgrType resType = Hccl::AicpuResMgrType::STREAM;
    if (static_cast<u32>(resType) >= dataVec.size()) {
        HCCL_ERROR("[DevAicpuTsRoceChannelV2][%s] fail, resType[%d], dataVec size[%u]", __func__, resType, dataVec.size());
        return HCCL_E_PARA;
    }

    auto transport = std::make_unique<RoceTransportLiteImpl>();
    CHK_SMART_PTR_NULL(transport);
    transport->Init(dataVec[resType].data);

    ChannelHandle handle = reinterpret_cast<ChannelHandle>(transport.get());
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto ret = slots_.emplace(handle, std::move(transport));
        CHK_PRT_RET(!ret.second,
            HCCL_ERROR("[DevAicpuTsRoceChannelV2][Create] duplicate handle[0x%llx]", handle),
            HCCL_E_INTERNAL);
    }
    outHandle = handle;

    HCCL_INFO("[DevAicpuTsRoceChannelV2][Create] success blobBytes[%llu] handle[0x%llx]",
        static_cast<unsigned long long>(blobBytes),
        static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(outHandle)));
    return HCCL_SUCCESS;
}

bool DevAicpuTsRoceChannelV2::Destroy(ChannelHandle handle)
{
    std::unique_ptr<RoceTransportLiteImpl> transport;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = slots_.find(handle);
        if (it == slots_.end()) {
            return false;
        }
        transport = std::move(it->second);
        slots_.erase(it);
    }
    HCCL_DEBUG("[DevAicpuTsRoceChannelV2][Destroy] destroyed handle[0x%llx]", handle);
    return true;
}

}
