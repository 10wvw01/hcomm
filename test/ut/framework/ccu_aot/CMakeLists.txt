# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# Licensed under CANN Open Software License v2.0. See LICENSE for details.

# CCU AOT Parity Test
#
# Requires: fixture .ccuobj files in fixtures/ directory (CI-injected).
# Set HCOMM_CCU_AOT_FIXTURES_DIR to override fixture location.

add_executable(ccu_aot_parity_test
    parity_test.cc
    parity_test_util.cc
)

target_include_directories(ccu_aot_parity_test
    PRIVATE ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/src/framework/next/comms/ccu/aot_loader
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(ccu_aot_parity_test
    PRIVATE hcomm_ccu_aot_loader
)

# Copy fixtures from ccu_translator release tarball if available.
set(CCU_AOT_FIXTURES_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    CACHE PATH "Directory containing .ccuobj fixture files")

add_test(NAME ccu_aot_parity
    COMMAND ccu_aot_parity_test
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)
set_tests_properties(ccu_aot_parity PROPERTIES
    ENVIRONMENT "HCOMM_CCU_AOT_FIXTURES_DIR=${CCU_AOT_FIXTURES_DIR}"
)
