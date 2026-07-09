#include "mock_acl_rt.h"

MockAclRt *g_mockAclRt = nullptr;

extern "C" {

aclError aclrtSetDevice(int32_t deviceId)
{
    return g_mockAclRt ? g_mockAclRt->aclrtSetDevice(deviceId) : ACL_SUCCESS;
}

aclError aclrtResetDevice(int32_t deviceId)
{
    return g_mockAclRt ? g_mockAclRt->aclrtResetDevice(deviceId) : ACL_SUCCESS;
}

aclError aclrtGetDevice(int32_t *device)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetDevice(device) : ACL_SUCCESS;
}

aclError aclrtGetDeviceCount(uint32_t *count)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetDeviceCount(count) : ACL_SUCCESS;
}

aclError aclrtSetExceptionInfoCallback(aclrtExceptionInfoCallback callback)
{
    return g_mockAclRt ? g_mockAclRt->aclrtSetExceptionInfoCallback(callback) : ACL_SUCCESS;
}

aclError aclrtGetDeviceInfo(uint32_t deviceId, aclrtDevAttr attr, int64_t *value)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetDeviceInfo(deviceId, attr, value) : ACL_SUCCESS;
}

aclError aclrtDeviceEnablePeerAccess(int32_t peerDeviceId, uint32_t flags)
{
    return g_mockAclRt ? g_mockAclRt->aclrtDeviceEnablePeerAccess(peerDeviceId, flags) : ACL_SUCCESS;
}

aclError aclrtDeviceDisablePeerAccess(int32_t devicePhyId)
{
    return g_mockAclRt ? g_mockAclRt->aclrtDeviceDisablePeerAccess(devicePhyId) : ACL_SUCCESS;
}

aclError aclrtDevicePeerAccessStatus(int32_t deviceId, int32_t peerDeviceId, int32_t *status)
{
    return g_mockAclRt ? g_mockAclRt->aclrtDevicePeerAccessStatus(deviceId, peerDeviceId, status) : ACL_SUCCESS;
}

aclError aclrtGetDeviceResLimit(int32_t deviceId, aclrtDevResLimitType type, uint32_t *value)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetDeviceResLimit(deviceId, type, value) : ACL_SUCCESS;
}

aclError aclrtGetResInCurrentThread(aclrtDevResLimitType type, uint32_t *value)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetResInCurrentThread(type, value) : ACL_SUCCESS;
}

aclError aclrtDeviceGetBareTgid(int32_t *pid)
{
    return g_mockAclRt ? g_mockAclRt->aclrtDeviceGetBareTgid(pid) : ACL_SUCCESS;
}

aclError aclrtGetLogicDevIdByPhyDevId(const int32_t phyDevId, int32_t *const logicDevId)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetLogicDevIdByPhyDevId(phyDevId, logicDevId) : ACL_SUCCESS;
}

aclError aclrtGetPhyDevIdByLogicDevId(int32_t logicDevId, int32_t *const phyDevId)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetPhyDevIdByLogicDevId(logicDevId, phyDevId) : ACL_SUCCESS;
}

aclError aclrtRegDeviceStateCallback(const char *regName, aclrtDeviceStateCallback callback, void *args)
{
    return g_mockAclRt ? g_mockAclRt->aclrtRegDeviceStateCallback(regName, callback, args) : ACL_SUCCESS;
}

aclError aclrtSetDeviceTaskAbortCallback(const char *regName, aclrtDeviceTaskAbortCallback callback, void *args)
{
    return g_mockAclRt ? g_mockAclRt->aclrtSetDeviceTaskAbortCallback(regName, callback, args) : ACL_SUCCESS;
}

aclError aclrtSetDeviceSatMode(aclrtFloatOverflowMode mode)
{
    return g_mockAclRt ? g_mockAclRt->aclrtSetDeviceSatMode(mode) : ACL_SUCCESS;
}

aclError aclrtGetDeviceSatMode(aclrtFloatOverflowMode *floatOverflowMode)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetDeviceSatMode(floatOverflowMode) : ACL_SUCCESS;
}

aclError aclrtGetOpTimeOutInterval(uint64_t *interval)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetOpTimeOutInterval(interval) : ACL_SUCCESS;
}

aclError aclrtGetDevicesTopo(uint32_t devId, uint32_t otherDevId, uint64_t *value)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetDevicesTopo(devId, otherDevId, value) : ACL_SUCCESS;
}

aclError aclrtCreateContext(aclrtContext *ctx, int32_t deviceId)
{
    return g_mockAclRt ? g_mockAclRt->aclrtCreateContext(ctx, deviceId) : ACL_SUCCESS;
}

aclError aclrtDestroyContext(aclrtContext ctx)
{
    return g_mockAclRt ? g_mockAclRt->aclrtDestroyContext(ctx) : ACL_SUCCESS;
}

aclError aclrtSetCurrentContext(aclrtContext ctx)
{
    return g_mockAclRt ? g_mockAclRt->aclrtSetCurrentContext(ctx) : ACL_SUCCESS;
}

aclError aclrtGetCurrentContext(aclrtContext *ctx)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetCurrentContext(ctx) : ACL_SUCCESS;
}

aclError aclrtCtxGetFloatOverflowAddr(void **overflowAddr)
{
    return g_mockAclRt ? g_mockAclRt->aclrtCtxGetFloatOverflowAddr(overflowAddr) : ACL_SUCCESS;
}

aclError aclrtCreateStream(aclrtStream *stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtCreateStream(stream) : ACL_SUCCESS;
}

aclError aclrtCreateStreamWithConfig(aclrtStream *stream, uint32_t priority, uint32_t flag)
{
    return g_mockAclRt ? g_mockAclRt->aclrtCreateStreamWithConfig(stream, priority, flag) : ACL_SUCCESS;
}

aclError aclrtDestroyStream(aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtDestroyStream(stream) : ACL_SUCCESS;
}

aclError aclrtDestroyStreamForce(aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtDestroyStreamForce(stream) : ACL_SUCCESS;
}

aclError aclrtSynchronizeStream(aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtSynchronizeStream(stream) : ACL_SUCCESS;
}

aclError aclrtSynchronizeStreamWithTimeout(aclrtStream stream, int32_t timeout)
{
    return g_mockAclRt ? g_mockAclRt->aclrtSynchronizeStreamWithTimeout(stream, timeout) : ACL_SUCCESS;
}

aclError aclrtStreamWaitEvent(aclrtStream stream, aclrtEvent event)
{
    return g_mockAclRt ? g_mockAclRt->aclrtStreamWaitEvent(stream, event) : ACL_SUCCESS;
}

aclError aclrtStreamGetId(aclrtStream stream, int32_t *streamId)
{
    return g_mockAclRt ? g_mockAclRt->aclrtStreamGetId(stream, streamId) : ACL_SUCCESS;
}

aclError aclrtStreamAbort(aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtStreamAbort(stream) : ACL_SUCCESS;
}

aclError aclrtStreamStop(aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtStreamStop(stream) : ACL_SUCCESS;
}

aclError aclrtGetStreamAvailableNum(uint32_t *streamCount)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetStreamAvailableNum(streamCount) : ACL_SUCCESS;
}

aclError aclrtSetStreamAttribute(aclrtStream stream, aclrtStreamAttr stmAttrType, aclrtStreamAttrValue *value)
{
    return g_mockAclRt ? g_mockAclRt->aclrtSetStreamAttribute(stream, stmAttrType, value) : ACL_SUCCESS;
}

aclError aclrtGetStreamAttribute(aclrtStream stream, aclrtStreamAttr stmAttrType, aclrtStreamAttrValue *value)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetStreamAttribute(stream, stmAttrType, value) : ACL_SUCCESS;
}

aclError aclrtActiveStream(aclrtStream activeStream, aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtActiveStream(activeStream, stream) : ACL_SUCCESS;
}

aclError aclrtSubscribeReport(uint64_t threadId, aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtSubscribeReport(threadId, stream) : ACL_SUCCESS;
}

aclError aclrtLaunchCallback(aclrtCallback fn, void *userData, aclrtCallbackBlockType blockType, aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtLaunchCallback(fn, userData, blockType, stream) : ACL_SUCCESS;
}

aclError aclrtProcessReport(int32_t timeout)
{
    return g_mockAclRt ? g_mockAclRt->aclrtProcessReport(timeout) : ACL_SUCCESS;
}

aclError aclrtUnSubscribeReport(uint64_t threadId, aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtUnSubscribeReport(threadId, stream) : ACL_SUCCESS;
}

aclError aclrtCreateEvent(aclrtEvent *event)
{
    return g_mockAclRt ? g_mockAclRt->aclrtCreateEvent(event) : ACL_SUCCESS;
}

aclError aclrtCreateEventWithFlag(aclrtEvent *event, uint32_t flag)
{
    return g_mockAclRt ? g_mockAclRt->aclrtCreateEventWithFlag(event, flag) : ACL_SUCCESS;
}

aclError aclrtCreateEventExWithFlag(aclrtEvent *event, uint32_t flag)
{
    return g_mockAclRt ? g_mockAclRt->aclrtCreateEventExWithFlag(event, flag) : ACL_SUCCESS;
}

aclError aclrtRecordEvent(aclrtEvent event, aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtRecordEvent(event, stream) : ACL_SUCCESS;
}

aclError aclrtResetEvent(aclrtEvent event, aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtResetEvent(event, stream) : ACL_SUCCESS;
}

aclError aclrtQueryEventStatus(aclrtEvent event, aclrtEventRecordedStatus *status)
{
    return g_mockAclRt ? g_mockAclRt->aclrtQueryEventStatus(event, status) : ACL_SUCCESS;
}

aclError aclrtGetEventId(aclrtEvent event, uint32_t *eventId)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetEventId(event, eventId) : ACL_SUCCESS;
}

aclError aclrtCreateNotify(aclrtNotify *notify, uint64_t flag)
{
    return g_mockAclRt ? g_mockAclRt->aclrtCreateNotify(notify, flag) : ACL_SUCCESS;
}

aclError aclrtDestroyNotify(aclrtNotify notify)
{
    return g_mockAclRt ? g_mockAclRt->aclrtDestroyNotify(notify) : ACL_SUCCESS;
}

aclError aclrtRecordNotify(aclrtNotify notify, aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtRecordNotify(notify, stream) : ACL_SUCCESS;
}

aclError aclrtWaitAndResetNotify(aclrtNotify notify, aclrtStream stream, uint32_t timeout)
{
    return g_mockAclRt ? g_mockAclRt->aclrtWaitAndResetNotify(notify, stream, timeout) : ACL_SUCCESS;
}

aclError aclrtGetNotifyId(aclrtNotify notify, uint32_t *notifyId)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetNotifyId(notify, notifyId) : ACL_SUCCESS;
}

aclError aclrtNotifyBatchReset(aclrtNotify *notifies, size_t num)
{
    return g_mockAclRt ? g_mockAclRt->aclrtNotifyBatchReset(notifies, num) : ACL_SUCCESS;
}

aclError aclrtNotifyGetExportKey(aclrtNotify notify, char *name, size_t len, uint64_t flag)
{
    return g_mockAclRt ? g_mockAclRt->aclrtNotifyGetExportKey(notify, name, len, flag) : ACL_SUCCESS;
}

aclError aclrtNotifyImportByKey(aclrtNotify *notify, const char *name, uint64_t flag)
{
    return g_mockAclRt ? g_mockAclRt->aclrtNotifyImportByKey(notify, name, flag) : ACL_SUCCESS;
}

aclError aclrtNotifySetImportPid(aclrtNotify notify, int32_t *pid, size_t num)
{
    return g_mockAclRt ? g_mockAclRt->aclrtNotifySetImportPid(notify, pid, num) : ACL_SUCCESS;
}

aclError aclrtNotifySetImportPidInterServer(aclrtNotify notify, aclrtServerPid *serverPids, size_t num)
{
    return g_mockAclRt ? g_mockAclRt->aclrtNotifySetImportPidInterServer(notify, serverPids, num) : ACL_SUCCESS;
}

aclError aclrtMalloc(void **devPtr, size_t size, aclrtMemMallocPolicy policy)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMalloc(devPtr, size, policy) : ACL_SUCCESS;
}

aclError aclrtMallocWithCfg(void **devPtr, size_t size, aclrtMemMallocPolicy policy, aclrtMallocConfig *cfg)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMallocWithCfg(devPtr, size, policy, cfg) : ACL_SUCCESS;
}

aclError aclrtMallocForTaskScheduler(void **devPtr, size_t size, aclrtMemMallocPolicy policy, aclrtMallocConfig *cfg)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMallocForTaskScheduler(devPtr, size, policy, cfg) : ACL_SUCCESS;
}

aclError aclrtMallocHostWithCfg(void **hostPtr, uint64_t size, aclrtMallocConfig *cfg)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMallocHostWithCfg(hostPtr, size, cfg) : ACL_SUCCESS;
}

aclError aclrtFree(void *devPtr)
{
    return g_mockAclRt ? g_mockAclRt->aclrtFree(devPtr) : ACL_SUCCESS;
}

aclError aclrtFreeHost(void *hostPtr)
{
    return g_mockAclRt ? g_mockAclRt->aclrtFreeHost(hostPtr) : ACL_SUCCESS;
}

aclError aclrtPointerGetAttributes(const void *ptr, aclrtPtrAttributes *attributes)
{
    return g_mockAclRt ? g_mockAclRt->aclrtPointerGetAttributes(ptr, attributes) : ACL_SUCCESS;
}

aclError aclrtHostRegister(void *ptr, uint64_t size, aclrtHostRegisterType type, void **devPtr)
{
    return g_mockAclRt ? g_mockAclRt->aclrtHostRegister(ptr, size, type, devPtr) : ACL_SUCCESS;
}

aclError aclrtHostUnregister(void *ptr)
{
    return g_mockAclRt ? g_mockAclRt->aclrtHostUnregister(ptr) : ACL_SUCCESS;
}

aclError aclrtMemcpy(void *dst, size_t destMax, const void *src, size_t count, aclrtMemcpyKind kind)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMemcpy(dst, destMax, src, count, kind) : ACL_SUCCESS;
}

aclError aclrtMemset(void *devPtr, size_t maxCount, int32_t value, size_t count)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMemset(devPtr, maxCount, value, count) : ACL_SUCCESS;
}

aclError aclrtMemcpyAsync(void *dst, size_t destMax, const void *src, size_t count, aclrtMemcpyKind kind, aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMemcpyAsync(dst, destMax, src, count, kind, stream) : ACL_SUCCESS;
}

aclError aclrtMemcpyAsyncWithOffset(void **dst, size_t destMax, size_t dstDataOffset, const void **src, size_t cnt, size_t srcDataOffset, aclrtMemcpyKind kind, aclrtStream stm)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMemcpyAsyncWithOffset(dst, destMax, dstDataOffset, src, cnt, srcDataOffset, kind, stm) : ACL_SUCCESS;
}

aclError aclrtGetMemInfo(aclrtMemAttr attr, size_t *freeMem, size_t *totalMem)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetMemInfo(attr, freeMem, totalMem) : ACL_SUCCESS;
}

aclError aclrtReserveMemAddress(void **virPtr, size_t size, size_t alignment, void *expectPtr, uint64_t flags)
{
    return g_mockAclRt ? g_mockAclRt->aclrtReserveMemAddress(virPtr, size, alignment, expectPtr, flags) : ACL_SUCCESS;
}

aclError aclrtReleaseMemAddress(void *virPtr)
{
    return g_mockAclRt ? g_mockAclRt->aclrtReleaseMemAddress(virPtr) : ACL_SUCCESS;
}

aclError aclrtMemRetainAllocationHandle(void *virPtr, aclrtDrvMemHandle *handle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMemRetainAllocationHandle(virPtr, handle) : ACL_SUCCESS;
}

aclError aclrtMemGetAddressRange(void *ptr, void **baseUserVa, size_t *baseVaSize)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMemGetAddressRange(ptr, baseUserVa, baseVaSize) : ACL_SUCCESS;
}

aclError aclrtReserveMemAddressNoUCMEMORY(void **virPtr, size_t size, size_t alignment, void *expectPtr, uint64_t flags)
{
    return g_mockAclRt ? g_mockAclRt->aclrtReserveMemAddressNoUCMEMORY(virPtr, size, alignment, expectPtr, flags) : ACL_SUCCESS;
}

aclError aclrtMallocPhysical(aclrtDrvMemHandle *handle, size_t size, const aclrtPhysicalMemProp *prop, uint64_t flags)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMallocPhysical(handle, size, prop, flags) : ACL_SUCCESS;
}

aclError aclrtFreePhysical(aclrtDrvMemHandle handle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtFreePhysical(handle) : ACL_SUCCESS;
}

aclError aclrtMapMem(void *virPtr, size_t size, size_t offset, aclrtDrvMemHandle handle, uint64_t flags)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMapMem(virPtr, size, offset, handle, flags) : ACL_SUCCESS;
}

aclError aclrtUnmapMem(void *devPtr)
{
    return g_mockAclRt ? g_mockAclRt->aclrtUnmapMem(devPtr) : ACL_SUCCESS;
}

aclError aclrtMemExportToShareableHandle(aclrtDrvMemHandle handle, aclrtMemHandleType handleType, uint64_t flags, uint64_t *shareableHandle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMemExportToShareableHandle(handle, handleType, flags, shareableHandle) : ACL_SUCCESS;
}

aclError aclrtMemImportFromShareableHandle(uint64_t shareableHandle, int32_t deviceId, aclrtDrvMemHandle *handle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMemImportFromShareableHandle(shareableHandle, deviceId, handle) : ACL_SUCCESS;
}

aclError aclrtMemSetPidToShareableHandle(uint64_t shareableHandle, int32_t *pid, size_t pidNum)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMemSetPidToShareableHandle(shareableHandle, pid, pidNum) : ACL_SUCCESS;
}

aclError aclrtMemGetAllocationGranularity(aclrtPhysicalMemProp *prop, aclrtMemGranularityOptions option, size_t *granularity)
{
    return g_mockAclRt ? g_mockAclRt->aclrtMemGetAllocationGranularity(prop, option, granularity) : ACL_SUCCESS;
}

aclError aclrtIpcMemGetExportKey(void *ptr, size_t byteCount, char *name, size_t nameLen, uint64_t flag)
{
    return g_mockAclRt ? g_mockAclRt->aclrtIpcMemGetExportKey(ptr, byteCount, name, nameLen, flag) : ACL_SUCCESS;
}

aclError aclrtIpcMemClose(const char *key)
{
    return g_mockAclRt ? g_mockAclRt->aclrtIpcMemClose(key) : ACL_SUCCESS;
}

aclError aclrtIpcMemImportByKey(void **ptr, const char *name, uint64_t flag)
{
    return g_mockAclRt ? g_mockAclRt->aclrtIpcMemImportByKey(ptr, name, flag) : ACL_SUCCESS;
}

aclError aclrtIpcMemSetImportPid(const char *key, int32_t *pid, size_t num)
{
    return g_mockAclRt ? g_mockAclRt->aclrtIpcMemSetImportPid(key, pid, num) : ACL_SUCCESS;
}

aclError aclrtIpcMemSetAttr(const char *key, aclrtIpcMemAttrType type, uint64_t attr)
{
    return g_mockAclRt ? g_mockAclRt->aclrtIpcMemSetAttr(key, type, attr) : ACL_SUCCESS;
}

aclError aclrtIpcMemImportPidInterServer(const char *name, aclrtServerPid *serverPids, size_t num)
{
    return g_mockAclRt ? g_mockAclRt->aclrtIpcMemImportPidInterServer(name, serverPids, num) : ACL_SUCCESS;
}

aclError aclrtBinaryUnLoad(aclrtBinHandle binHandle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtBinaryUnLoad(binHandle) : ACL_SUCCESS;
}

aclError aclrtBinaryGetFunction(const aclrtBinHandle binHandle, const char *kernelName, aclrtFuncHandle *funcHandle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtBinaryGetFunction(binHandle, kernelName, funcHandle) : ACL_SUCCESS;
}

aclError aclrtBinaryLoadFromFile(const char *binPath, aclrtBinaryLoadOptions *options, aclrtBinHandle *binHandle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtBinaryLoadFromFile(binPath, options, binHandle) : ACL_SUCCESS;
}

aclError aclrtBinaryLoadFromData(const void *data, size_t length, const aclrtBinaryLoadOptions *options, aclrtBinHandle *binHandle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtBinaryLoadFromData(data, length, options, binHandle) : ACL_SUCCESS;
}

aclError aclrtGetFunctionAddr(aclrtFuncHandle funcHandle, void **aicAddr, void **aivAddr)
{
    return g_mockAclRt ? g_mockAclRt->aclrtGetFunctionAddr(funcHandle, aicAddr, aivAddr) : ACL_SUCCESS;
}

aclError aclrtKernelArgsInit(aclrtFuncHandle funcHandle, aclrtArgsHandle *argsHandle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtKernelArgsInit(funcHandle, argsHandle) : ACL_SUCCESS;
}

aclError aclrtKernelArgsAppend(aclrtArgsHandle argsHandle, void *param, size_t paramSize, aclrtParamHandle *paramHandle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtKernelArgsAppend(argsHandle, param, paramSize, paramHandle) : ACL_SUCCESS;
}

aclError aclrtKernelArgsAppendPlaceHolder(aclrtArgsHandle argsHandle, aclrtParamHandle *paramHandle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtKernelArgsAppendPlaceHolder(argsHandle, paramHandle) : ACL_SUCCESS;
}

aclError aclrtKernelArgsGetPlaceHolderBuffer(aclrtArgsHandle argsHandle, aclrtParamHandle paramHandle, size_t dataSize, void **bufferAddr)
{
    return g_mockAclRt ? g_mockAclRt->aclrtKernelArgsGetPlaceHolderBuffer(argsHandle, paramHandle, dataSize, bufferAddr) : ACL_SUCCESS;
}

aclError aclrtLaunchKernelWithConfig(aclrtFuncHandle funcHandle, uint32_t numBlocks, aclrtStream stream, aclrtLaunchKernelCfg *cfg, aclrtArgsHandle argsHandle, void *reserve)
{
    return g_mockAclRt ? g_mockAclRt->aclrtLaunchKernelWithConfig(funcHandle, numBlocks, stream, cfg, argsHandle, reserve) : ACL_SUCCESS;
}

aclError aclrtKernelArgsFinalize(aclrtArgsHandle argsHandle)
{
    return g_mockAclRt ? g_mockAclRt->aclrtKernelArgsFinalize(argsHandle) : ACL_SUCCESS;
}

aclError aclrtLaunchKernelWithHostArgs(aclrtFuncHandle funcHandle, uint32_t numBlocks, aclrtStream stream, aclrtLaunchKernelCfg *cfg, void *hostArgs, size_t argsSize, aclrtPlaceHolderInfo *placeHolderArray, size_t placeHolderNum)
{
    return g_mockAclRt ? g_mockAclRt->aclrtLaunchKernelWithHostArgs(funcHandle, numBlocks, stream, cfg, hostArgs, argsSize, placeHolderArray, placeHolderNum) : ACL_SUCCESS;
}

aclError aclrtReduceAsync(void *dst, const void *src, uint64_t count, aclrtReduceKind kind, aclDataType type, aclrtStream stream, void *reserve)
{
    return g_mockAclRt ? g_mockAclRt->aclrtReduceAsync(dst, src, count, kind, type, stream, reserve) : ACL_SUCCESS;
}

aclError aclrtSnapShotCallbackRegister(aclrtSnapShotStage stage, aclrtSnapShotCallBack callback, void *args)
{
    return g_mockAclRt ? g_mockAclRt->aclrtSnapShotCallbackRegister(stage, callback, args) : ACL_SUCCESS;
}

aclError aclrtSnapShotCallbackUnregister(aclrtSnapShotStage stage, aclrtSnapShotCallBack callback)
{
    return g_mockAclRt ? g_mockAclRt->aclrtSnapShotCallbackUnregister(stage, callback) : ACL_SUCCESS;
}

aclError aclrtCacheLastTaskExtendInfo(const char *tag, size_t tagLen)
{
    return g_mockAclRt ? g_mockAclRt->aclrtCacheLastTaskExtendInfo(tag, tagLen) : ACL_SUCCESS;
}

aclError aclmdlRICaptureGetInfo(aclrtStream stream, aclmdlRICaptureStatus *status, aclmdlRI *modelRI)
{
    return g_mockAclRt ? g_mockAclRt->aclmdlRICaptureGetInfo(stream, status, modelRI) : ACL_SUCCESS;
}

aclError aclmdlRICaptureThreadExchangeMode(aclmdlRICaptureMode *mode)
{
    return g_mockAclRt ? g_mockAclRt->aclmdlRICaptureThreadExchangeMode(mode) : ACL_SUCCESS;
}

aclError aclmdlRIBindStream(aclmdlRI modelRI, aclrtStream stream, uint32_t flag)
{
    return g_mockAclRt ? g_mockAclRt->aclmdlRIBindStream(modelRI, stream, flag) : ACL_SUCCESS;
}

aclError aclmdlRIUnbindStream(aclmdlRI modelRI, aclrtStream stream)
{
    return g_mockAclRt ? g_mockAclRt->aclmdlRIUnbindStream(modelRI, stream) : ACL_SUCCESS;
}

aclError aclmdlRIDestroyRegisterCallback(aclmdlRI modelRI, aclrtCallback func, void *ptr)
{
    return g_mockAclRt ? g_mockAclRt->aclmdlRIDestroyRegisterCallback(modelRI, func, ptr) : ACL_SUCCESS;
}

} // extern "C"
