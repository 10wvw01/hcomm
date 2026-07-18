/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "order_launch_thread_mgr.h"
#include "orion_adapter_rts.h"
#include "log.h"
#include "coll_comm_mgr.h"
#include "hccl_common.h"
#include "adapter_rts.h"
#include "hcom_common.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ============================ 对外接口：HcomSetAttachedStream ============================ */

HcclResult HcomSetAttachedStream(const char *group, u32 graphId, const rtStream_t *stream, s32 len)
{
    if (len < 0) {
        HCCL_ERROR("[HcomSetAttachedStream] len is %d", len);
        return HCCL_E_PARA;
    }
    CHK_PTR_NULL(stream);
    if (group == nullptr) {
        group = HCCL_WORLD_GROUP;
    }

    bool isSupportV2 = false;
    CHK_RET(hrtGetHcclV2Support(&isSupportV2));
    if (isSupportV2) {
        void *attachedStream = const_cast<void *>(static_cast<const void *>(stream[0]));
        s32 deviceLogicId = Hccl::HrtGetDevice();
        auto &mgr = hccl::CollCommMgr::GetInstance()->GetOrderLaunchThreadMgr(deviceLogicId);
        return mgr.SetAttachedStream(std::string(group), graphId, attachedStream);
    }

    std::shared_ptr<hccl::hcclComm> hcclComm = nullptr;
    std::vector<rtStream_t> rtStream(stream, stream + len);
    if (HcomGetCommByGroup(group, hcclComm) == HCCL_SUCCESS) {
        CHK_RET(hcclComm->SetAttachedStream(graphId, rtStream));
    } else {
        HCCL_WARNING("[HcomSetAttachedStream] HcclCommBase now don't support set attached stream");
    }
    return HCCL_SUCCESS;
}

#ifdef __cplusplus
}
#endif
