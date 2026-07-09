#pragma once

#include "gmock/gmock.h"
#include "hccl_common.h"
#include "dtype_common.h"

class MockRuntime {
public:
    MOCK_METHOD(HcclResult, hrtGetDevice, (s32 *deviceLogicId));
    MOCK_METHOD(HcclResult, hrtGetDeviceRefresh, (s32 *deviceLogicId));
    MOCK_METHOD(HcclResult, hrtGetDeviceCount, (u32 *count));
    MOCK_METHOD(HcclResult, hrtGetDeviceType, (DevType *devType));
    MOCK_METHOD(HcclResult, hrtGetDevicePhyIdByIndex, (u32 deviceLogicId, u32 *devicePhyId));
    MOCK_METHOD(HcclResult, hrtGetDeviceIndexByPhyId, (u32 devicePhyId, u32 *deviceLogicId));
    MOCK_METHOD(HcclResult, hrtGetTaskIdAndStreamID, (u32 *taskId, u32 *streamId));
    MOCK_METHOD(HcclResult, hrtSetDevice, (s32 deviceLogicId));
    MOCK_METHOD(HcclResult, hrtResetDevice, (s32 deviceLogicId));
    MOCK_METHOD(HcclResult, hrtCtxGetCurrent, (HcclRtContext *ctx));
    MOCK_METHOD(HcclResult, hrtCtxSetCurrent, (HcclRtContext ctx));
    MOCK_METHOD(HcclResult, hrtMalloc, (void **devPtr, u64 size));
    MOCK_METHOD(HcclResult, hrtFree, (void *devPtr));
    MOCK_METHOD(HcclResult, hrtMemSyncCopy, (void *dst, u64 destMax, const void *src, u64 count, int kind));
    MOCK_METHOD(HcclResult, hrtMemAsyncCopy, (void *dst, u64 destMax, const void *src, u64 count, int kind, rtStream_t stream));
    MOCK_METHOD(HcclResult, hrtStreamSynchronize, (rtStream_t stream));
    MOCK_METHOD(HcclResult, hrtNotifyReset, (aclrtNotify notify));
    MOCK_METHOD(HcclResult, hrtGetNotifyID, (aclrtNotify signal, u32 *notifyID));
    MOCK_METHOD(HcclResult, hrtEventCreateWithFlag, (HcclRtEvent *evt));
    MOCK_METHOD(HcclResult, hrtGetEventID, (HcclRtEvent event, uint32_t *eventId));
    MOCK_METHOD(HcclResult, hrtStreamActive, (HcclRtStream activeStream, HcclRtStream stream));
    MOCK_METHOD(HcclResult, hrtGetStreamId, (HcclRtStream stream, s32 *streamId));
    MOCK_METHOD(HcclResult, hrtCacheLastTaskExtendInfo, (const char *tag, size_t tagLen));
    MOCK_METHOD(HcclResult, hrtSubscribeReport, (u64 threadId, rtStream_t *stream));
    MOCK_METHOD(HcclResult, hrtProcessReport, (s32 timeout));
    MOCK_METHOD(HcclResult, hrtGetStreamAvailableNum, (u32 *maxStrCount));
};

extern MockRuntime *g_mockRuntime;
