/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef HCCLV2_BATCH_CONNECT_CONTEXT_H
#define HCCLV2_BATCH_CONNECT_CONTEXT_H

#include <mutex>

#include "orion_adapter_hccp.h"
#include "socket_exception.h"
#include "exception_util.h"

namespace Hccl {

// 批量建链共享 reqHandle 包装：M 个 Socket 共享同一个异步请求句柄。
// HrtRaGetAsyncReqResult 首个 COMPLETED/异常会内部 free 并置 reqHandle=0，
// 其余 Socket 共享同一句柄会 use-after-free。本类靠“只 poll 一次 + 缓存 + 串行化”解决：
// mutex 串行化，首个 COMPLETED/异常 free raw 并缓存，其余读缓存。
// 调用方用 shared_ptr<BatchConnectContext> 共享，refcount 归零即释放。
class BatchConnectContext {
public:
    explicit BatchConnectContext(RequestHandle raw) : rawReqHandle_(raw) {}

    // 轮询异步请求结果。首个 COMPLETED/异常 free raw+缓存，其余读缓存；NOT_COMPLETED 保留 raw 可再 poll。
    ReqHandleResult Poll()
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (polled_) {
            if (errored_) {
                THROW<SocketException>("batch connect failed (cached)");
            }
            return cachedResult_;
        }

        ReqHandleResult r = ReqHandleResult::INVALID_PARA;
        try {
            // COMPLETED/异常时内部 free handle 并置 rawReqHandle_=0
            r = HrtRaGetAsyncReqResult(rawReqHandle_);
        } catch (const std::exception &) {
            // HrtRaGetAsyncReqResult 内部 MACRO_THROW（NetworkApiException）：缓存错误态后转抛
            polled_ = true;
            errored_ = true;
            THROW<SocketException>("batch connect async request failed");
        }

        if (r == ReqHandleResult::COMPLETED) {
            polled_ = true;
            cachedResult_ = r;
            return r;
        }
        if (r == ReqHandleResult::NOT_COMPLETED) {
            return r; // raw 保留，可继续 poll
        }
        // SOCK_E_AGAIN / INVALID_PARA：缓存错误态后转抛
        polled_ = true;
        errored_ = true;
        cachedResult_ = r;
        THROW<SocketException>("batch connect async request failed");
        return r;  // unreachable：THROW 必抛(exception_util.h:125)，仅为消除 -Werror control-reaches-end
    }

    bool IsPolled() const { return polled_; }

private:
    RequestHandle rawReqHandle_;
    ReqHandleResult cachedResult_{};
    bool polled_{false};
    bool errored_{false};
    std::mutex mtx_;
};

} // namespace Hccl

#endif // HCCLV2_BATCH_CONNECT_CONTEXT_H
