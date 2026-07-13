/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software; you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "shared_jetty_channel_helper.h"
#include "log.h"
#include "adapter_rts_common.h"
#include <chrono>
#include <thread>

namespace hcomm {

// 轮询临时 connection 状态机到 EXCHANGEABLE（jetty 已创建），或超时失败
static HcclResult WaitForJettyCreated(Hccl::DevUbConnection &conn, uint32_t timeoutMs)
{
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        Hccl::RmaConnStatus st = conn.GetStatus();
        if (st == Hccl::RmaConnStatus::EXCHANGEABLE || st == Hccl::RmaConnStatus::READY) {
            return HCCL_SUCCESS;
        }
        if (st == Hccl::RmaConnStatus::CONN_INVALID) {
            HCCL_ERROR("[%s] temp connection became CONN_INVALID.", __func__);
            return HCCL_E_INTERNAL;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            HCCL_ERROR("[%s] wait jetty create timeout[%ums].", __func__, timeoutMs);
            return HCCL_E_TIMEOUT;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

HcclResult AcquireSharedJettyForChannel(Endpoint *endpoint,
    uint32_t sqDepth, Hccl::DevUbConnection *connection, const TempConnFactory &tempConnFactory)
{
    if (endpoint == nullptr || connection == nullptr) {
        return HCCL_E_PARA;
    }

    auto provideCtx = [sqDepth, &tempConnFactory]
        (Endpoint::SharedJettyCtx &ctx) -> HcclResult {
        // 首次创建：用临时 connection 走完整 jetty 创建流程
        std::unique_ptr<Hccl::DevUbConnection> tempConn = tempConnFactory();
        CHK_SMART_PTR_NULL(tempConn);
        CHK_RET(WaitForJettyCreated(*tempConn, 16000)); // 16s 与 jettyTimeOut 对齐

        // 提取 jetty 字段
        Hccl::DevUbConnection::JettyInfo info = tempConn->GetJettyInfo();
        ctx.handle    = info.handle;
        ctx.handlePtr = info.handlePtr;
        ctx.jettyId   = info.jettyId;
        ctx.sqBuffVa  = info.sqBuffVa;
        ctx.dbAddr    = info.dbAddr;
        ctx.keySize   = info.keySize;
        CHK_SAFETY_FUNC_RET(memcpy_s(ctx.localQpKey, Hccl::HRT_UB_QP_KEY_MAX_LEN,
            info.localQpKey, Hccl::HRT_UB_QP_KEY_MAX_LEN));
        // 标记临时 connection 转交所有权，阻止析构销毁 jetty
        tempConn->TransferJettyOwnership();
        // 临时 connection 析构：ReleaseResource 跳过 DestroyJetty，ReleaseTp 释放 TP
        return HCCL_SUCCESS;
    };

    Endpoint::SharedJettyCtx ctx;
    HcclResult ret = endpoint->AcquireSharedJetty(sqDepth, provideCtx, ctx);
    CHK_PRT_RET(ret != HCCL_SUCCESS,
        HCCL_ERROR("[%s] Acquire shared jetty failed, ret[%d].", __func__, ret), ret);

    // 命中复用或首次创建完成：注入 jetty 到主 connection
    // releaseCb: connection 销毁时通知 Endpoint 减引用计数
    auto releaseCb = [endpoint](void *tag) {
        Endpoint *ep = static_cast<Endpoint *>(tag);
        if (ep != nullptr) {
            (void)ep->ReleaseSharedJetty();
        }
    };
    connection->InjectSharedJetty(ctx.handle, ctx.handlePtr, ctx.jettyId, ctx.sqBuffVa, ctx.dbAddr,
        ctx.localQpKey, ctx.keySize, ctx.sqDepth, endpoint, std::move(releaseCb));
    HCCL_INFO("[%s] shared jetty acquired and injected, handle[0x%llx].",
        __func__, static_cast<unsigned long long>(ctx.handle));
    return HCCL_SUCCESS;
}

} // namespace hcomm