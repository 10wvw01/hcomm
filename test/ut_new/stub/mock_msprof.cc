#include "mock_msprof.h"

MockMsprof *g_mockMsprof = nullptr;

extern "C" {

uint64_t MsprofSysCycleTime()
{
    if (g_mockMsprof) return g_mockMsprof->MsprofSysCycleTime();
    return 0;
}

int32_t MsprofRegisterCallback(uint32_t moduleId, void *handle)
{
    if (g_mockMsprof) return g_mockMsprof->MsprofRegisterCallback(moduleId, handle);
    return 0;
}

int32_t MsprofReportApi(uint32_t agingFlag, const void *api)
{
    if (g_mockMsprof) return g_mockMsprof->MsprofReportApi(agingFlag, api);
    return 0;
}

uint64_t MsprofGetHashId(const char *hashInfo, size_t length)
{
    if (g_mockMsprof) return g_mockMsprof->MsprofGetHashId(hashInfo, length);
    return 0;
}

} // extern "C"
