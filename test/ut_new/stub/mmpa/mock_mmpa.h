#pragma once

#include "gmock/gmock.h"
#include <cstdint>

class MockMmpa {
public:
    MOCK_METHOD(int, mmGetEnv, (const char *name, char *value, size_t len));
    MOCK_METHOD(void *, mmDlopen, (const char *fileName, int mode));
    MOCK_METHOD(void *, mmDlsym, (void *handle, const char *funcName));
    MOCK_METHOD(int, mmDlclose, (void *handle));
};

extern thread_local MockMmpa *g_mockMmpa;
