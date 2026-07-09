#pragma once

#include "gmock/gmock.h"
#include <cstdint>

class MockMmpa {
public:
    MOCK_METHOD(int, mmGetEnv, (const char *name, char *value, size_t len));
    MOCK_METHOD(void *, mmDlopen, (const char *fileName, int mode));
    MOCK_METHOD(void *, mmDlsym, (void *handle, const char *funcName));
    MOCK_METHOD(int, mmDlclose, (void *handle));
    MOCK_METHOD(int, mmCreateTask, (void *task, void *attr, void *(*startRoutine)(void *), void *arg));
    MOCK_METHOD(int, mmJoinTask, (void *task, void **retval));
    MOCK_METHOD(int, mmMutexInit, (void *mutex));
    MOCK_METHOD(int, mmMutexDestroy, (void *mutex));
    MOCK_METHOD(int, mmMutexLock, (void *mutex));
    MOCK_METHOD(int, mmMutexUnlock, (void *mutex));
};

extern MockMmpa *g_mockMmpa;
