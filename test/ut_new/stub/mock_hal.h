#pragma once

#include "gmock/gmock.h"
#include "hccl_common.h"

class MockHal {
public:
    MOCK_METHOD(HcclResult, GetRunSideIsDevice, (bool *isDeviceSide));
    MOCK_METHOD(HcclResult, hrtHalGetDeviceType, (uint32_t devId, DevType *devType));
    MOCK_METHOD(HcclResult, hrtHalGetDeviceInfo, (uint32_t devId, int32_t moduleType, int32_t infoType, int64_t *value));
};

extern MockHal *g_mockHal;
