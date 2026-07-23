/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "mock_acl_rt.h"

thread_local MockAclRt *g_mockAclRt = nullptr;

#define ACL_MOCK_CALL(func, ...) (g_mockAclRt ? g_mockAclRt->func(__VA_ARGS__) : ACL_SUCCESS)

extern "C" {

aclError aclrtSetDevice(int32_t deviceId) { return ACL_MOCK_CALL(aclrtSetDevice, deviceId); }
aclError aclrtResetDevice(int32_t deviceId) { return ACL_MOCK_CALL(aclrtResetDevice, deviceId); }
aclError aclrtGetDevice(int32_t *device) { return ACL_MOCK_CALL(aclrtGetDevice, device); }
aclError aclrtGetDeviceCount(uint32_t *count) { return ACL_MOCK_CALL(aclrtGetDeviceCount, count); }
aclError aclrtSetExceptionInfoCallback(aclrtExceptionInfoCallback callback) { return ACL_MOCK_CALL(aclrtSetExceptionInfoCallback, callback); }
aclError aclrtGetDeviceInfo(uint32_t deviceId, aclrtDevAttr attr, int64_t *value) { return ACL_MOCK_CALL(aclrtGetDeviceInfo, deviceId, attr, value); }
aclError aclrtDeviceEnablePeerAccess(int32_t peerDeviceId, uint32_t flags) { return ACL_MOCK_CALL(aclrtDeviceEnablePeerAccess, peerDeviceId, flags); }
aclError aclrtDeviceDisablePeerAccess(int32_t devicePhyId) { return ACL_MOCK_CALL(aclrtDeviceDisablePeerAccess, devicePhyId); }
aclError aclrtDevicePeerAccessStatus(int32_t deviceId, int32_t peerDeviceId, int32_t *status) { return ACL_MOCK_CALL(aclrtDevicePeerAccessStatus, deviceId, peerDeviceId, status); }
aclError aclrtGetDeviceResLimit(int32_t deviceId, aclrtDevResLimitType type, uint32_t *value) { return ACL_MOCK_CALL(aclrtGetDeviceResLimit, deviceId, type, value); }
aclError aclrtGetResInCurrentThread(aclrtDevResLimitType type, uint32_t *value) { return ACL_MOCK_CALL(aclrtGetResInCurrentThread, type, value); }
aclError aclrtDeviceGetBareTgid(int32_t *pid) { return ACL_MOCK_CALL(aclrtDeviceGetBareTgid, pid); }
aclError aclrtGetLogicDevIdByPhyDevId(const int32_t phyDevId, int32_t *const logicDevId) { return ACL_MOCK_CALL(aclrtGetLogicDevIdByPhyDevId, phyDevId, logicDevId); }
aclError aclrtGetPhyDevIdByLogicDevId(int32_t logicDevId, int32_t *const phyDevId) { return ACL_MOCK_CALL(aclrtGetPhyDevIdByLogicDevId, logicDevId, phyDevId); }
aclError aclrtRegDeviceStateCallback(const char *regName, aclrtDeviceStateCallback callback, void *args) { return ACL_MOCK_CALL(aclrtRegDeviceStateCallback, regName, callback, args); }
aclError aclrtSetDeviceTaskAbortCallback(const char *regName, aclrtDeviceTaskAbortCallback callback, void *args) { return ACL_MOCK_CALL(aclrtSetDeviceTaskAbortCallback, regName, callback, args); }
aclError aclrtSetDeviceSatMode(aclrtFloatOverflowMode mode) { return ACL_MOCK_CALL(aclrtSetDeviceSatMode, mode); }
aclError aclrtGetDeviceSatMode(aclrtFloatOverflowMode *floatOverflowMode) { return ACL_MOCK_CALL(aclrtGetDeviceSatMode, floatOverflowMode); }
aclError aclrtGetOpTimeOutInterval(uint64_t *interval) { return ACL_MOCK_CALL(aclrtGetOpTimeOutInterval, interval); }
aclError aclrtGetDevicesTopo(uint32_t devId, uint32_t otherDevId, uint64_t *value) { return ACL_MOCK_CALL(aclrtGetDevicesTopo, devId, otherDevId, value); }

aclError aclrtCreateContext(aclrtContext *ctx, int32_t deviceId) { return ACL_MOCK_CALL(aclrtCreateContext, ctx, deviceId); }
aclError aclrtDestroyContext(aclrtContext ctx) { return ACL_MOCK_CALL(aclrtDestroyContext, ctx); }
aclError aclrtSetCurrentContext(aclrtContext ctx) { return ACL_MOCK_CALL(aclrtSetCurrentContext, ctx); }
aclError aclrtGetCurrentContext(aclrtContext *ctx) { return ACL_MOCK_CALL(aclrtGetCurrentContext, ctx); }
aclError aclrtCtxGetFloatOverflowAddr(void **overflowAddr) { return ACL_MOCK_CALL(aclrtCtxGetFloatOverflowAddr, overflowAddr); }

aclError aclrtCreateStream(aclrtStream *stream) { return ACL_MOCK_CALL(aclrtCreateStream, stream); }
aclError aclrtCreateStreamWithConfig(aclrtStream *stream, uint32_t priority, uint32_t flag) { return ACL_MOCK_CALL(aclrtCreateStreamWithConfig, stream, priority, flag); }
aclError aclrtDestroyStream(aclrtStream stream) { return ACL_MOCK_CALL(aclrtDestroyStream, stream); }
aclError aclrtDestroyStreamForce(aclrtStream stream) { return ACL_MOCK_CALL(aclrtDestroyStreamForce, stream); }
aclError aclrtSynchronizeStream(aclrtStream stream) { return ACL_MOCK_CALL(aclrtSynchronizeStream, stream); }
aclError aclrtSynchronizeStreamWithTimeout(aclrtStream stream, int32_t timeout) { return ACL_MOCK_CALL(aclrtSynchronizeStreamWithTimeout, stream, timeout); }
aclError aclrtStreamWaitEvent(aclrtStream stream, aclrtEvent event) { return ACL_MOCK_CALL(aclrtStreamWaitEvent, stream, event); }
aclError aclrtStreamGetId(aclrtStream stream, int32_t *streamId) { return ACL_MOCK_CALL(aclrtStreamGetId, stream, streamId); }
aclError aclrtStreamAbort(aclrtStream stream) { return ACL_MOCK_CALL(aclrtStreamAbort, stream); }
aclError aclrtStreamStop(aclrtStream stream) { return ACL_MOCK_CALL(aclrtStreamStop, stream); }
aclError aclrtGetStreamAvailableNum(uint32_t *streamCount) { return ACL_MOCK_CALL(aclrtGetStreamAvailableNum, streamCount); }
aclError aclrtSetStreamAttribute(aclrtStream stream, aclrtStreamAttr stmAttrType, aclrtStreamAttrValue *value) { return ACL_MOCK_CALL(aclrtSetStreamAttribute, stream, stmAttrType, value); }
aclError aclrtGetStreamAttribute(aclrtStream stream, aclrtStreamAttr stmAttrType, aclrtStreamAttrValue *value) { return ACL_MOCK_CALL(aclrtGetStreamAttribute, stream, stmAttrType, value); }
aclError aclrtActiveStream(aclrtStream activeStream, aclrtStream stream) { return ACL_MOCK_CALL(aclrtActiveStream, activeStream, stream); }
aclError aclrtSubscribeReport(uint64_t threadId, aclrtStream stream) { return ACL_MOCK_CALL(aclrtSubscribeReport, threadId, stream); }
aclError aclrtLaunchCallback(aclrtCallback fn, void *userData, aclrtCallbackBlockType blockType, aclrtStream stream) { return ACL_MOCK_CALL(aclrtLaunchCallback, fn, userData, blockType, stream); }
aclError aclrtProcessReport(int32_t timeout) { return ACL_MOCK_CALL(aclrtProcessReport, timeout); }
aclError aclrtUnSubscribeReport(uint64_t threadId, aclrtStream stream) { return ACL_MOCK_CALL(aclrtUnSubscribeReport, threadId, stream); }

aclError aclrtCreateEvent(aclrtEvent *event) { return ACL_MOCK_CALL(aclrtCreateEvent, event); }
aclError aclrtCreateEventWithFlag(aclrtEvent *event, uint32_t flag) { return ACL_MOCK_CALL(aclrtCreateEventWithFlag, event, flag); }
aclError aclrtCreateEventExWithFlag(aclrtEvent *event, uint32_t flag) { return ACL_MOCK_CALL(aclrtCreateEventExWithFlag, event, flag); }
aclError aclrtRecordEvent(aclrtEvent event, aclrtStream stream) { return ACL_MOCK_CALL(aclrtRecordEvent, event, stream); }
aclError aclrtResetEvent(aclrtEvent event, aclrtStream stream) { return ACL_MOCK_CALL(aclrtResetEvent, event, stream); }
aclError aclrtQueryEventStatus(aclrtEvent event, aclrtEventRecordedStatus *status) { return ACL_MOCK_CALL(aclrtQueryEventStatus, event, status); }
aclError aclrtGetEventId(aclrtEvent event, uint32_t *eventId) { return ACL_MOCK_CALL(aclrtGetEventId, event, eventId); }

aclError aclrtCreateNotify(aclrtNotify *notify, uint64_t flag) { return ACL_MOCK_CALL(aclrtCreateNotify, notify, flag); }
aclError aclrtDestroyNotify(aclrtNotify notify) { return ACL_MOCK_CALL(aclrtDestroyNotify, notify); }
aclError aclrtRecordNotify(aclrtNotify notify, aclrtStream stream) { return ACL_MOCK_CALL(aclrtRecordNotify, notify, stream); }
aclError aclrtWaitAndResetNotify(aclrtNotify notify, aclrtStream stream, uint32_t timeout) { return ACL_MOCK_CALL(aclrtWaitAndResetNotify, notify, stream, timeout); }
aclError aclrtGetNotifyId(aclrtNotify notify, uint32_t *notifyId) { return ACL_MOCK_CALL(aclrtGetNotifyId, notify, notifyId); }
aclError aclrtNotifyBatchReset(aclrtNotify *notifies, size_t num) { return ACL_MOCK_CALL(aclrtNotifyBatchReset, notifies, num); }
aclError aclrtNotifyGetExportKey(aclrtNotify notify, char *name, size_t len, uint64_t flag) { return ACL_MOCK_CALL(aclrtNotifyGetExportKey, notify, name, len, flag); }
aclError aclrtNotifyImportByKey(aclrtNotify *notify, const char *name, uint64_t flag) { return ACL_MOCK_CALL(aclrtNotifyImportByKey, notify, name, flag); }
aclError aclrtNotifySetImportPid(aclrtNotify notify, int32_t *pid, size_t num) { return ACL_MOCK_CALL(aclrtNotifySetImportPid, notify, pid, num); }
aclError aclrtNotifySetImportPidInterServer(aclrtNotify notify, aclrtServerPid *serverPids, size_t num) { return ACL_MOCK_CALL(aclrtNotifySetImportPidInterServer, notify, serverPids, num); }

aclError aclrtMalloc(void **devPtr, size_t size, aclrtMemMallocPolicy policy) { return ACL_MOCK_CALL(aclrtMalloc, devPtr, size, policy); }
aclError aclrtMallocWithCfg(void **devPtr, size_t size, aclrtMemMallocPolicy policy, aclrtMallocConfig *cfg) { return ACL_MOCK_CALL(aclrtMallocWithCfg, devPtr, size, policy, cfg); }
aclError aclrtMallocForTaskScheduler(void **devPtr, size_t size, aclrtMemMallocPolicy policy, aclrtMallocConfig *cfg) { return ACL_MOCK_CALL(aclrtMallocForTaskScheduler, devPtr, size, policy, cfg); }
aclError aclrtMallocHostWithCfg(void **hostPtr, uint64_t size, aclrtMallocConfig *cfg) { return ACL_MOCK_CALL(aclrtMallocHostWithCfg, hostPtr, size, cfg); }
aclError aclrtFree(void *devPtr) { return ACL_MOCK_CALL(aclrtFree, devPtr); }
aclError aclrtFreeHost(void *hostPtr) { return ACL_MOCK_CALL(aclrtFreeHost, hostPtr); }
aclError aclrtPointerGetAttributes(const void *ptr, aclrtPtrAttributes *attributes) { return ACL_MOCK_CALL(aclrtPointerGetAttributes, ptr, attributes); }
aclError aclrtHostRegister(void *ptr, uint64_t size, aclrtHostRegisterType type, void **devPtr) { return ACL_MOCK_CALL(aclrtHostRegister, ptr, size, type, devPtr); }
aclError aclrtHostUnregister(void *ptr) { return ACL_MOCK_CALL(aclrtHostUnregister, ptr); }
aclError aclrtMemcpy(void *dst, size_t destMax, const void *src, size_t count, aclrtMemcpyKind kind) { return ACL_MOCK_CALL(aclrtMemcpy, dst, destMax, src, count, kind); }
aclError aclrtMemset(void *devPtr, size_t maxCount, int32_t value, size_t count) { return ACL_MOCK_CALL(aclrtMemset, devPtr, maxCount, value, count); }
aclError aclrtMemcpyAsync(void *dst, size_t destMax, const void *src, size_t count, aclrtMemcpyKind kind, aclrtStream stream) { return ACL_MOCK_CALL(aclrtMemcpyAsync, dst, destMax, src, count, kind, stream); }
aclError aclrtMemcpyAsyncWithOffset(void **dst, size_t destMax, size_t dstDataOffset, const void **src, size_t cnt, size_t srcDataOffset, aclrtMemcpyKind kind, aclrtStream stm) { return ACL_MOCK_CALL(aclrtMemcpyAsyncWithOffset, dst, destMax, dstDataOffset, src, cnt, srcDataOffset, kind, stm); }
aclError aclrtGetMemInfo(aclrtMemAttr attr, size_t *freeMem, size_t *totalMem) { return ACL_MOCK_CALL(aclrtGetMemInfo, attr, freeMem, totalMem); }

aclError aclrtReserveMemAddress(void **virPtr, size_t size, size_t alignment, void *expectPtr, uint64_t flags) { return ACL_MOCK_CALL(aclrtReserveMemAddress, virPtr, size, alignment, expectPtr, flags); }
aclError aclrtReleaseMemAddress(void *virPtr) { return ACL_MOCK_CALL(aclrtReleaseMemAddress, virPtr); }
aclError aclrtMemRetainAllocationHandle(void *virPtr, aclrtDrvMemHandle *handle) { return ACL_MOCK_CALL(aclrtMemRetainAllocationHandle, virPtr, handle); }
aclError aclrtMemGetAddressRange(void *ptr, void **baseUserVa, size_t *baseVaSize) { return ACL_MOCK_CALL(aclrtMemGetAddressRange, ptr, baseUserVa, baseVaSize); }
aclError aclrtReserveMemAddressNoUCMEMORY(void **virPtr, size_t size, size_t alignment, void *expectPtr, uint64_t flags) { return ACL_MOCK_CALL(aclrtReserveMemAddressNoUCMEMORY, virPtr, size, alignment, expectPtr, flags); }
aclError aclrtMallocPhysical(aclrtDrvMemHandle *handle, size_t size, const aclrtPhysicalMemProp *prop, uint64_t flags) { return ACL_MOCK_CALL(aclrtMallocPhysical, handle, size, prop, flags); }
aclError aclrtFreePhysical(aclrtDrvMemHandle handle) { return ACL_MOCK_CALL(aclrtFreePhysical, handle); }
aclError aclrtMapMem(void *virPtr, size_t size, size_t offset, aclrtDrvMemHandle handle, uint64_t flags) { return ACL_MOCK_CALL(aclrtMapMem, virPtr, size, offset, handle, flags); }
aclError aclrtUnmapMem(void *devPtr) { return ACL_MOCK_CALL(aclrtUnmapMem, devPtr); }
aclError aclrtMemExportToShareableHandle(aclrtDrvMemHandle handle, aclrtMemHandleType handleType, uint64_t flags, uint64_t *shareableHandle) { return ACL_MOCK_CALL(aclrtMemExportToShareableHandle, handle, handleType, flags, shareableHandle); }
aclError aclrtMemImportFromShareableHandle(uint64_t shareableHandle, int32_t deviceId, aclrtDrvMemHandle *handle) { return ACL_MOCK_CALL(aclrtMemImportFromShareableHandle, shareableHandle, deviceId, handle); }
aclError aclrtMemSetPidToShareableHandle(uint64_t shareableHandle, int32_t *pid, size_t pidNum) { return ACL_MOCK_CALL(aclrtMemSetPidToShareableHandle, shareableHandle, pid, pidNum); }
aclError aclrtMemGetAllocationGranularity(aclrtPhysicalMemProp *prop, aclrtMemGranularityOptions option, size_t *granularity) { return ACL_MOCK_CALL(aclrtMemGetAllocationGranularity, prop, option, granularity); }

aclError aclrtIpcMemGetExportKey(void *ptr, size_t byteCount, char *name, size_t nameLen, uint64_t flag) { return ACL_MOCK_CALL(aclrtIpcMemGetExportKey, ptr, byteCount, name, nameLen, flag); }
aclError aclrtIpcMemClose(const char *key) { return ACL_MOCK_CALL(aclrtIpcMemClose, key); }
aclError aclrtIpcMemImportByKey(void **ptr, const char *name, uint64_t flag) { return ACL_MOCK_CALL(aclrtIpcMemImportByKey, ptr, name, flag); }
aclError aclrtIpcMemSetImportPid(const char *key, int32_t *pid, size_t num) { return ACL_MOCK_CALL(aclrtIpcMemSetImportPid, key, pid, num); }
aclError aclrtIpcMemSetAttr(const char *key, aclrtIpcMemAttrType type, uint64_t attr) { return ACL_MOCK_CALL(aclrtIpcMemSetAttr, key, type, attr); }
aclError aclrtIpcMemImportPidInterServer(const char *name, aclrtServerPid *serverPids, size_t num) { return ACL_MOCK_CALL(aclrtIpcMemImportPidInterServer, name, serverPids, num); }

aclError aclrtBinaryUnLoad(aclrtBinHandle binHandle) { return ACL_MOCK_CALL(aclrtBinaryUnLoad, binHandle); }
aclError aclrtBinaryGetFunction(const aclrtBinHandle binHandle, const char *kernelName, aclrtFuncHandle *funcHandle) { return ACL_MOCK_CALL(aclrtBinaryGetFunction, binHandle, kernelName, funcHandle); }
aclError aclrtBinaryLoadFromFile(const char *binPath, aclrtBinaryLoadOptions *options, aclrtBinHandle *binHandle) { return ACL_MOCK_CALL(aclrtBinaryLoadFromFile, binPath, options, binHandle); }
aclError aclrtBinaryLoadFromData(const void *data, size_t length, const aclrtBinaryLoadOptions *options, aclrtBinHandle *binHandle) { return ACL_MOCK_CALL(aclrtBinaryLoadFromData, data, length, options, binHandle); }
aclError aclrtGetFunctionAddr(aclrtFuncHandle funcHandle, void **aicAddr, void **aivAddr) { return ACL_MOCK_CALL(aclrtGetFunctionAddr, funcHandle, aicAddr, aivAddr); }
aclError aclrtKernelArgsInit(aclrtFuncHandle funcHandle, aclrtArgsHandle *argsHandle) { return ACL_MOCK_CALL(aclrtKernelArgsInit, funcHandle, argsHandle); }
aclError aclrtKernelArgsAppend(aclrtArgsHandle argsHandle, void *param, size_t paramSize, aclrtParamHandle *paramHandle) { return ACL_MOCK_CALL(aclrtKernelArgsAppend, argsHandle, param, paramSize, paramHandle); }
aclError aclrtKernelArgsAppendPlaceHolder(aclrtArgsHandle argsHandle, aclrtParamHandle *paramHandle) { return ACL_MOCK_CALL(aclrtKernelArgsAppendPlaceHolder, argsHandle, paramHandle); }
aclError aclrtKernelArgsGetPlaceHolderBuffer(aclrtArgsHandle argsHandle, aclrtParamHandle paramHandle, size_t dataSize, void **bufferAddr) { return ACL_MOCK_CALL(aclrtKernelArgsGetPlaceHolderBuffer, argsHandle, paramHandle, dataSize, bufferAddr); }
aclError aclrtLaunchKernelWithConfig(aclrtFuncHandle funcHandle, uint32_t numBlocks, aclrtStream stream, aclrtLaunchKernelCfg *cfg, aclrtArgsHandle argsHandle, void *reserve) { return ACL_MOCK_CALL(aclrtLaunchKernelWithConfig, funcHandle, numBlocks, stream, cfg, argsHandle, reserve); }
aclError aclrtKernelArgsFinalize(aclrtArgsHandle argsHandle) { return ACL_MOCK_CALL(aclrtKernelArgsFinalize, argsHandle); }
aclError aclrtLaunchKernelWithHostArgs(aclrtFuncHandle funcHandle, uint32_t numBlocks, aclrtStream stream, aclrtLaunchKernelCfg *cfg, void *hostArgs, size_t argsSize, aclrtPlaceHolderInfo *placeHolderArray, size_t placeHolderNum) { return ACL_MOCK_CALL(aclrtLaunchKernelWithHostArgs, funcHandle, numBlocks, stream, cfg, hostArgs, argsSize, placeHolderArray, placeHolderNum); }
aclError aclrtReduceAsync(void *dst, const void *src, uint64_t count, aclrtReduceKind kind, aclDataType type, aclrtStream stream, void *reserve) { return ACL_MOCK_CALL(aclrtReduceAsync, dst, src, count, kind, type, stream, reserve); }

aclError aclrtSnapShotCallbackRegister(aclrtSnapShotStage stage, aclrtSnapShotCallBack callback, void *args) { return ACL_MOCK_CALL(aclrtSnapShotCallbackRegister, stage, callback, args); }
aclError aclrtSnapShotCallbackUnregister(aclrtSnapShotStage stage, aclrtSnapShotCallBack callback) { return ACL_MOCK_CALL(aclrtSnapShotCallbackUnregister, stage, callback); }
aclError aclrtCacheLastTaskExtendInfo(const char *tag, size_t tagLen) { return ACL_MOCK_CALL(aclrtCacheLastTaskExtendInfo, tag, tagLen); }

aclError aclmdlRICaptureGetInfo(aclrtStream stream, aclmdlRICaptureStatus *status, aclmdlRI *modelRI) { return ACL_MOCK_CALL(aclmdlRICaptureGetInfo, stream, status, modelRI); }
aclError aclmdlRICaptureThreadExchangeMode(aclmdlRICaptureMode *mode) { return ACL_MOCK_CALL(aclmdlRICaptureThreadExchangeMode, mode); }
aclError aclmdlRIBindStream(aclmdlRI modelRI, aclrtStream stream, uint32_t flag) { return ACL_MOCK_CALL(aclmdlRIBindStream, modelRI, stream, flag); }
aclError aclmdlRIUnbindStream(aclmdlRI modelRI, aclrtStream stream) { return ACL_MOCK_CALL(aclmdlRIUnbindStream, modelRI, stream); }
aclError aclmdlRIDestroyRegisterCallback(aclmdlRI modelRI, aclrtCallback func, void *ptr) { return ACL_MOCK_CALL(aclmdlRIDestroyRegisterCallback, modelRI, func, ptr); }

} // extern "C"
