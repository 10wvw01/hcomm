#pragma once

#include "gmock/gmock.h"
#include <cstdint>

class MockMetadef {
public:
    MOCK_METHOD(int64_t, GetInputCDim, (void *kernel_context, size_t index));
    MOCK_METHOD(bool, AppendAttr, (const void *attr, void *attrs));
};

extern MockMetadef *g_mockMetadef;
