/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef NEW_CIRCULAR_QUEUE_H
#define NEW_CIRCULAR_QUEUE_H
#include <cstring>
#include "hccl/hccl_types.h"
#include "log.h"
#include "../profiling/aicpu/common/res_pub.h"

namespace Hccl {

template<typename T, u32 CAPACITY>
class NewCircularQueue {
    static constexpr u32 ITEM_SIZE = sizeof(T);

public:
    NewCircularQueue() : head_(0), sqId_(INVALID_U32), begin_(0), end_(0), count_(0)
    {
        memset(buffer_, 0, sizeof(buffer_));
    }

    void SetSqId(u32 sqId)
    {
        sqId_ = sqId;
    }

    u32 GetSqId() const
    {
        return sqId_;
    }

    u16 GetBegin() const
    {
        return begin_;
    }

    u16 GetEnd() const
    {
        return end_;
    }

    void MarkReported()
    {
        begin_ = end_;
        count_ = 0;
    }

    void AppendBatch(void* ptr, u16 count)
    {
        if (count == 0 || ptr == nullptr) {
            return;
        }
        u16 firstPart = static_cast<u16>(CAPACITY - head_);
        if (count <= firstPart) {
            memcpy(buffer_ + head_ * ITEM_SIZE, ptr, static_cast<size_t>(count) * ITEM_SIZE);
            head_ = static_cast<u16>((head_ + count) % CAPACITY);
        } else {
            memcpy(buffer_ + head_ * ITEM_SIZE, ptr, static_cast<size_t>(firstPart) * ITEM_SIZE);
            u16 secondPart = count - firstPart;
            memcpy(buffer_, static_cast<u8*>(ptr) + static_cast<size_t>(firstPart) * ITEM_SIZE,
                   static_cast<size_t>(secondPart) * ITEM_SIZE);
            head_ = static_cast<u16>(secondPart % CAPACITY);
        }
        end_ = head_;
        u16 coverCount = 0;
        if (count_ + count > CAPACITY) {
            coverCount = static_cast<u16>(count_ + count - CAPACITY);
        }
        begin_ = static_cast<u16>((begin_ + coverCount) % CAPACITY);
        if (count_ + count <= CAPACITY) {
            count_ = static_cast<u16>(count_ + count);
        } else {
            count_ = static_cast<u16>(CAPACITY);
        }
    }

    void* NextSlot()
    {
        void* slot = buffer_ + head_ * ITEM_SIZE;
        if (count_ == CAPACITY) {
            begin_ = static_cast<u16>((begin_ + 1) % CAPACITY);
        }
        head_ = static_cast<u16>((head_ + 1) % CAPACITY);
        end_ = head_;
        if (count_ < CAPACITY) {
            count_++;
        }
        return slot;
    }

    u16 GetHead() const
    {
        return head_;
    }

    static constexpr u32 GetCapacity()
    {
        return CAPACITY;
    }

    u16 GetCount() const
    {
        return count_;
    }

    bool IsEmpty() const
    {
        return count_ == 0;
    }

    bool IsFull() const
    {
        return count_ == CAPACITY;
    }

    T* GetSlot(u16 index) const
    {
        return reinterpret_cast<T*>(const_cast<u8*>(buffer_) + static_cast<size_t>(index) * ITEM_SIZE);
    }

private:
    u8 buffer_[CAPACITY * ITEM_SIZE];
    u16 head_;
    u32 sqId_;
    u16 begin_;
    u16 end_;
    u16 count_;
};

using TaskInfoCircularQueue = NewCircularQueue<NewTaskInfo, 2048 + 128>;
using DfxOpInfoCircularQueue = NewCircularQueue<NewDfxOpInfo, 128>;

} // namespace Hccl
#endif // NEW_CIRCULAR_QUEUE_H
