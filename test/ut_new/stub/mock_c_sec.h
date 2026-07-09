#pragma once

#include "gmock/gmock.h"
#include "securec.h"

class MockCSec {
public:
    MOCK_METHOD(errno_t, memset_s, (void *dest, size_t destMax, int c, size_t count));
    MOCK_METHOD(errno_t, memmove_s, (void *dest, size_t destMax, const void *src, size_t count));
    MOCK_METHOD(errno_t, memcpy_s, (void *dest, size_t destMax, const void *src, size_t count));
    MOCK_METHOD(errno_t, strcpy_s, (char *strDest, size_t destMax, const char *strSrc));
    MOCK_METHOD(errno_t, strncpy_s, (char *strDest, size_t destMax, const char *strSrc, size_t count));
    MOCK_METHOD(errno_t, strcat_s, (char *strDest, size_t destMax, const char *strSrc));
    MOCK_METHOD(errno_t, memcpy_sOptAsm, (void *dest, size_t destMax, const void *src, size_t count));
    MOCK_METHOD(errno_t, memcpy_sOptTc, (void *dest, size_t destMax, const void *src, size_t count));
};

extern MockCSec *g_mockCSec;
