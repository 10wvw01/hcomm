/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef CHANNEL_INDIRECT_HANDLE_H
#define CHANNEL_INDIRECT_HANDLE_H

#include <unordered_map>
namespace hcomm {
class ChannelIndirectHandle {
public:
    static ChannelHandle AllocSlot();
    static HcclResult FreeSlot();
    static HcclResult WriteSlot(ChannelHandle channelHandle, uint64_t entityPtr);// H2D:写入实体指针
    static unint64_t ReadSlot();  // D2H:读回slot内容
    static HcclResult AllocSlots(uint32_t channelNum, ChannelHandle* handles);
    static HcclResult FreeSlots(const ChannelHandle* handles, uint32_t channelNum);
private:
    static std::unordered_map<ChannelHandle, std::shared_ptr<DeviceMem> g_slotMap;
    static std::mutex g_slotMtx;
}
}



#endif