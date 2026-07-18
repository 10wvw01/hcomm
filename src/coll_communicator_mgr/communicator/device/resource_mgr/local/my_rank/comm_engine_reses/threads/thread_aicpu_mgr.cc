/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "thread_aicpu_mgr.h"
#include "aicpu_ts_thread.h"
#include "hcclCommOp.h"
#include "log.h"
#include "aicpu_indop_env.h"

ThreadAicpuMgr::~ThreadAicpuMgr()
{
    ReadWriteLock rwLock(threadMutex_);
    rwLock.writeLock();
    for (auto& thread : threads_) {
        HcommThreadRegisterCheckExecStatus(reinterpret_cast<ThreadHandle>(thread.get()), nullptr);
    }
    threads_.clear();
    rwLock.writeUnlock();
}

HcclResult ThreadAicpuMgr::InitThreads(ThreadMgrAicpuParam *param)
{
    u32 threadNum = param->threadNum;
    std::vector<std::shared_ptr<Thread>> outThreads;
    outThreads.reserve(threadNum);
    std::string hcomId(param->hcomId);
    for (u32 i = 0; i < threadNum; ++i) {
        std::string thdUniqueId(param->threadParam[i], THREAD_UNIQUE_ID_MAX_SIZE);
        if (UNLIKELY(HcclCheckLogLevel(HCCL_LOG_INFO))) {
            std::ostringstream oss;
            oss << "threadParam[" << i << "] raw bytes: ";
            for (u32 j = 0; j < THREAD_UNIQUE_ID_MAX_SIZE; ++j) {
                oss << std::hex << std::setw(2) << std::setfill('0')
                    << static_cast<unsigned int>(static_cast<unsigned char>(param->threadParam[i][j])) << " ";
            }
            HCCL_INFO("[ThreadAicpuMgr][%s] %s", __func__, oss.str().c_str());
        }
        std::shared_ptr<AicpuTsThread> thread;
        EXCEPTION_CATCH((thread = std::make_shared<AicpuTsThread>(thdUniqueId)), return HCCL_E_PTR);
        HcclResult ret = thread->Init();
        if (ret != HCCL_SUCCESS) {
            HCCL_ERROR("[ThreadAicpuMgr][%s] comm identifier[%s], init threads num[%u] failed at index %u",
                __func__, hcomId.c_str(), param->threadNum, i);
            return ret;
        }
        outThreads.emplace_back(thread);
    }

    ThreadHandle *threadArray = static_cast<ThreadHandle*>(param->deviceHandle);
    CHK_PTR_NULL(threadArray);
    for (size_t i = 0; i < outThreads.size(); ++i) {
        threadArray[i] = reinterpret_cast<ThreadHandle>(outThreads[i].get());
        HCCL_INFO("[ThreadAicpuMgr][%s] threadArray[%u] = [%lu]", __func__, i, threadArray[i]);
        CHK_RET(RegisterThreadAddDfxTaskInfo(threadArray[i]));
    }
    ReadWriteLock rwLock(threadMutex_);
    rwLock.writeLock();
    threads_.insert(threads_.end(), std::make_move_iterator(outThreads.begin()),
        std::make_move_iterator(outThreads.end()));
    rwLock.writeUnlock();
    HCCL_INFO("[ThreadAicpuMgr][%s] comm identifier[%s], init threads num[%u] success",
        __func__, hcomId.c_str(), threadNum);
    return HCCL_SUCCESS;
}

HcclResult ThreadAicpuMgr::RegisterThreadAddDfxTaskInfo(ThreadHandle thread)
{
    if (dfxCallback_) {
        int32_t ret = HcommThreadRegisterDfx(thread, dfxCallback_);
        if (ret != 0) {
            HCCL_ERROR("[%s] HcommThreadRegisterDfx failed, ret[%d], thread[0x%llx]", __func__, ret, thread);
            return HCCL_E_PTR;
        }
    }

    if (checkExecStatusCallback_) {
        int32_t ret = HcommThreadRegisterCheckExecStatus(thread, checkExecStatusCallback_);
        if (ret != 0) {
            HCCL_ERROR("[%s]HcommThreadRegisterCheckExecStatus failed, ret[%d], thread[0x%llx]",
                __func__, ret, thread);
            return HCCL_E_PTR;
        }
    }
    return HCCL_SUCCESS;
}
