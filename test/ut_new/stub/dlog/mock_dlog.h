#pragma once

#include "gmock/gmock.h"
#include <cstdint>
#include <cstdarg>

class MockDlog {
public:
    MOCK_METHOD(int32_t, CheckLogLevel, (int32_t moduleId, int32_t logLevel));
    MOCK_METHOD(int32_t, dlog_getlevel, (int32_t moduleId, int32_t *enableEvent));
    MOCK_METHOD(int32_t, dlog_setlevel, (int32_t moduleId, int32_t level, int32_t enableEvent));
};

extern thread_local MockDlog *g_mockDlog;
