#pragma once

#include "gmock/gmock.h"
#include <cstdint>
#include <string>

class MockMsprof {
public:
    MOCK_METHOD(uint64_t, MsprofSysCycleTime, ());
    MOCK_METHOD(int32_t, MsprofRegisterCallback, (uint32_t moduleId, void *handle));
    MOCK_METHOD(int32_t, MsprofReportApi, (uint32_t agingFlag, const void *api));
    MOCK_METHOD(uint64_t, MsprofGetHashId, (const char *hashInfo, size_t length));
};

extern thread_local MockMsprof *g_mockMsprof;
