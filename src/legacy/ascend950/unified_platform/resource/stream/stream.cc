/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#include "stream.h"
#include "log.h"
#include "binary_stream.h"
namespace Hccl {

Stream::Stream(aclrtStream ptr, bool isMaster) : ptr(ptr), selfOwned(false), isMaster_(isMaster)
{
    s32 streamId = -1;
    HcclResult ret = HrtGetStreamId(ptr, streamId);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("HrtGetStreamId failed in Stream constructor, ret=%d", ret);
    }
    id = static_cast<u32>(streamId);
    InitDevPhyId();
}

Stream::Stream(bool deviceUsed, bool isMaster) : selfOwned(true), devUsed(deviceUsed), isMaster_(isMaster)
{
    HcclResult ret = HCCL_SUCCESS;
    s32 streamId = -1;
    if (deviceUsed) {
        ret = HrtStreamCreateWithFlags(&ptr, HCCL_STREAM_PRIORITY_HIGH, ACL_STREAM_DEVICE_USE_ONLY);
        if (ret != HCCL_SUCCESS) {
            HCCL_ERROR("HrtStreamCreateWithFlags failed: %d", ret);
            throw std::runtime_error("HrtStreamCreateWithFlags failed");
        }
        ret = HrtStreamGetSqId(ptr, sqId);
        if (ret != HCCL_SUCCESS) {
            HCCL_ERROR("HrtStreamGetSqId failed: %d", ret);
            HrtStreamDestroy(ptr);
            throw std::runtime_error("HrtStreamGetSqId failed");
        }
        ret = HrtStreamGetCqId(ptr, cqId);
        if (ret != HCCL_SUCCESS) {
            HCCL_ERROR("HrtStreamGetCqId failed: %d", ret);
            HrtStreamDestroy(ptr);
            throw std::runtime_error("HrtStreamGetCqId failed");
        }
    } else {
        ret = HrtStreamCreateWithFlags(&ptr, HCCL_STREAM_PRIORITY_HIGH, ACL_STREAM_FAST_LAUNCH | ACL_STREAM_FAST_SYNC);
        if (ret != HCCL_SUCCESS) {
            HCCL_ERROR("HrtStreamCreateWithFlags failed: %d", ret);
            throw std::runtime_error("HrtStreamCreateWithFlags failed");
        }
        ret = HrtStreamSetMode(ptr, STREAM_MODE_STOP_ON_FAILURE);
        if (ret != HCCL_SUCCESS) {
            HCCL_ERROR("HrtStreamSetMode failed: %d", ret);
            HrtStreamDestroy(ptr);
            throw std::runtime_error("HrtStreamSetMode failed");
        }
    }
    ret = HrtGetStreamId(ptr, streamId);
    if (ret != HCCL_SUCCESS) {
        HCCL_ERROR("HrtGetStreamId failed: %d", ret);
        HrtStreamDestroy(ptr);
        throw std::runtime_error("HrtGetStreamId failed");
    }
    id = static_cast<u32>(streamId);
    InitDevPhyId();
}

Stream::~Stream()
{
    if (selfOwned) {
        (void)HrtStreamDestroy(ptr);
    }
}

void Stream::SetStmMode(u64 stmMode)
{
    mode = stmMode;
}

aclrtStream Stream::GetPtr() const
{
    return ptr;
}

u32 Stream::GetId() const
{
    return id;
}

u32 Stream::GetSqId() const
{
    return sqId;
}

bool Stream::IsMaster() const
{
    return isMaster_;
}

bool Stream::IsSelfOwned() const
{
    return selfOwned;
}

u64 Stream::GetMode() const
{
    return mode;
}

std::vector<char> Stream::GetUniqueId() const
{
    std::vector<char> result;

    BinaryStream binaryStream;
    binaryStream << id;
    binaryStream << sqId;
    binaryStream << devPhyId;    
    binaryStream << cqId;
    binaryStream.Dump(result);
    HCCL_INFO("Stream::GetUniqueId:%s:data=%s", Describe().c_str(), Bytes2hex(result.data(), result.size()).c_str());
    return result;
}

std::string Stream::Describe() const
{
    return StringFormat("Stream[ptr=%p, id=%u, sqId=%u, selfOwned=%u, devUsed=%d, devPhyId=%u]", ptr, id, sqId,
                        selfOwned, devUsed, devPhyId);
}

void Stream::InitDevPhyId()
{
    s32 deviceId = 0;
    (void)HrtGetDevice(deviceId);
    DevId devId = 0;
    (void)HrtGetDevicePhyIdByIndex(deviceId, devId);
    devPhyId = devId;
}

} // namespace Hccl