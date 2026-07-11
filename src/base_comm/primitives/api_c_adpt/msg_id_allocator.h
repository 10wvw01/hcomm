/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_MSG_ID_ALLOCATOR_H
#define HCOMM_MSG_ID_ALLOCATOR_H

#include <atomic>
#include <cstdint>

namespace hcomm {

class MsgIdAllocator {
public:
    /**
     * @brief 创建按 uint32_t 自然回绕的线程安全消息标识分配器
     * @param initialMsgId 首次分配返回的消息标识
     */
    explicit MsgIdAllocator(uint32_t initialMsgId = 0) noexcept : nextMsgId_(initialMsgId) {}

    /**
     * @brief 原子获取当前消息标识并推进到下一个值
     * @return 本次分配的消息标识
     */
    uint32_t Allocate() noexcept
    {
        return nextMsgId_.fetch_add(1, std::memory_order_relaxed);
    }

private:
    std::atomic<uint32_t> nextMsgId_;
};

}

#endif
