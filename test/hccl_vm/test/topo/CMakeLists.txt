# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

add_executable(test_rank_addr_utils
    rank_addr_utils_test.cc
    ${CMAKE_SOURCE_DIR}/src/topo/rank_addr_utils.cc
)

target_include_directories(test_rank_addr_utils PRIVATE
    ${CMAKE_SOURCE_DIR}/src/topo
    ${CMAKE_SOURCE_DIR}/third_party/nlohmann_json
)

target_link_libraries(test_rank_addr_utils PRIVATE
    gtest_main
    gtest
)

set_target_properties(test_rank_addr_utils PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/output/bin"
)
