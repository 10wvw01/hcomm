/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * Licensed under CANN Open Software License v2.0. See LICENSE for details.
 */

#include "parity_test_util.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace hcomm {
namespace ccu {
namespace test {

std::vector<uint8_t> ReadFile(const std::string &path)
{
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.is_open()) return {};
    auto sz = f.tellg();
    if (sz <= 0) return {};
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    f.seekg(0);
    f.read(reinterpret_cast<char *>(buf.data()), sz);
    return buf;
}

std::string FindFixtureDir()
{
    // 1. Environment variable.
    if (const char *env = std::getenv("HCOMM_CCU_AOT_FIXTURES_DIR")) {
        return std::string(env);
    }
    // 2. Relative to source tree (for in-tree builds).
    return "test/ut/framework/ccu_aot/fixtures";
}

void PrintHexDiff(const uint8_t *expected, size_t expectedLen,
                  const uint8_t *actual, size_t actualLen,
                  size_t maxMismatches)
{
    size_t minLen = expectedLen < actualLen ? expectedLen : actualLen;
    size_t mismatches = 0;

    if (expectedLen != actualLen) {
        fprintf(stderr, "  Length mismatch: expected=%zu, actual=%zu\n",
                expectedLen, actualLen);
    }

    for (size_t i = 0; i < minLen && mismatches < maxMismatches; ++i) {
        if (expected[i] != actual[i]) {
            fprintf(stderr, "  [0x%04zx] expected=0x%02x actual=0x%02x\n",
                    i, expected[i], actual[i]);
            ++mismatches;
        }
    }

    if (mismatches >= maxMismatches) {
        fprintf(stderr, "  ... (truncated, more mismatches follow)\n");
    }
}

} // namespace test
} // namespace ccu
} // namespace hcomm
