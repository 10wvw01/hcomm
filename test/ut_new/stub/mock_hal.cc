#include "mock_hal.h"

MockHal *g_mockHal = nullptr;

HcclResult GetRunSideIsDevice(bool &isDeviceSide)
{
    if (g_mockHal) return g_mockHal->GetRunSideIsDevice(&isDeviceSide);
    isDeviceSide = false;
    return HCCL_SUCCESS;
}

HcclResult hrtHalGetDeviceType(const uint32_t devId, DevType &devType)
{
    if (g_mockHal) return g_mockHal->hrtHalGetDeviceType(devId, &devType);
    devType = DevType::DEV_TYPE_910B;
    return HCCL_SUCCESS;
}

HcclResult hrtHalGetDeviceInfo(uint32_t devId, int32_t moduleType, int32_t infoType, int64_t *value)
{
    if (g_mockHal) return g_mockHal->hrtHalGetDeviceInfo(devId, moduleType, infoType, value);
    if (value) *value = 0;
    return HCCL_SUCCESS;
}
