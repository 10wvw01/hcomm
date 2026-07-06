/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
// 数据完整性校验（修正 C5）。写侧填模式，读侧校验。
// -----------------------------------------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <cstring>
#include <string>

namespace hcomm_test {

class DataVerifier {
public:
    static bool FillPattern(void *buf, uint64_t len, uint8_t seed)
    {
        if (buf == nullptr || len == 0) {
            return false;
        }
        uint8_t *p = static_cast<uint8_t *>(buf);
        for (uint64_t i = 0; i < len; i++) {
            p[i] = static_cast<uint8_t>((seed + i) & 0xFF);
        }
        return true;
    }

    static bool CheckPattern(const void *buf, uint64_t len, uint8_t seed, const std::string &tag)
    {
        if (buf == nullptr || len == 0) {
            return false;
        }
        const uint8_t *p = static_cast<const uint8_t *>(buf);
        for (uint64_t i = 0; i < len; i++) {
            uint8_t expect = static_cast<uint8_t>((seed + i) & 0xFF);
            if (p[i] != expect) {
                std::fprintf(stderr, "[DataVerifier] %s mismatch @%lu: got=0x%02x expect=0x%02x\n", tag.c_str(),
                             static_cast<unsigned long>(i), p[i], expect);
                return false;
            }
        }
        return true;
    }

    static bool Equal(const void *a, const void *b, uint64_t len, const std::string &tag)
    {
        if (a == nullptr || b == nullptr || len == 0) {
            return false;
        }
        if (std::memcmp(a, b, static_cast<size_t>(len)) != 0) {
            std::fprintf(stderr, "[DataVerifier] %s mismatch (len=%lu)\n", tag.c_str(),
                         static_cast<unsigned long>(len));
            return false;
        }
        return true;
    }
};

}  // namespace hcomm_test
