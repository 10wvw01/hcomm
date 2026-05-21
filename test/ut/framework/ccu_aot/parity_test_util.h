/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * Licensed under CANN Open Software License v2.0. See LICENSE for details.
 */

/**
 * @file parity_test_util.h
 * @brief Utilities for CCU AOT parity testing.
 */

#ifndef HCOMM_TEST_CCU_AOT_PARITY_TEST_UTIL_H
#define HCOMM_TEST_CCU_AOT_PARITY_TEST_UTIL_H

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

namespace hcomm {
namespace ccu {
namespace test {

// Read a file into a byte vector. Returns empty on failure.
std::vector<uint8_t> ReadFile(const std::string &path);

// Find the fixture directory. Checks:
//   1. HCOMM_CCU_AOT_FIXTURES_DIR env var
//   2. Relative to test binary: ../test/ut/framework/ccu_aot/fixtures/
//   3. Current working directory + fixtures/
std::string FindFixtureDir();

// Print a hex diff of two byte arrays, highlighting first N mismatches.
void PrintHexDiff(const uint8_t *expected, size_t expectedLen,
                  const uint8_t *actual, size_t actualLen,
                  size_t maxMismatches = 10);

} // namespace test
} // namespace ccu
} // namespace hcomm

#endif // HCOMM_TEST_CCU_AOT_PARITY_TEST_UTIL_H
