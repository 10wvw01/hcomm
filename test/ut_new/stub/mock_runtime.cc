#include "mock_runtime.h"
#include "mock_stub_macro.h"

MockRuntime *g_mockRuntime = nullptr;

extern "C" {

HcclResult hrtGetDevice(s32 *deviceLogicId)
{
    if (g_mockRuntime) return g_mockRuntime->hrtGetDevice(deviceLogicId);
    if (deviceLogicId) *deviceLogicId = 0;
    return HCCL_SUCCESS;
}

HcclResult hrtGetDeviceRefresh(s32 *deviceLogicId)
{
    if (g_mockRuntime) return g_mockRuntime->hrtGetDeviceRefresh(deviceLogicId);
    if (deviceLogicId) *deviceLogicId = 0;
    return HCCL_SUCCESS;
}

HcclResult hrtGetDeviceCount(u32 *count)
{
    if (g_mockRuntime) return g_mockRuntime->hrtGetDeviceCount(count);
    if (count) *count = 8;
    return HCCL_SUCCESS;
}

HcclResult hrtGetDeviceType(DevType &devType)
{
    if (g_mockRuntime) return g_mockRuntime->hrtGetDeviceType(&devType);
    devType = DevType::DEV_TYPE_910B;
    return HCCL_SUCCESS;
}

HcclResult hrtGetDevicePhyIdByIndex(u32 deviceLogicId, u32 &devicePhyId, bool isRefresh)
{
    if (g_mockRuntime) return g_mockRuntime->hrtGetDevicePhyIdByIndex(deviceLogicId, &devicePhyId);
    devicePhyId = deviceLogicId;
    return HCCL_SUCCESS;
}

HcclResult hrtGetDeviceIndexByPhyId(u32 devicePhyId, u32 &deviceLogicId)
{
    if (g_mockRuntime) return g_mockRuntime->hrtGetDeviceIndexByPhyId(devicePhyId, &deviceLogicId);
    deviceLogicId = devicePhyId;
    return HCCL_SUCCESS;
}

HcclResult hrtGetTaskIdAndStreamID(u32 &taskId, u32 &streamId)
{
    if (g_mockRuntime) return g_mockRuntime->hrtGetTaskIdAndStreamID(&taskId, &streamId);
    taskId = 0;
    streamId = 0;
    return HCCL_SUCCESS;
}

HcclResult hrtSetDevice(s32 deviceLogicId) { return HCCL_MOCK_CALL(hrtSetDevice, deviceLogicId); }
HcclResult hrtResetDevice(s32 deviceLogicId) { return HCCL_MOCK_CALL(hrtResetDevice, deviceLogicId); }
HcclResult hrtCtxGetCurrent(HcclRtContext *ctx) { return HCCL_MOCK_CALL(hrtCtxGetCurrent, ctx); }
HcclResult hrtCtxSetCurrent(HcclRtContext ctx) { return HCCL_MOCK_CALL(hrtCtxSetCurrent, ctx); }

HcclResult hrtMalloc(void **devPtr, u64 size, bool level2Address)
{
    if (g_mockRuntime) return g_mockRuntime->hrtMalloc(devPtr, size);
    if (devPtr) *devPtr = malloc(size);
    return devPtr ? HCCL_SUCCESS : HCCL_E_PTR;
}

HcclResult hrtFree(void *devPtr)
{
    if (g_mockRuntime) return g_mockRuntime->hrtFree(devPtr);
    free(devPtr);
    return HCCL_SUCCESS;
}

HcclResult hrtMemSyncCopy(void *dst, u64 destMax, const void *src, u64 count, int kind)
{
    if (g_mockRuntime) return g_mockRuntime->hrtMemSyncCopy(dst, destMax, src, count, kind);
    memcpy(dst, src, count);
    return HCCL_SUCCESS;
}

HcclResult hrtMemAsyncCopy(void *dst, u64 destMax, const void *src, u64 count,
    int kind, rtStream_t stream)
{
    if (g_mockRuntime) return g_mockRuntime->hrtMemAsyncCopy(dst, destMax, src, count, static_cast<int>(kind), stream);
    memcpy(dst, src, count);
    return HCCL_SUCCESS;
}

HcclResult hcclStreamSynchronize(HcclRtStream stream, s32 execTimeOut) { return HCCL_MOCK_CALL(hrtStreamSynchronize, stream); }
HcclResult hrtNotifyReset(aclrtNotify notify) { return HCCL_MOCK_CALL(hrtNotifyReset, notify); }

HcclResult hrtGetNotifyID(aclrtNotify signal, u32 *notifyID)
{
    if (g_mockRuntime) return g_mockRuntime->hrtGetNotifyID(signal, notifyID);
    if (notifyID) *notifyID = 0;
    return HCCL_SUCCESS;
}

HcclResult hrtEventCreateWithFlag(HcclRtEvent *evt) { return HCCL_MOCK_CALL(hrtEventCreateWithFlag, evt); }

HcclResult hrtGetEventID(HcclRtEvent event, uint32_t *eventId)
{
    if (g_mockRuntime) return g_mockRuntime->hrtGetEventID(event, eventId);
    if (eventId) *eventId = 0;
    return HCCL_SUCCESS;
}

HcclResult hrtStreamActive(HcclRtStream activeStream, HcclRtStream stream) { return HCCL_MOCK_CALL(hrtStreamActive, activeStream, stream); }

HcclResult hrtGetStreamId(HcclRtStream stream, s32 &streamId)
{
    if (g_mockRuntime) return g_mockRuntime->hrtGetStreamId(stream, &streamId);
    streamId = 0;
    return HCCL_SUCCESS;
}

HcclResult hrtCacheLastTaskExtendInfo(const char *tag, size_t tagLen) { return HCCL_MOCK_CALL(hrtCacheLastTaskExtendInfo, tag, tagLen); }
HcclResult hrtSubscribeReport(u64 threadId, rtStream_t &stream) { return HCCL_MOCK_CALL(hrtSubscribeReport, threadId, &stream); }
HcclResult hrtProcessReport(s32 timeout) { return HCCL_MOCK_CALL(hrtProcessReport, timeout); }

HcclResult hrtGetStreamAvailableNum(u32 &maxStrCount)
{
    if (g_mockRuntime) return g_mockRuntime->hrtGetStreamAvailableNum(&maxStrCount);
    maxStrCount = 48;
    return HCCL_SUCCESS;
}

} // extern "C"
