/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
// MockState：MOCK 模式下维护 comm/channel/buffer 的假状态，供 HcclGetHcclBuffer 等 API 返回。
// -----------------------------------------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <cstdlib>
#include <mutex>

namespace hcomm_test {

class MockState {
public:
    static MockState &Instance()
    {
        static MockState s;
        return s;
    }

    void EnsureBuffer()
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (buffer_ == nullptr) {
            buffer_ = std::malloc(BUF_SIZE);
            bufSize_ = BUF_SIZE;
        }
    }

    void *GetBuffer(uint64_t *size)
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (size != nullptr) {
            *size = bufSize_;
        }
        return buffer_;
    }

    void *GetChannelBuffer(uint64_t *size)
    {
        return GetBuffer(size);
    }

    uint64_t AllocHandle()
    {
        std::lock_guard<std::mutex> lk(mtx_);
        return ++handleSeq_;
    }

    void Reset()
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (buffer_ != nullptr) {
            std::free(buffer_);
            buffer_ = nullptr;
            bufSize_ = 0;
        }
        handleSeq_ = 0;
    }

private:
    static constexpr uint64_t BUF_SIZE = 4096;
    void *buffer_ = nullptr;
    uint64_t bufSize_ = 0;
    uint64_t handleSeq_ = 1000;  // 起始句柄值，避免 0
    std::mutex mtx_;
};

}  // namespace hcomm_test
