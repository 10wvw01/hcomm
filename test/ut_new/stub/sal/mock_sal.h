#pragma once

#include "gmock/gmock.h"
#include "hccl_common.h"
#include <cstdint>
#include <string>

class MockSal {
public:
    MOCK_METHOD(HcclResult, SalGetUniqueId, (char *salUniqueId, int maxLen));
    MOCK_METHOD(s64, SalGetSysTime, ());
    MOCK_METHOD(s32, SalGetPid, ());
    MOCK_METHOD(s32, SalGetTid, ());
    MOCK_METHOD(std::string, SalGetEnv, (const char *name));
    MOCK_METHOD(HcclResult, SalGetCurrentTimestamp, (u64 *timestamp));
};

extern thread_local MockSal *g_mockSal;
