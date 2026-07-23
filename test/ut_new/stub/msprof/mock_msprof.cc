#include "mock_msprof.h"
#include "mock_stub_macro.h"

thread_local MockMsprof *g_mockMsprof = nullptr;

extern "C" {

uint64_t MsprofSysCycleTime() { return MSPROF_MOCK_CALL(MsprofSysCycleTime); }
int32_t MsprofRegisterCallback(uint32_t moduleId, void *handle) { return MSPROF_MOCK_CALL(MsprofRegisterCallback, moduleId, handle); }
int32_t MsprofReportApi(uint32_t agingFlag, const void *api) { return MSPROF_MOCK_CALL(MsprofReportApi, agingFlag, api); }
uint64_t MsprofGetHashId(const char *hashInfo, size_t length) { return MSPROF_MOCK_CALL(MsprofGetHashId, hashInfo, length); }

} // extern "C"
