/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef UT_STUB_ACL_RT_H
#define UT_STUB_ACL_RT_H

#include "gmock/gmock.h"
#include "acl/acl_rt.h"

class MockAclRt {
public:
    MOCK_METHOD(aclError, aclrtSetDevice, (int32_t deviceId));
    MOCK_METHOD(aclError, aclrtResetDevice, (int32_t deviceId));
    MOCK_METHOD(aclError, aclrtGetDevice, (int32_t *device));
    MOCK_METHOD(aclError, aclrtGetDeviceCount, (uint32_t *count));
    MOCK_METHOD(aclError, aclrtSetExceptionInfoCallback, (aclrtExceptionInfoCallback callback));
    MOCK_METHOD(aclError, aclrtGetDeviceInfo, (uint32_t deviceId, aclrtDevAttr attr, int64_t *value));
    MOCK_METHOD(aclError, aclrtDeviceEnablePeerAccess, (int32_t peerDeviceId, uint32_t flags));
    MOCK_METHOD(aclError, aclrtDeviceDisablePeerAccess, (int32_t devicePhyId));
    MOCK_METHOD(aclError, aclrtDevicePeerAccessStatus, (int32_t deviceId, int32_t peerDeviceId, int32_t *status));
    MOCK_METHOD(aclError, aclrtGetDeviceResLimit, (int32_t deviceId, aclrtDevResLimitType type, uint32_t *value));
    MOCK_METHOD(aclError, aclrtGetResInCurrentThread, (aclrtDevResLimitType type, uint32_t *value));
    MOCK_METHOD(aclError, aclrtDeviceGetBareTgid, (int32_t *pid));
    MOCK_METHOD(aclError, aclrtGetLogicDevIdByPhyDevId, (const int32_t phyDevId, int32_t *const logicDevId));
    MOCK_METHOD(aclError, aclrtGetPhyDevIdByLogicDevId, (int32_t logicDevId, int32_t *const phyDevId));
    MOCK_METHOD(aclError, aclrtRegDeviceStateCallback, (const char *regName, aclrtDeviceStateCallback callback, void *args));
    MOCK_METHOD(aclError, aclrtSetDeviceTaskAbortCallback, (const char *regName, aclrtDeviceTaskAbortCallback callback, void *args));
    MOCK_METHOD(aclError, aclrtSetDeviceSatMode, (aclrtFloatOverflowMode mode));
    MOCK_METHOD(aclError, aclrtGetDeviceSatMode, (aclrtFloatOverflowMode *floatOverflowMode));
    MOCK_METHOD(aclError, aclrtGetOpTimeOutInterval, (uint64_t *interval));
    MOCK_METHOD(aclError, aclrtGetDevicesTopo, (uint32_t devId, uint32_t otherDevId, uint64_t *value));

    MOCK_METHOD(aclError, aclrtCreateContext, (aclrtContext *ctx, int32_t deviceId));
    MOCK_METHOD(aclError, aclrtDestroyContext, (aclrtContext ctx));
    MOCK_METHOD(aclError, aclrtSetCurrentContext, (aclrtContext ctx));
    MOCK_METHOD(aclError, aclrtGetCurrentContext, (aclrtContext *ctx));
    MOCK_METHOD(aclError, aclrtCtxGetFloatOverflowAddr, (void **overflowAddr));

    MOCK_METHOD(aclError, aclrtCreateStream, (aclrtStream *stream));
    MOCK_METHOD(aclError, aclrtCreateStreamWithConfig, (aclrtStream *stream, uint32_t priority, uint32_t flag));
    MOCK_METHOD(aclError, aclrtDestroyStream, (aclrtStream stream));
    MOCK_METHOD(aclError, aclrtDestroyStreamForce, (aclrtStream stream));
    MOCK_METHOD(aclError, aclrtSynchronizeStream, (aclrtStream stream));
    MOCK_METHOD(aclError, aclrtSynchronizeStreamWithTimeout, (aclrtStream stream, int32_t timeout));
    MOCK_METHOD(aclError, aclrtStreamWaitEvent, (aclrtStream stream, aclrtEvent event));
    MOCK_METHOD(aclError, aclrtStreamGetId, (aclrtStream stream, int32_t *streamId));
    MOCK_METHOD(aclError, aclrtStreamAbort, (aclrtStream stream));
    MOCK_METHOD(aclError, aclrtStreamStop, (aclrtStream stream));
    MOCK_METHOD(aclError, aclrtGetStreamAvailableNum, (uint32_t *streamCount));
    MOCK_METHOD(aclError, aclrtSetStreamAttribute, (aclrtStream stream, aclrtStreamAttr stmAttrType, aclrtStreamAttrValue *value));
    MOCK_METHOD(aclError, aclrtGetStreamAttribute, (aclrtStream stream, aclrtStreamAttr stmAttrType, aclrtStreamAttrValue *value));
    MOCK_METHOD(aclError, aclrtActiveStream, (aclrtStream activeStream, aclrtStream stream));
    MOCK_METHOD(aclError, aclrtSubscribeReport, (uint64_t threadId, aclrtStream stream));
    MOCK_METHOD(aclError, aclrtLaunchCallback, (aclrtCallback fn, void *userData, aclrtCallbackBlockType blockType, aclrtStream stream));
    MOCK_METHOD(aclError, aclrtProcessReport, (int32_t timeout));
    MOCK_METHOD(aclError, aclrtUnSubscribeReport, (uint64_t threadId, aclrtStream stream));

    MOCK_METHOD(aclError, aclrtCreateEvent, (aclrtEvent *event));
    MOCK_METHOD(aclError, aclrtCreateEventWithFlag, (aclrtEvent *event, uint32_t flag));
    MOCK_METHOD(aclError, aclrtCreateEventExWithFlag, (aclrtEvent *event, uint32_t flag));
    MOCK_METHOD(aclError, aclrtRecordEvent, (aclrtEvent event, aclrtStream stream));
    MOCK_METHOD(aclError, aclrtResetEvent, (aclrtEvent event, aclrtStream stream));
    MOCK_METHOD(aclError, aclrtQueryEventStatus, (aclrtEvent event, aclrtEventRecordedStatus *status));
    MOCK_METHOD(aclError, aclrtGetEventId, (aclrtEvent event, uint32_t *eventId));

    MOCK_METHOD(aclError, aclrtCreateNotify, (aclrtNotify *notify, uint64_t flag));
    MOCK_METHOD(aclError, aclrtDestroyNotify, (aclrtNotify notify));
    MOCK_METHOD(aclError, aclrtRecordNotify, (aclrtNotify notify, aclrtStream stream));
    MOCK_METHOD(aclError, aclrtWaitAndResetNotify, (aclrtNotify notify, aclrtStream stream, uint32_t timeout));
    MOCK_METHOD(aclError, aclrtGetNotifyId, (aclrtNotify notify, uint32_t *notifyId));
    MOCK_METHOD(aclError, aclrtNotifyBatchReset, (aclrtNotify *notifies, size_t num));
    MOCK_METHOD(aclError, aclrtNotifyGetExportKey, (aclrtNotify notify, char *name, size_t len, uint64_t flag));
    MOCK_METHOD(aclError, aclrtNotifyImportByKey, (aclrtNotify *notify, const char *name, uint64_t flag));
    MOCK_METHOD(aclError, aclrtNotifySetImportPid, (aclrtNotify notify, int32_t *pid, size_t num));
    MOCK_METHOD(aclError, aclrtNotifySetImportPidInterServer, (aclrtNotify notify, aclrtServerPid *serverPids, size_t num));

    MOCK_METHOD(aclError, aclrtMalloc, (void **devPtr, size_t size, aclrtMemMallocPolicy policy));
    MOCK_METHOD(aclError, aclrtMallocWithCfg, (void **devPtr, size_t size, aclrtMemMallocPolicy policy, aclrtMallocConfig *cfg));
    MOCK_METHOD(aclError, aclrtMallocForTaskScheduler, (void **devPtr, size_t size, aclrtMemMallocPolicy policy, aclrtMallocConfig *cfg));
    MOCK_METHOD(aclError, aclrtMallocHostWithCfg, (void **hostPtr, uint64_t size, aclrtMallocConfig *cfg));
    MOCK_METHOD(aclError, aclrtFree, (void *devPtr));
    MOCK_METHOD(aclError, aclrtFreeHost, (void *hostPtr));
    MOCK_METHOD(aclError, aclrtPointerGetAttributes, (const void *ptr, aclrtPtrAttributes *attributes));
    MOCK_METHOD(aclError, aclrtHostRegister, (void *ptr, uint64_t size, aclrtHostRegisterType type, void **devPtr));
    MOCK_METHOD(aclError, aclrtHostUnregister, (void *ptr));
    MOCK_METHOD(aclError, aclrtMemcpy, (void *dst, size_t destMax, const void *src, size_t count, aclrtMemcpyKind kind));
    MOCK_METHOD(aclError, aclrtMemset, (void *devPtr, size_t maxCount, int32_t value, size_t count));
    MOCK_METHOD(aclError, aclrtMemcpyAsync, (void *dst, size_t destMax, const void *src, size_t count, aclrtMemcpyKind kind, aclrtStream stream));
    MOCK_METHOD(aclError, aclrtMemcpyAsyncWithOffset, (void **dst, size_t destMax, size_t dstDataOffset, const void **src, size_t cnt, size_t srcDataOffset, aclrtMemcpyKind kind, aclrtStream stm));
    MOCK_METHOD(aclError, aclrtGetMemInfo, (aclrtMemAttr attr, size_t *freeMem, size_t *totalMem));

    MOCK_METHOD(aclError, aclrtReserveMemAddress, (void **virPtr, size_t size, size_t alignment, void *expectPtr, uint64_t flags));
    MOCK_METHOD(aclError, aclrtReleaseMemAddress, (void *virPtr));
    MOCK_METHOD(aclError, aclrtMemRetainAllocationHandle, (void *virPtr, aclrtDrvMemHandle *handle));
    MOCK_METHOD(aclError, aclrtMemGetAddressRange, (void *ptr, void **baseUserVa, size_t *baseVaSize));
    MOCK_METHOD(aclError, aclrtReserveMemAddressNoUCMEMORY, (void **virPtr, size_t size, size_t alignment, void *expectPtr, uint64_t flags));
    MOCK_METHOD(aclError, aclrtMallocPhysical, (aclrtDrvMemHandle *handle, size_t size, const aclrtPhysicalMemProp *prop, uint64_t flags));
    MOCK_METHOD(aclError, aclrtFreePhysical, (aclrtDrvMemHandle handle));
    MOCK_METHOD(aclError, aclrtMapMem, (void *virPtr, size_t size, size_t offset, aclrtDrvMemHandle handle, uint64_t flags));
    MOCK_METHOD(aclError, aclrtUnmapMem, (void *devPtr));
    MOCK_METHOD(aclError, aclrtMemExportToShareableHandle, (aclrtDrvMemHandle handle, aclrtMemHandleType handleType, uint64_t flags, uint64_t *shareableHandle));
    MOCK_METHOD(aclError, aclrtMemImportFromShareableHandle, (uint64_t shareableHandle, int32_t deviceId, aclrtDrvMemHandle *handle));
    MOCK_METHOD(aclError, aclrtMemSetPidToShareableHandle, (uint64_t shareableHandle, int32_t *pid, size_t pidNum));
    MOCK_METHOD(aclError, aclrtMemGetAllocationGranularity, (aclrtPhysicalMemProp *prop, aclrtMemGranularityOptions option, size_t *granularity));

    MOCK_METHOD(aclError, aclrtIpcMemGetExportKey, (void *ptr, size_t byteCount, char *name, size_t nameLen, uint64_t flag));
    MOCK_METHOD(aclError, aclrtIpcMemClose, (const char *key));
    MOCK_METHOD(aclError, aclrtIpcMemImportByKey, (void **ptr, const char *name, uint64_t flag));
    MOCK_METHOD(aclError, aclrtIpcMemSetImportPid, (const char *key, int32_t *pid, size_t num));
    MOCK_METHOD(aclError, aclrtIpcMemSetAttr, (const char *key, aclrtIpcMemAttrType type, uint64_t attr));
    MOCK_METHOD(aclError, aclrtIpcMemImportPidInterServer, (const char *name, aclrtServerPid *serverPids, size_t num));

    MOCK_METHOD(aclError, aclrtBinaryUnLoad, (aclrtBinHandle binHandle));
    MOCK_METHOD(aclError, aclrtBinaryGetFunction, (const aclrtBinHandle binHandle, const char *kernelName, aclrtFuncHandle *funcHandle));
    MOCK_METHOD(aclError, aclrtBinaryLoadFromFile, (const char *binPath, aclrtBinaryLoadOptions *options, aclrtBinHandle *binHandle));
    MOCK_METHOD(aclError, aclrtBinaryLoadFromData, (const void *data, size_t length, const aclrtBinaryLoadOptions *options, aclrtBinHandle *binHandle));
    MOCK_METHOD(aclError, aclrtGetFunctionAddr, (aclrtFuncHandle funcHandle, void **aicAddr, void **aivAddr));
    MOCK_METHOD(aclError, aclrtKernelArgsInit, (aclrtFuncHandle funcHandle, aclrtArgsHandle *argsHandle));
    MOCK_METHOD(aclError, aclrtKernelArgsAppend, (aclrtArgsHandle argsHandle, void *param, size_t paramSize, aclrtParamHandle *paramHandle));
    MOCK_METHOD(aclError, aclrtKernelArgsAppendPlaceHolder, (aclrtArgsHandle argsHandle, aclrtParamHandle *paramHandle));
    MOCK_METHOD(aclError, aclrtKernelArgsGetPlaceHolderBuffer, (aclrtArgsHandle argsHandle, aclrtParamHandle paramHandle, size_t dataSize, void **bufferAddr));
    MOCK_METHOD(aclError, aclrtLaunchKernelWithConfig, (aclrtFuncHandle funcHandle, uint32_t numBlocks, aclrtStream stream, aclrtLaunchKernelCfg *cfg, aclrtArgsHandle argsHandle, void *reserve));
    MOCK_METHOD(aclError, aclrtKernelArgsFinalize, (aclrtArgsHandle argsHandle));
    MOCK_METHOD(aclError, aclrtLaunchKernelWithHostArgs, (aclrtFuncHandle funcHandle, uint32_t numBlocks, aclrtStream stream, aclrtLaunchKernelCfg *cfg, void *hostArgs, size_t argsSize, aclrtPlaceHolderInfo *placeHolderArray, size_t placeHolderNum));
    MOCK_METHOD(aclError, aclrtReduceAsync, (void *dst, const void *src, uint64_t count, aclrtReduceKind kind, aclDataType type, aclrtStream stream, void *reserve));

    MOCK_METHOD(aclError, aclrtSnapShotCallbackRegister, (aclrtSnapShotStage stage, aclrtSnapShotCallBack callback, void *args));
    MOCK_METHOD(aclError, aclrtSnapShotCallbackUnregister, (aclrtSnapShotStage stage, aclrtSnapShotCallBack callback));
    MOCK_METHOD(aclError, aclrtCacheLastTaskExtendInfo, (const char *tag, size_t tagLen));

    MOCK_METHOD(aclError, aclmdlRICaptureGetInfo, (aclrtStream stream, aclmdlRICaptureStatus *status, aclmdlRI *modelRI));
    MOCK_METHOD(aclError, aclmdlRICaptureThreadExchangeMode, (aclmdlRICaptureMode *mode));
    MOCK_METHOD(aclError, aclmdlRIBindStream, (aclmdlRI modelRI, aclrtStream stream, uint32_t flag));
    MOCK_METHOD(aclError, aclmdlRIUnbindStream, (aclmdlRI modelRI, aclrtStream stream));
    MOCK_METHOD(aclError, aclmdlRIDestroyRegisterCallback, (aclmdlRI modelRI, aclrtCallback func, void *ptr));
};

extern thread_local MockAclRt *g_mockAclRt;

#endif
