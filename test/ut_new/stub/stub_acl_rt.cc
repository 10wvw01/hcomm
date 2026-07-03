/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "acl/acl_rt.h"

// Auto-generated stub for ACL Runtime APIs (acl/acl_rt.h).
// Source: legacy test/ut/stub/llt_hccl_stub*.cc.
// Order follows the declaration order in acl_rt.h.
//
// 复杂函数体（依赖 hccl 内部符号如 stream_class / g_tidStreamMap）暂简化为
// return ACL_SUCCESS;，原始实现见 legacy stub。后续可逐步迁移或链接时
// 通过 -Wl,--allow-multiple-definition 优先解析老 stub。

// ---- from acl_rt.h ----
aclError aclrtSetExceptionInfoCallback(aclrtExceptionInfoCallback callback)
{
    return ACL_ERROR_NONE;
}

// ---- from acl_rt.h ----
aclError aclrtSubscribeReport(uint64_t threadId, aclrtStream stream)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtLaunchCallback(aclrtCallback fn, void *userData, aclrtCallbackBlockType blockType, aclrtStream stream)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtProcessReport(int32_t timeout)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtUnSubscribeReport(uint64_t threadId, aclrtStream stream)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtCreateContext(aclrtContext *ctx, int32_t deviceId)
{
    static int rtCtx = 0;
    *ctx = &rtCtx;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtDestroyContext(aclrtContext ctx)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtSetCurrentContext(aclrtContext ctx)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetCurrentContext(aclrtContext *ctx)
{
    void* tmp;
    *ctx = tmp;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtSetDevice( int32_t deviceId )
{
    current_dev = deviceId;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtResetDevice(int32_t deviceId)
{
    current_dev = deviceId;

    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetDevice( int32_t* device )
{
    *device = current_dev;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetDeviceCount(uint32_t *count)
{
    /*打桩函数先默认设备上芯片数量为8*/
    *count = 8;

    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtCreateEvent(aclrtEvent *event)
{
    /*
    1、原来的event机制需要使用者确保先下发record然后再下发wait。新的event机制没有这种限制，与notify流程类似。故打桩直接使用notify机制
    2、event为软件资源，与device无关。为了复用notify已有机制，不关注device id默认填0。*/
    return aclrtCreateNotify((aclrtNotify *)event, 0UL);
}

// ---- from acl_rt.h ----
aclError aclrtCreateEventWithFlag(aclrtEvent *event, uint32_t flag)
{
    return aclrtCreateEvent(event);
}

// ---- from acl_rt.h ----
aclError aclrtCreateEventExWithFlag(aclrtEvent *event, uint32_t flag)
{
    return aclrtCreateNotify((aclrtNotify *)event, 0UL);
}

// ---- from acl_rt.h ----
aclError aclrtRecordEvent(aclrtEvent event, aclrtStream stream)
{
    /*异步下发record后返回*/
    return aclrtRecordNotify((aclrtNotify)event, stream);
}

// ---- from acl_rt.h ----
aclError aclrtResetEvent(aclrtEvent event, aclrtStream stream)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtQueryEventStatus(aclrtEvent event, aclrtEventRecordedStatus *status)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMalloc(void **devPtr, size_t size, aclrtMemMallocPolicy policy)
{
    if (devPtr == nullptr) {
        return ACL_ERROR_RT_PARAM_INVALID;
    }
    if (policy > ACL_MEM_ACCESS_USER_SPACE_READONLY) {
        return ACL_ERROR_RT_PARAM_INVALID;
    }

    *devPtr = malloc(size);
    return (*devPtr == nullptr) ? ACL_ERROR_RT_MEMORY_ALLOCATION : ACL_ERROR_NONE;
}

// ---- from acl_rt.h ----
aclError aclrtMallocWithCfg(void **devPtr, size_t size, aclrtMemMallocPolicy policy, aclrtMallocConfig *cfg)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMallocForTaskScheduler(void **devPtr, size_t size, aclrtMemMallocPolicy policy, aclrtMallocConfig *cfg)
{
    return aclrtMallocWithCfg(devPtr, size, policy, cfg);
}

// ---- from acl_rt.h ----
aclError aclrtMallocHostWithCfg(void **hostPtr, uint64_t size, aclrtMallocConfig *cfg)
{
    void* buf = NULL;

    if (!hostPtr) {
        return ACL_ERROR_RT_PARAM_INVALID;
    }

    if (cfg == nullptr || cfg->attrs == nullptr) {
        return ACL_ERROR_RT_PARAM_INVALID;
    }

    uint16_t moduleId = 0;
    for (uint32_t i = 0U; i < cfg->numAttrs; i++) {
        aclrtMallocAttribute* attr = &(cfg->attrs[i]);
        if (attr->attr == ACL_RT_MEM_ATTR_MODULE_ID) {
            moduleId = attr->value.moduleId;
            break;
        }
    }
    if (moduleId != HCCL) {
        return ACL_ERROR_RT_PARAM_INVALID;
    }

    buf = malloc(size);

    if (buf == nullptr) {
        return ACL_ERROR_RT_MEMORY_ALLOCATION;
    }

    *hostPtr = buf;

    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtPointerGetAttributes(const void *ptr, aclrtPtrAttributes *attributes)
{
    //桩函数固定反回2M的页表大小
    attributes->pageSize = 1;

    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtHostRegister(void *ptr, uint64_t size, aclrtHostRegisterType type, void **devPtr)
{
    *devPtr = ptr;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtHostUnregister(void *ptr)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtStreamGetId(aclrtStream stream, int32_t *streamId)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtFree( void* devPtr )
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtFreeHost( void* hostPtr )
{
    if (!hostPtr)
    {
        return ACL_ERROR_RT_PARAM_INVALID;
    }

    free(hostPtr);

    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMemcpy(void *dst, size_t destMax, const void *src, size_t count, aclrtMemcpyKind kind)
{
    aclError ret;

    ret = (aclError)memcpy_s(dst, count, src, count);

    if (ret)
    {
        return ACL_ERROR_RT_PARAM_INVALID;
    }

    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMemset(void *devPtr, size_t maxCount, int32_t value, size_t count)
{
  if (maxCount == 321) {
    return -1;
  }
  return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMemcpyAsync( void *dst, size_t destMax, const void *src, size_t count, aclrtMemcpyKind kind, aclrtStream stream)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtReserveMemAddress(void **virPtr, size_t size, size_t alignment, void *expectPtr, uint64_t flags)
{
    (void)virPtr;
    (void)size;
    (void)alignment;
    (void)expectPtr;
    (void)flags;
    return ACL_SUCCESS;;
}

// ---- from acl_rt.h ----
aclError aclrtReleaseMemAddress(void *virPtr)
{
    (void)virPtr;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMemRetainAllocationHandle(void *virPtr, aclrtDrvMemHandle *handle)
{
    (void)virPtr;
    (void)handle;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMemGetAddressRange(void *ptr, void **baseUserVa, size_t *baseVaSize)
{
    (void)ptr;
    (void)baseUserVa;
    (void)baseVaSize;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtReserveMemAddressNoUCMemory(void **virPtr, size_t size, size_t alignment, void *expectPtr, uint64_t flags)
{
    (void)virPtr;
    (void)size;
    (void)alignment;
    (void)expectPtr;
    (void)flags;
    return ACL_SUCCESS;;
}

// ---- from acl_rt.h ----
aclError aclrtMallocPhysical(aclrtDrvMemHandle *handle, size_t size, const aclrtPhysicalMemProp *prop, uint64_t flags)
{
    (void)handle;
    (void)size;
    (void)prop;
    (void)flags;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtFreePhysical(aclrtDrvMemHandle handle)
{
    (void)handle;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMapMem(void *virPtr, size_t size, size_t offset, aclrtDrvMemHandle handle, uint64_t flags)
{
    (void)virPtr;
    (void)size;
    (void)offset;
    (void)handle;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtUnmapMem(void *devPtr)
{
    (void)devPtr;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtCreateStream(aclrtStream *stream)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtCreateStreamWithConfig(aclrtStream *stream, uint32_t priority, uint32_t flag)
{
    return aclrtCreateStream(stream);
}

// ---- from acl_rt.h ----
aclError aclrtDestroyStream(aclrtStream stream)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtDestroyStreamForce(aclrtStream stream)
{
    return aclrtDestroyStream(stream);
}

// ---- from acl_rt.h ----
aclError aclrtSynchronizeStream(aclrtStream stream)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtSynchronizeStreamWithTimeout(aclrtStream stream, int32_t timeout)
{
    return aclrtSynchronizeStream(stream);
}

// ---- from acl_rt.h ----
aclError aclrtStreamWaitEvent(aclrtStream stream, aclrtEvent event)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtDeviceEnablePeerAccess(int32_t devIdDes, u32 flag)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtDeviceDisablePeerAccess(int32_t devicePhyId)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetMemInfo(aclrtMemAttr attr, size_t *free, size_t *total)
{
    *total = 64 * GIGABYTE_TO_BYTE;
    *free = 50 * GIGABYTE_TO_BYTE;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetOpTimeOutInterval(uint64_t *interval)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtSetDeviceSatMode(aclrtFloatOverflowMode mode)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetDeviceSatMode(aclrtFloatOverflowMode * floatOverflowMode)
{
    *floatOverflowMode = ACL_RT_OVERFLOW_MODE_INFNAN;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtBinaryUnLoad(aclrtBinHandle binHandle)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtBinaryGetFunction(const aclrtBinHandle binHandle, const char *kernelName, aclrtFuncHandle *funcHandle)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMemExportToShareableHandle(aclrtDrvMemHandle handle, aclrtMemHandleType handleType, uint64_t flags, uint64_t *shareableHandle)
{
    (void)handle;
    (void)handleType;
    (void)flags;
    (void)shareableHandle;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMemImportFromShareableHandle(uint64_t shareableHandle, int32_t deviceId, aclrtDrvMemHandle *handle)
{
    (void)shareableHandle;
    (void)deviceId;
    (void)handle;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMemSetPidToShareableHandle(uint64_t shareableHandle, int32_t *pid, size_t pidNum)
{
    (void)shareableHandle;
    (void)pid;
    (void)pidNum;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMemGetAllocationGranularity(aclrtPhysicalMemProp *prop, aclrtMemGranularityOptions option, size_t *granularity)
{
    (void)prop;
    (void)option;
    if(granularity != nullptr) {
        *granularity = 2097152;
    }
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtDeviceGetBareTgid(s32 *pid)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtStreamAbort(aclrtStream stream)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtBinaryLoadFromFile(const char* binPath, aclrtBinaryLoadOptions *options, aclrtBinHandle *binHandle)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetFunctionAddr(aclrtFuncHandle funcHandle, void **aicAddr, void **aivAddr)
{
    static int i = 0;
    *aivAddr = &i;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtMemcpyAsyncWithOffset(void **dst, size_t destMax, size_t dstDataOffset, const void **src, size_t cnt, size_t srcDataOffset, aclrtMemcpyKind kind, aclrtStream stm)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtKernelArgsInit(aclrtFuncHandle funcHandle, aclrtArgsHandle *argsHandle)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtKernelArgsAppend(aclrtArgsHandle argsHandle, void *param, size_t paramSize, aclrtParamHandle *paramHandle)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtKernelArgsAppendPlaceHolder(aclrtArgsHandle argsHandle, aclrtParamHandle *paramHandle)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtKernelArgsGetPlaceHolderBuffer(aclrtArgsHandle argsHandle, aclrtParamHandle paramHandle, size_t dataSize, void **bufferAddr)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtLaunchKernelWithConfig(aclrtFuncHandle funcHandle, uint32_t numBlocks, aclrtStream stream, aclrtLaunchKernelCfg *cfg, aclrtArgsHandle argsHandle, void *reserve)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtKernelArgsFinalize(aclrtArgsHandle argsHandle)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetStreamAvailableNum(uint32_t *streamCount)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtSetStreamAttribute(aclrtStream stream, aclrtStreamAttr stmAttrType, aclrtStreamAttrValue *value)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetStreamAttribute(aclrtStream stream, aclrtStreamAttr stmAttrType, aclrtStreamAttrValue *value)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtCreateNotify(aclrtNotify *notify, uint64_t flag)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtDestroyNotify(aclrtNotify notify)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtRecordNotify(aclrtNotify notify, aclrtStream stream)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtWaitAndResetNotify(aclrtNotify notify, aclrtStream stream, uint32_t timeout)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetNotifyId(aclrtNotify notify, uint32_t *notifyId)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetEventId(aclrtEvent event, uint32_t *eventId)
{
    *eventId = 0;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetDeviceInfo(uint32_t deviceId, aclrtDevAttr attr, int64_t *value)
{
    if (attr == ACL_DEV_ATTR_PHY_CHIP_ID) {
        *value = deviceId;
    } else if (attr == ACL_DEV_ATTR_AICORE_CORE_NUM || attr == ACL_DEV_ATTR_VECTOR_CORE_NUM) {
        *value = 32;
    } else if (attr == ACL_DEV_ATTR_SUPER_POD_DEVIDE_ID || attr == ACL_DEV_ATTR_SUPER_POD_SERVER_ID ||
               attr == ACL_DEV_ATTR_SUPER_POD_ID) {
        *value = 1;
    } else if (attr = ACL_DEV_ATTR_SMP_ID) {
        *value = 0;
    } else {
        return 1;
    }
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtReduceAsync(void *dst, const void *src, uint64_t count, aclrtReduceKind kind, aclDataType type, aclrtStream stream, void *reserve)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetDeviceResLimit(int32_t deviceId, aclrtDevResLimitType type, uint32_t* value)
{
    *value = 48;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetResInCurrentThread(aclrtDevResLimitType type, uint32_t *value)
{
    *value = 48;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtActiveStream(aclrtStream activeStream, aclrtStream stream)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtBinaryLoadFromData(const void *data, size_t length, const aclrtBinaryLoadOptions *options, aclrtBinHandle *binHandle)
{
    static int i = 0;
    *binHandle = &i;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetDevicesTopo(uint32_t devId, uint32_t otherDevId, uint64_t *value)
{
    if (chip_type_stub[0] == static_cast<s32>(DevType::DEV_TYPE_910B)) {

        if ((devId / 8)  != (otherDevId / 8)) {
            *value = ACL_RT_DEVS_TOPOLOGY_PIX; // PXI
        } else {
            *value = ACL_RT_DEVS_TOPOLOGY_HCCS; // HCCS
        }
    }
    if (chip_type_stub[0] == static_cast<s32>(DevType::DEV_TYPE_910_93))
    {
        // 0-1 2-3 4-5 6-7
        int32_t diff = static_cast<int32_t>(devId) - static_cast<int32_t>(otherDevId);
        if ((abs(diff) == 1) && ((devId + otherDevId) % 4 == 1)) {
            *value = ACL_RT_DEVS_TOPOLOGY_SIO;     // SIO
        } else {
            *value = ACL_RT_DEVS_TOPOLOGY_HCCS_SW;     // HCCS_SW
        }
        return ACL_SUCCESS;
    }

    if ( (gBoardId == 0x1E ||  gIsVM == 1 ) || (devId / 4)  != (otherDevId / 4)) // 若当前为标卡/虚拟机/非同一clustor
    {
        *value = ACL_RT_DEVS_TOPOLOGY_PIX; // PXI
    } else {
        *value = ACL_RT_DEVS_TOPOLOGY_HCCS; // HCCS
    }

    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtIpcMemGetExportKey(void *ptr, size_t byteCount, char *name, size_t nameLen, uint64_t flag)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtIpcMemClose(const char *key)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtIpcMemImportByKey(void **ptr, const char *name, uint64_t flag)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtIpcMemSetImportPid(const char *key, int32_t *pid, size_t num)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtIpcMemSetAttr(const char *key, aclrtIpcMemAttrType type, uint64_t attr)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtIpcMemImportPidInterServer(const char *name, aclrtServerPid *serverPids, size_t num)
{
    const aclrtServerPid &rtServerPid = *serverPids;
    return aclrtIpcMemSetImportPid(name, rtServerPid.pid, rtServerPid.num);
}

// ---- from acl_rt.h ----
aclError aclrtNotifyBatchReset(aclrtNotify *notifies, size_t num)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtNotifyGetExportKey(aclrtNotify notify, char *name, size_t len, uint64_t flag)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtNotifyImportByKey(aclrtNotify *notify, const char *name, uint64_t flag)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtNotifySetImportPid(aclrtNotify notify, int32_t *pid, size_t num)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtNotifySetImportPidInterServer(aclrtNotify notify, aclrtServerPid *serverPids, size_t num)
{
    const aclrtServerPid &serverPid = *serverPids;
    return aclrtNotifySetImportPid(notify, serverPid.pid, serverPid.num);
}

// ---- from acl_rt.h ----
aclError aclmdlRICaptureGetInfo(aclrtStream stream, aclmdlRICaptureStatus *status, aclmdlRI *modelRI)
{
    *modelRI = &rtModelFake;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclmdlRICaptureThreadExchangeMode(aclmdlRICaptureMode *mode)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclmdlRIBindStream(aclmdlRI modelRI, aclrtStream stream, uint32_t flag)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclmdlRIUnbindStream(aclmdlRI modelRI, aclrtStream stream)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetLogicDevIdByPhyDevId(const int32_t phyDevId, int32_t *const logicDevId)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtGetPhyDevIdByLogicDevId(int32_t logicDevId, int32_t *const phyDevId)
{
    if (gBoardId == 0x2000) {
        *phyDevId = logicDevId * 2;
        return ACL_SUCCESS;
    }

    *phyDevId = logicDevId;
    if (gDevPhyId) {
        *phyDevId = static_cast<int32_t>(gDevPhyId);
    }
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtLaunchKernelWithHostArgs(aclrtFuncHandle funcHandle, uint32_t numBlocks, aclrtStream stream, aclrtLaunchKernelCfg *cfg, void *hostArgs, size_t argsSize, aclrtPlaceHolderInfo *placeHolderArray, size_t placeHolderNum)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtCtxGetFloatOverflowAddr(void **overflowAddr)
{
  *overflowAddr = (void *)0x1;
  return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtRegDeviceStateCallback(const char *regName, aclrtDeviceStateCallback callback, void *args)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtSetDeviceTaskAbortCallback(const char_t *moduleName, aclrtDeviceTaskAbortCallback callback, void *args)
{
    // TODO: original impl in legacy stub depends on hccl internals.
    // Simplified for standalone compilation.
    (void)0;  // suppress unused warnings
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtDevicePeerAccessStatus(int32_t deviceId, int32_t peerDeviceId, int32_t *status)
{
    *status = 1;
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtStreamStop(aclrtStream stream)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtSnapShotCallbackRegister(aclrtSnapShotStage stage, aclrtSnapShotCallBack callback, void *args)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtSnapShotCallbackUnregister(aclrtSnapShotStage stage, aclrtSnapShotCallBack callback)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclrtCacheLastTaskExtendInfo(const char *tag, size_t tagLen)
{
    return ACL_SUCCESS;
}

// ---- from acl_rt.h ----
aclError aclmdlRIDestroyRegisterCallback(aclmdlRI modelRI, aclrtCallback func, void *ptr)
{
    return ACL_SUCCESS;
}

