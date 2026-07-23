/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef UT_STUB_C_SEC_H
#define UT_STUB_C_SEC_H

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

extern thread_local MockCSec *g_mockCSec;

#endif  // UT_STUB_C_SEC_H
