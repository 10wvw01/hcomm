/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software; you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "shared_jetty_connection_adapter.h"
#include "dev_ub_connection.h"
#include "log.h"
#include "adapter_rts_common.h"

namespace hcomm {

// 适配层当前实现：转发到 Hccl::DevUbConnection 的新增共享 jetty 方法。
// TODO(architecture): DevUbConnection 自 legacy/ 迁入 base_comm 后，本文件可直接操作 connection，
//                     届时移除对 dev_ub_connection.h 的 #include，base_comm 完全不依赖 legacy 实现细节。
HcclResult SharedJettyConnAdapt_Inject(void *rawConnection,
    const Endpoint::SharedJettyCtx &ctx, void *endpointTag,
    std::function<void(void *)> releaseCb)
{
    if (rawConnection == nullptr) {
        return HCCL_E_PARA;
    }
    auto *conn = static_cast<Hccl::DevUbConnection *>(rawConnection);
    conn->InjectSharedJetty(ctx.handle, ctx.handlePtr, ctx.jettyId, ctx.sqBuffVa, ctx.dbAddr,
        ctx.localQpKey, ctx.keySize, ctx.sqDepth, endpointTag, std::move(releaseCb));
    return HCCL_SUCCESS;
}

HcclResult SharedJettyConnAdapt_ExtractInfo(void *rawConnection, Endpoint::SharedJettyCtx &ctx)
{
    if (rawConnection == nullptr) {
        return HCCL_E_PARA;
    }
    auto *conn = static_cast<Hccl::DevUbConnection *>(rawConnection);
    Hccl::DevUbConnection::JettyInfo info = conn->GetJettyInfo();
    ctx.handle    = info.handle;
    ctx.handlePtr = info.handlePtr;
    ctx.jettyId   = info.jettyId;
    ctx.sqBuffVa  = info.sqBuffVa;
    ctx.dbAddr    = info.dbAddr;
    ctx.keySize   = info.keySize;
    ctx.sqDepth   = info.sqDepth;
    CHK_SAFETY_FUNC_RET(memcpy_s(ctx.localQpKey, Hccl::HRT_UB_QP_KEY_MAX_LEN,
        info.localQpKey, Hccl::HRT_UB_QP_KEY_MAX_LEN));
    return HCCL_SUCCESS;
}

HcclResult SharedJettyConnAdapt_TransferOwnership(void *rawConnection)
{
    if (rawConnection == nullptr) {
        return HCCL_E_PARA;
    }
    auto *conn = static_cast<Hccl::DevUbConnection *>(rawConnection);
    conn->TransferJettyOwnership();
    return HCCL_SUCCESS;
}

} // namespace hcomm