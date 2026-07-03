/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "securec.h"
#include <stdlib.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// Auto-generated stub for securec (CANN 安全 C 函数库) APIs.
// Source: legacy test/ut/stub/llt_stub_sec.c + llt_stub_mm.c.
// Order follows the declaration order in securec.h.
// securec.h 已经用 extern "C" 包裹所有 SECUREC_API 声明，因此此处不需要再额外包裹。

extern int sec_cpy_ret;
int g_sprintf_s_flag = 0;
int g_sprintf_s_flag1 = 1;

// ---- from securec.h ----
SECUREC_API errno_t memset_s(void *dest, size_t destMax, int c, size_t count)
{
	memset(dest, c, count);
	return 0;
}

// ---- from securec.h ----
SECUREC_API errno_t memmove_s(void *dest, size_t destMax, const void *src, size_t count)
{
	memmove(dest, src, count);
	return 0;
}

// ---- from securec.h ----
SECUREC_API errno_t memcpy_s(void *dest, size_t destMax, const void *src, size_t count)
{
	memcpy(dest, src, count);
	return 0;
}

// ---- from securec.h ----
SECUREC_API errno_t strcpy_s(char *strDest, size_t destMax, const char *strSrc)
{
    strcpy(strDest, strSrc);
    return 0;
}

// ---- from securec.h ----
SECUREC_API errno_t strncpy_s(char *strDest, size_t destMax, const char *strSrc, size_t count)
{
	strncpy(strDest, strSrc, count);
	return 0;
}

// ---- from securec.h ----
SECUREC_API errno_t strcat_s(char *strDest, size_t destMax, const char *strSrc)
{
    if (strcat(strDest, strSrc) != strDest) {
        return -1;
    }
    return 0;
}

// ---- from securec.h ----
SECUREC_API int sprintf_s(char *strDest, size_t destMax, const char *format, ...)
{
        va_list args;
        va_start(args, format);
        vsprintf(strDest, format, args);
        va_end (args);
        return 1;
}

// ---- from securec.h ----
int vsnprintf_s(char* strDest, size_t destMax, size_t count, const char* format, va_list arglist)
{
    vsnprintf(strDest, count, format, arglist);
    if(g_sprintf_s_flag1 > 0) {
        return 0;
    }
    else {
        return -1;
    }
}

// ---- from securec.h ----
SECUREC_API int snprintf_s(char *strDest, size_t destMax, size_t count, const char *format, ...)
{
        va_list args;
        va_start(args, format);
        vsnprintf(strDest, count, format, args);
        va_end (args);
        return 1;
}

// ---- from securec.h ----
SECUREC_API int sscanf_s(const char *buffer, const char *format, ...)
{
	va_list args;
	int ret;
	va_start(args, format);
	ret = vsscanf(buffer, format, args);
	va_end (args);
	return ret;
}

// ---- internal variants defined in securec.h ----
errno_t memcpy_sOptAsm(void *dest, size_t destMax, const void *src, size_t count)
{
    return memcpy_s(dest, destMax, src, count);
}

errno_t memcpy_sOptTc(void *dest, size_t destMax, const void *src, size_t count)
{
    return memcpy_s(dest, destMax, src, count);
}