/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <algorithm>
#include "exception_callback_mgr.h"
#include "log.h"

ExceptionCallbackMgr &ExceptionCallbackMgr::GetInstance()
{
    static ExceptionCallbackMgr instance;
    return instance;
}

int32_t ExceptionCallbackMgr::Register(ExceptionCallback cb, void *userData)
{
    if (cb == nullptr) {
        HCCL_ERROR("[ExceptionCallbackMgr][Register] cb is nullptr");
        return -1;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    callbacks_.push_back({cb, userData});
    HCCL_INFO("[ExceptionCallbackMgr][Register] success, cb[%p], userData[%p], total[%zu]", cb, userData,
        callbacks_.size());
    return 0;
}

int32_t ExceptionCallbackMgr::Unregister(ExceptionCallback cb)
{
    if (cb == nullptr) {
        HCCL_ERROR("[ExceptionCallbackMgr][Unregister] cb is nullptr");
        return -1;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    size_t beforeSize = callbacks_.size();
    callbacks_.erase(
        std::remove_if(callbacks_.begin(), callbacks_.end(),
            [cb](const CallbackEntry &entry) { return entry.cb == cb; }),
        callbacks_.end());
    HCCL_INFO("[ExceptionCallbackMgr][Unregister] cb[%p], removed[%zu], remaining[%zu]", cb,
        beforeSize - callbacks_.size(), callbacks_.size());
    return 0;
}

void ExceptionCallbackMgr::NotifyAll(const HcommExceptionInfo &exceptionInfo)
{
    std::vector<CallbackEntry> snapshot;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        snapshot = callbacks_;
    }
    for (const auto &entry : snapshot) {

        entry.cb(&exceptionInfo, entry.userData);
    }
}
