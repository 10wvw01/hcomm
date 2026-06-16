/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "ipc_remote_notify.h"
#include "not_support_exception.h"
#include "invalid_params_exception.h"
#include "exception_util.h"
#include "exchange_ipc_notify_dto.h"
#include "dev_capability.h"
namespace Hccl {

IpcRemoteNotify::IpcRemoteNotify() : BaseRemoteNotify(RmaType::IPC)
{
}

IpcRemoteNotify::IpcRemoteNotify(const Serializable &rmtDto) : BaseRemoteNotify(RmaType::IPC)
{
    auto dto   = dynamic_cast<const ExchangeIpcNotifyDto &>(rmtDto);
    rmtPid     = dto.pid;
    handleAddr = dto.handleAddr;
    id         = dto.id;
    devUsed    = dto.devUsed;
    rmtDevPhyId = dto.devPhyId;
    (void)memcpy_s(name, RTS_IPC_MEM_NAME_LEN, dto.name, RTS_IPC_MEM_NAME_LEN);

    // OpenIpc
    s32 myPid = 0;
    if (HrtDeviceGetBareTgid(myPid) != HCCL_SUCCESS) {
        HCCL_ERROR("[IpcRemoteNotify] HrtDeviceGetBareTgid failed");
        THROW<InternalException>("[%s] HrtDeviceGetBareTgid failed.", __func__);
    }
    if (rmtPid == static_cast<u32>(myPid)) {
        handle = reinterpret_cast<void *>(handleAddr);
    } else {
        if (devUsed) {
            if (HrtIpcOpenNotifyWithFlag(&handle, name, RT_NOTIFY_FLAG_DOWNLOAD_TO_DEV) != HCCL_SUCCESS) {
                HCCL_ERROR("[IpcRemoteNotify] HrtIpcOpenNotifyWithFlag failed");
                THROW<InternalException>("[%s] HrtIpcOpenNotifyWithFlag failed.", __func__);
            }
        } else {
            if (HrtIpcOpenNotify(&handle, name) != HCCL_SUCCESS) {
                HCCL_ERROR("[IpcRemoteNotify] HrtIpcOpenNotify failed");
                THROW<InternalException>("[%s] HrtIpcOpenNotify failed.", __func__);
            }
        }
    }
    u64 notifyAddr = 0;
    if (HrtNotifyGetAddr(handle, notifyAddr) != HCCL_SUCCESS) {
        HCCL_ERROR("[IpcRemoteNotify] HrtNotifyGetAddr failed");
        THROW<InternalException>("[%s] HrtNotifyGetAddr failed.", __func__);
    }
    addr = notifyAddr;
    size = DevCapability::GetInstance().GetNotifySize();
    HCCL_INFO("IpcRemoteNotify[name=%s, handleAddr=0x%llx, id=%u, rmtPid=%u, rmtDevPhyId=%u, devUsed=%d, addr=0x%llx, "
                        "handle=%p]", name, handleAddr, id, rmtPid, rmtDevPhyId, devUsed, addr, handle);
}

void IpcRemoteNotify::Post(const Stream &stream) const
{
    HrtNotifyRecord(handle, stream.GetPtr());
}

string IpcRemoteNotify::Describe() const
{
    return StringFormat("IpcRemoteNotify[name=%s, handleAddr=0x%llx, id=%u, rmtPid=%u, rmtDevPhyId=%u, devUsed=%d, "
                        "handle=%p, addr=0x%llx, size=%llu]",
                        name, handleAddr, id, rmtPid, rmtDevPhyId, devUsed, handle, addr, size);
}

} // namespace Hccl
