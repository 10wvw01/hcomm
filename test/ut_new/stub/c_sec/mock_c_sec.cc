/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "mock_c_sec.h"

#include <string.h>
#include <stdio.h>
#include <stdarg.h>

thread_local MockCSec *g_mockCSec = nullptr;

extern "C" {

errno_t memset_s(void *dest, size_t destMax, int c, size_t count)
{
    if (g_mockCSec) return g_mockCSec->memset_s(dest, destMax, c, count);
    memset(dest, c, count);
    return 0;
}

errno_t memmove_s(void *dest, size_t destMax, const void *src, size_t count)
{
    if (g_mockCSec) return g_mockCSec->memmove_s(dest, destMax, src, count);
    memmove(dest, src, count);
    return 0;
}

errno_t memcpy_s(void *dest, size_t destMax, const void *src, size_t count)
{
    if (g_mockCSec) return g_mockCSec->memcpy_s(dest, destMax, src, count);
    memcpy(dest, src, count);
    return 0;
}

errno_t strcpy_s(char *strDest, size_t destMax, const char *strSrc)
{
    if (g_mockCSec) return g_mockCSec->strcpy_s(strDest, destMax, strSrc);
    strcpy(strDest, strSrc);
    return 0;
}

errno_t strncpy_s(char *strDest, size_t destMax, const char *strSrc, size_t count)
{
    if (g_mockCSec) return g_mockCSec->strncpy_s(strDest, destMax, strSrc, count);
    strncpy(strDest, strSrc, count);
    return 0;
}

errno_t strcat_s(char *strDest, size_t destMax, const char *strSrc)
{
    if (g_mockCSec) return g_mockCSec->strcat_s(strDest, destMax, strSrc);
    strcat(strDest, strSrc);
    return 0;
}

int sprintf_s(char *strDest, size_t destMax, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsprintf(strDest, format, args);
    va_end(args);
    return 1;
}

int vsnprintf_s(char *strDest, size_t destMax, size_t count, const char *format, va_list arglist)
{
    vsnprintf(strDest, count, format, arglist);
    return 0;
}

int snprintf_s(char *strDest, size_t destMax, size_t count, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(strDest, count, format, args);
    va_end(args);
    return 1;
}

int sscanf_s(const char *buffer, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int ret = vsscanf(buffer, format, args);
    va_end(args);
    return ret;
}

errno_t memcpy_sOptAsm(void *dest, size_t destMax, const void *src, size_t count)
{
    if (g_mockCSec) return g_mockCSec->memcpy_sOptAsm(dest, destMax, src, count);
    return memcpy_s(dest, destMax, src, count);
}

errno_t memcpy_sOptTc(void *dest, size_t destMax, const void *src, size_t count)
{
    if (g_mockCSec) return g_mockCSec->memcpy_sOptTc(dest, destMax, src, count);
    return memcpy_s(dest, destMax, src, count);
}

} // extern "C"
