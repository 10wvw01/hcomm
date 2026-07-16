# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2025 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

add_library(intf_pub_base INTERFACE)

target_compile_definitions(intf_llt_pub_base INTERFACE
	CFG_BUILD_DEBUG
)

set(ASAN_OPTIONS
    -fsanitize=address
    -fsanitize=leak
    -fsanitize-recover=address,all
    -fno-stack-protector
    -fno-omit-frame-pointer
)
set(GCOV_OPTIONS
    -fprofile-arcs
    -ftest-coverage
)
target_compile_options(intf_pub_base INTERFACE
    $<$<COMPILE_LANGUAGE:CXX>:-std=c++17>
    $<$<BOOL:${ENABLE_ASAN}>:${ASAN_OPTIONS}>
    $<$<BOOL:${ENABLE_GCOV}>:${GCOV_OPTIONS}>
    -D_GLIBCXX_USE_CXX11_ABI=0
    -g
    -w
    -fPIC
    -pipe
)

target_link_options(intf_pub_base INTERFACE
    $<$<BOOL:${ENABLE_ASAN}>:-fsanitize=address -fsanitize=leak -fsanitize-recover=address>
    $<$<BOOL:${ENABLE_GCOV}>:-fprofile-arcs -ftest-coverage>
)

target_link_libraries(intf_llt_pub_base INTERFACE
    $<$<BOOL:${ENABLE_GCOV}>:-lgcov>
)

# UT/ST 使用的接口库
add_library(intf_pub_llt INTERFACE)

target_link_libraries(intf_pub_llt INTERFACE
    $<BUILD_INTERFACE:intf_pub_base>
    $<BUILD_INTERFACE:json>
    $<$<BOOL:${ENABLE_TEST}>:GTest::gmock>
    $<$<BOOL:${ENABLE_TEST}>:GTest::gtest>
    $<$<BOOL:${ENABLE_TEST}>:GTest::gtest_main>
    -Wl,--as-needed
    $<$<BOOL:${ENABLE_TEST}>:mockcpp>
    -lrt
    -ldl
    -pthread
    -Wl,--no-as-needed
    -Wl,-rpath,${CMAKE_INSTALL_PREFIX}/lib
)
