/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "op_retry_manager.h"

namespace hcomm {
HcclResult OpRetryManager::Init()
{
    CHK_PRT_RET(initialized_ == true, HCCL_WARNING("OpRetryManager has already initialized"), HCCL_SUCCESS);
    initialized_ = true;
    HCCL_INFO("OpRetryManager Init success");
    return HCCL_SUCCESS;
}

// TODOAR1: const OpRetryServerInfo& serverInfo
HcclResult OpRetryManager::RegisterOpRetryMachine(OpRetryAgentParam &agentParam, u32 rankSize, bool isRoot,
    std::map<u32, std::shared_ptr<Socket>> &serverConnections)
{
    // 校验入参
    CHK_SMART_PTR_NULL(agentParam.h2dPtr);
    CHK_SMART_PTR_NULL(agentParam.d2hPtr);
    CHK_SMART_PTR_NULL(agentParam.opRetryThreadResPtr);
    CHK_PRT_RET(agentParam.group.empty(),
        HCCL_ERROR("[OpRetryManager][RegisterOpRetryMachine] params invalid, group is empty"), HCCL_E_PARA);

    // 注意: rankTable场景下缺少rootInfo, 无法创建host-agent sockets, 因此暂不支持A5算子重执行
    // 后续如需适配，参考A3 opretry_manager.cc中的OpRetryManager::RegisterOpRetryMachine + OpRetryConnectionPub
    if (UNLIKELY(agentParam.agentConnection == nullptr || serverConnections.empty())) {
        HCCL_ERROR("[OpRetryManager][RegisterOpRetryMachine] agentParam.agentConnection=null[%d] or "
            "serverConnections.empty[%d] -> fail to register op retry machine",
            agentParam.agentConnection == nullptr, serverConnections.empty());
        return HCCL_E_PARA;
    }

    // TODOAR1: END HERE

    // 初始化
    if (initialized_ == false) {
        CHK_RET(Init());
    }

    // 注册agent状态机
    CHK_RET(RegisterAgentRetryMachine(agentParam));

    // 注册server状态机
    if (isRoot) {
        CHK_RET(RegisterServerRetryMachine(agentParam.group, serverConnections, agentParam.agentInfo));
    }
    HCCL_INFO("[Register][RetryMachine]group[%s] register success", agentParam.group.c_str());
    return HCCL_SUCCESS;
}
} // namespace hcomm
