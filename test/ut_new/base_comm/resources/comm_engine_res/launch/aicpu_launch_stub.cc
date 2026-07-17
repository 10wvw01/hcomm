/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <cstring>
#include <cerrno>
#include <cstddef>
#include <cstdlib>
#include <new>
#include "hccl/base.h"
#include "acl/acl_rt.h"
#include "hccl_common.h"
#include "adapter_rts_common.h"
#include "stream_pub.h"
#include "mem_device_pub.h"
#include "notify_manager.h"
#include "comm_configer.h"
#include "aicpu_launch_manager.h"

#ifndef errno_t
typedef int errno_t;
#endif

extern "C" {
int strncpy_s(char *dest, size_t destMax, const char *src, size_t count)
{
    if (dest == nullptr || src == nullptr || destMax == 0 || count > destMax) {
        return EINVAL;
    }
    strncpy(dest, src, count);
    if (count < destMax) {
        dest[count] = '\0';
    }
    return 0;
}

errno_t memset_s(void *dest, size_t destMax, int c, size_t count)
{
    if (dest == nullptr || destMax < count) {
        return EINVAL;
    }
    memset(dest, c, count);
    return 0;
}

errno_t memcpy_s(void *dest, size_t destMax, const void *src, size_t count)
{
    if (dest == nullptr || src == nullptr || destMax < count) {
        return EINVAL;
    }
    memcpy(dest, src, count);
    return 0;
}

errno_t memmove_s(void *dest, size_t destMax, const void *src, size_t count)
{
    if (dest == nullptr || src == nullptr || destMax < count) {
        return EINVAL;
    }
    memmove(dest, src, count);
    return 0;
}

errno_t strcpy_s(char *strDest, size_t destMax, const char *strSrc)
{
    if (strDest == nullptr || strSrc == nullptr || destMax == 0) {
        return EINVAL;
    }
    strncpy(strDest, strSrc, destMax - 1);
    strDest[destMax - 1] = '\0';
    return 0;
}

errno_t strcat_s(char *strDest, size_t destMax, const char *strSrc)
{
    if (strDest == nullptr || strSrc == nullptr || destMax == 0) {
        return EINVAL;
    }
    size_t len = strlen(strDest);
    if (len >= destMax) {
        return EINVAL;
    }
    strncat(strDest, strSrc, destMax - len - 1);
    return 0;
}
}

HcclResult hrtStreamSetMode(HcclRtStream stream, const uint64_t stmMode)
{
    return HCCL_SUCCESS;
}

HcclResult hrtMemSyncCopy(void *dst, uint64_t destMax, const void *src, uint64_t count, HcclRtMemcpyKind kind)
{
    if (dst != nullptr && src != nullptr) {
        memcpy(dst, src, static_cast<size_t>(count));
    }
    return HCCL_SUCCESS;
}

HcclResult hcclStreamSynchronize(HcclRtStream stream, s32 execTimeOut)
{
    return HCCL_SUCCESS;
}

HcclResult hrtGetDevice(s32 *deviceLogicId)
{
    if (deviceLogicId != nullptr) {
        *deviceLogicId = 0;
    }
    return HCCL_SUCCESS;
}

HcclResult hrtGetDeviceType(DevType &devType)
{
    devType = DevType::DEV_TYPE_910;
    return HCCL_SUCCESS;
}

uint64_t hrtMsprofSysCycleTime()
{
    return 0;
}

bool HcclCheckLogLevel(int logType, int moduleId)
{
    return false;
}

bool IsErrorToWarn()
{
    return false;
}

namespace hccl {

Stream::Stream() : stream_(nullptr), device_id_(0), stream_owner_(false), streamId_(0),
    isMainStream_(false), modeGotFlag_(false), streamMode_(0), sqId_(0), ctx_(nullptr),
    cqId_(0), logicCqid_(0), sqeContext_(nullptr), cqeContext_(nullptr)
{
}

Stream::Stream(const Stream &that) : stream_(that.stream_), device_id_(that.device_id_),
    stream_owner_(false), streamId_(that.streamId_), isMainStream_(that.isMainStream_),
    modeGotFlag_(that.modeGotFlag_), streamMode_(that.streamMode_), sqId_(that.sqId_),
    ctx_(that.ctx_), cqId_(that.cqId_), logicCqid_(that.logicCqid_),
    sqeContext_(that.sqeContext_), cqeContext_(that.cqeContext_),
    streamInfo_(that.streamInfo_)
{
}

Stream::Stream(Stream &&that) : stream_(that.stream_), device_id_(that.device_id_),
    stream_owner_(that.stream_owner_), streamId_(that.streamId_),
    isMainStream_(that.isMainStream_), modeGotFlag_(that.modeGotFlag_),
    streamMode_(that.streamMode_), sqId_(that.sqId_), ctx_(that.ctx_),
    cqId_(that.cqId_), logicCqid_(that.logicCqid_),
    sqeContext_(that.sqeContext_), cqeContext_(that.cqeContext_),
    streamInfo_(that.streamInfo_)
{
    that.stream_ = nullptr;
    that.stream_owner_ = false;
}

Stream::Stream(const StreamType streamType, bool isMainStream) : stream_(nullptr),
    device_id_(0), stream_owner_(true), streamId_(0), isMainStream_(isMainStream),
    modeGotFlag_(false), streamMode_(0), sqId_(0), ctx_(nullptr), cqId_(0),
    logicCqid_(0), sqeContext_(nullptr), cqeContext_(nullptr)
{
    static char dummyStream[64] = {0};
    stream_ = dummyStream;
}

Stream::Stream(const rtStream_t rtStream, bool isMainStream) : stream_(rtStream),
    device_id_(0), stream_owner_(false), streamId_(0), isMainStream_(isMainStream),
    modeGotFlag_(false), streamMode_(0), sqId_(0), ctx_(nullptr), cqId_(0),
    logicCqid_(0), sqeContext_(nullptr), cqeContext_(nullptr)
{
}

Stream::~Stream()
{
}

Stream &Stream::operator=(const Stream &that)
{
    if (this != &that) {
        stream_ = that.stream_;
        device_id_ = that.device_id_;
        stream_owner_ = false;
        streamId_ = that.streamId_;
        isMainStream_ = that.isMainStream_;
        sqId_ = that.sqId_;
        cqId_ = that.cqId_;
        logicCqid_ = that.logicCqid_;
        streamInfo_ = that.streamInfo_;
    }
    return *this;
}

Stream Stream::operator=(Stream &&that)
{
    if (this != &that) {
        stream_ = that.stream_;
        device_id_ = that.device_id_;
        stream_owner_ = that.stream_owner_;
        streamId_ = that.streamId_;
        isMainStream_ = that.isMainStream_;
        sqId_ = that.sqId_;
        cqId_ = that.cqId_;
        logicCqid_ = that.logicCqid_;
        streamInfo_ = that.streamInfo_;
        that.stream_ = nullptr;
        that.stream_owner_ = false;
    }
    return *this;
}

DeviceMem::DeviceMem(void *ptr, u64 size, bool owner) : ptr_(ptr), size_(size), owner_(owner)
{
}

DeviceMem::DeviceMem(const DeviceMem &that) : ptr_(that.ptr_), size_(that.size_), owner_(false)
{
}

DeviceMem::DeviceMem(DeviceMem &&that) noexcept : ptr_(that.ptr_), size_(that.size_),
    owner_(that.owner_)
{
    that.ptr_ = nullptr;
    that.size_ = 0;
    that.owner_ = false;
}

DeviceMem::DeviceMem(u64 size) : ptr_(nullptr), size_(size), owner_(true)
{
    if (size > 0) {
        ptr_ = malloc(static_cast<size_t>(size));
    }
}

DeviceMem::~DeviceMem()
{
    if (owner_ && ptr_ != nullptr) {
        ::free(ptr_);
        ptr_ = nullptr;
    }
}

void DeviceMem::free()
{
    if (owner_ && ptr_ != nullptr) {
        ::free(ptr_);
    }
    ptr_ = nullptr;
    size_ = 0;
    owner_ = false;
}

DeviceMem DeviceMem::alloc(u64 size, bool level2Address)
{
    DeviceMem mem(size);
    return mem;
}

HcclResult DeviceMem::alloc(DeviceMem &mem, u64 size, bool level2Address)
{
    mem = DeviceMem(size);
    return HCCL_SUCCESS;
}

DeviceMem DeviceMem::create(void *ptr, u64 size)
{
    return DeviceMem(ptr, size, false);
}

DeviceMem DeviceMem::operator=(DeviceMem &&that)
{
    if (this != &that) {
        if (owner_ && ptr_ != nullptr) {
            ::free(ptr_);
        }
        ptr_ = that.ptr_;
        size_ = that.size_;
        owner_ = that.owner_;
        that.ptr_ = nullptr;
        that.size_ = 0;
        that.owner_ = false;
    }
    return *this;
}

DeviceMem &DeviceMem::operator=(const DeviceMem &that)
{
    if (this != &that) {
        if (owner_ && ptr_ != nullptr) {
            ::free(ptr_);
        }
        ptr_ = that.ptr_;
        size_ = that.size_;
        owner_ = false;
    }
    return *this;
}

DeviceMem DeviceMem::range(u64 offset, u64 size) const
{
    if (ptr_ == nullptr || offset + size > size_) {
        return DeviceMem();
    }
    return DeviceMem(static_cast<uint8_t*>(ptr_) + offset, size, false);
}

CommConfiger &CommConfiger::GetInstance()
{
    static CommConfiger instance;
    return instance;
}

s32 CommConfiger::GetCommConfigExecTimeOut(const std::string &identifier)
{
    return 120;
}

std::string NotifyManager::GetBinNotifys(std::vector<std::unique_ptr<LocalNotify>> &newNotifys,
    const NotifyLoadType notifyType)
{
    return "mock_notify_uid";
}

HcclResult NotifyManager::ParseBinNotifys(const std::string &uniqueIdStr,
    std::vector<std::unique_ptr<LocalNotify>> &newNotifys)
{
    return HCCL_SUCCESS;
}

HcclResult AicpuAclKernelLaunch(const rtStream_t stm, void *addr, u32 size, aclrtBinHandle binHandle,
    const std::string &kernelName, bool isInitTask, u16 timeOut,
    void *tilingDataPtr, u32 tilingDataSize)
{
    return HCCL_SUCCESS;
}

HcclResult AicpuAclKernelLaunchV2(const rtStream_t stm, void *addr, u32 size,
    aclrtBinHandle binHandle, const std::string &kernelName, bool isInitTask, u16 timeOut,
    void *tilingDataPtr, u32 tilingDataSize, const std::string &identify)
{
    return HCCL_SUCCESS;
}

}

extern "C" {
void HcommProfilingReportKernel(uint64_t beginTime, const char *kernelName)
{
}
}
