/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "channel_indirect_handle.h"
#include <unordered_map>
#include <mutex>
#include <memory>

// 分配单个slot
ChannelHandle ChannelIndirectHandle::AllocSlot() {
    std::lock_guard<std::mutex> lock(g_slotMtx);
    std::shared_ptr<DeviceMem> devMem;
    EXCEPTION_CATCH(devMem = std::make_shared<hccl::DeviceMem>(hccl::DeviceMem::alloc(sizeof(void*))));
    void* slotAddr = devMem->ptr();
    if (g_slotMap.find(reinterpret_cast<ChannelHandle>(slotAddr)) != g_slotMap.end()) {
        return 0;
    }
    // 记录分配信息
    g_slotMap[reinterpret_cast<ChannelHandle>(slotAddr)] = devMem;
    return reinterpret_cast<ChannelHandle>(slotAddr);
}

HcclResult ChannelIndirectHandle::FreeSlot(ChannelHandle handle) {
    CHK_PRT_RET(handle == 0, HCCL_ERROR("[%s] channel handle is invalid.", __func__), HCCL_E_PARA);
    std::lock_guard<std::mutex> lock(g_slotMtx);
    auto it = g_slotMap.find(handle);
    CHK_PRT_RET(it == g_slotMap.end(), HCCL_ERROR("[%s] channel handle is not found in slot map.", __func__), HCCL_E_NOT_FOUND);
    it->second->free();
    g_slotMap.erase(it);
    return HCCL_SUCCESS;
}

// H2D: 写入实体指针到slot
HcclResult ChannelIndirectHandle::WriteSlot(ChannelHandle channelHandle, uint64_t entityPtr) {
    CHK_PRT_RET(channelHandle == 0, HCCL_ERROR("[%s] slot address is invalid.", __func__), HCCL_E_PARA);
    CHK_PRT_RET(devicePtr == nullptr, HCCL_ERROR("[%s] device pointer is null.", __func__), HCCL_E_PARA);

    std::lock_guard<std::mutex> lock(g_slotMtx);
    auto it = g_slotMap.find(channelHandle);
    CHK_PRT_RET(
        it == g_slotMap.end(), HCCL_ERROR("[%s] slot address is not found in slot map.", __func__), HCCL_E_NOT_FOUND);

    // 获取slot的内存地址
    void *slotPtr = it->second->ptr();
    CHK_PRT_RET(slotPtr == nullptr, HCCL_ERROR("[%s] slot memory is invalid.", __func__), HCCL_E_MEMORY);

    uint64_t slotSize = it->second->size();
    // 将devicePtr写入slot（H2D拷贝）
    CHK_RET(hrtMemSyncCopy(
        slotPtr, slotSize, &entityPtr, sizeof(uint64_t), HcclRtMemcpyKind::HCCL_RT_MEMCPY_KIND_HOST_TO_DEVICE));

    return HCCL_SUCCESS;
}

// D2H: 读回slot内容
uint64_t ChannelIndirectHandle::ReadSlot(ChannelHandle channelHandle) {
    CHK_PRT_RET(channelHandle == 0, HCCL_ERROR("[%s] slot address is invalid.", __func__), 0);

    std::lock_guard<std::mutex> lock(g_slotMtx);
    auto it = g_slotMap.find(channelHandle);
    CHK_PRT_RET(
        it == g_slotMap.end(), HCCL_ERROR("[%s] slot address is not found in slot map.", __func__), 0);

    // 获取slot的内存地址
    void *slotPtr = it->second->ptr();
    CHK_PRT_RET(slotPtr == nullptr, HCCL_ERROR("[%s] slot memory is invalid.", __func__), 0);

    uint64_t slotSize = it->second->size();
    CHK_PRT_RET(slotSize < sizeof(uint64_t), HCCL_ERROR("[%s] slot size is too small.", __func__), 0);
    
    // 从slot读取entityPtr（D2H拷贝）
    uint64_t entityPtr = 0;
    CHK_RET(hrtMemSyncCopy(
        &entityPtr, sizeof(uint64_t), slotPtr, slotSize, HCCL_RT_MEMCPY_KIND_DEVICE_TO_HOST));

    return entityPtr;
}

// 批量分配
HcclResult ChannelIndirectHandle::AllocSlots(uint32_t channelNum, ChannelHandle* handles) {
    CHK_PRT_RET(handles == nullptr, HCCL_ERROR("[%s] handles array is null.", __func__), HCCL_E_PARA);
    CHK_PRT_RET(channelNum == 0, HCCL_ERROR("[%s] channel number is zero.", __func__), HCCL_E_PARA);
    
    std::lock_guard<std::mutex> lock(g_slotMtx);
    
    // 逐个分配
    for (uint32_t i = 0; i < channelNum; ++i) {
        std::shared_ptr<DeviceMem> devMem;
        EXCEPTION_CATCH(devMem = std::make_shared<hccl::DeviceMem>(hccl::DeviceMem::alloc(sizeof(void*))));
        
        CHK_PRT_RET(!devMem || !devMem->ptr(), 
            HCCL_ERROR("[%s] failed to allocate device memory for slot[%u].", __func__, i), HCCL_E_MEMORY);
        
        void* slotAddr = devMem->ptr();
        ChannelHandle handle = reinterpret_cast<ChannelHandle>(slotAddr);
        
        // 安全检查：防止地址冲突（理论上不会发生）
        if (g_slotMap.find(handle) != g_slotMap.end()) {
            // 释放当前分配的内存
            devMem->free();
            // 回滚已分配的slot
            for (uint32_t j = 0; j < i; ++j) {
                auto it = g_slotMap.find(handles[j]);
                if (it != g_slotMap.end()) {
                    it->second->free();
                    g_slotMap.erase(it);
                }
            }
            HCCL_ERROR("[%s] slot address conflict detected.", __func__);
            return HCCL_E_MEMORY;
        }
        
        handles[i] = handle;
        g_slotMap[handle] = devMem;
    }
    
    return HCCL_SUCCESS;
}

// 批量释放
HcclResult ChannelIndirectHandle::FreeSlots(const ChannelHandle* handles, uint32_t channelNum) {
    CHK_PRT_RET(handles == nullptr, HCCL_ERROR("[%s] handles array is null.", __func__), HCCL_E_PARA);
    CHK_PRT_RET(channelNum == 0, HCCL_ERROR("[%s] channel number is zero.", __func__), HCCL_E_PARA);
    
    std::lock_guard<std::mutex> lock(g_slotMtx);
    
    HcclResult result = HCCL_SUCCESS;
    for (uint32_t i = 0; i < channelNum; ++i) {
        ChannelHandle handle = handles[i];
        if (handle == 0) {
            HCCL_ERROR("[%s] warning: handle[%u] is invalid.", __func__, i);
            result = HCCL_E_PARA;
            continue;
        }
        
        auto it = g_slotMap.find(handle);
        if (it == g_slotMap.end()) {
            HCCL_ERROR("[%s] warning: handle[%u] (0x%llx) not found in slot map.", 
                __func__, i, (unsigned long long)handle);
            result = HCCL_E_NOT_FOUND;
            continue;
        }
        
        // 释放设备内存
        it->second->free();
        g_slotMap.erase(it);
    }
    
    return result;
}