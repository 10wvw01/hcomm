# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software; you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------
# hcomm_test ST 框架构建：
#   - MOCK_HCOMM=ON  → 链接 libhcomm_test_mock.a（独立 mock 库），不依赖真实 libhcomm/libhccl/ascendcl
#   - MOCK_HCOMM=OFF → 链接真实 libhcomm/libhccl/ascendcl，可跑真实 NPU 与 hccl-vm
# ST_TASKS 门控：build.sh --hcomm_test/-hcomm_test_mock 触发。
# -----------------------------------------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.16.0)
project(hcomm_test CXX)

option(MOCK_HCOMM "enable mock hccl (no real NPU/hccl_vm needed)" OFF)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/hcomm_test_utils.cmake)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ST_TASKS 门控
if(NOT ("all" IN_LIST ST_TASKS OR "hcomm_test" IN_LIST ST_TASKS))
    return()
endif()

set(HCOMM_CODE_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
set(ASCEND_HOME_PATH $ENV{ASCEND_HOME_PATH} CACHE PATH "Ascend SDK root")
set(ACL_INC_DIR "${ASCEND_HOME_PATH}/include")
set(ACL_LIB_DIR "${ASCEND_HOME_PATH}/lib64")

link_directories(${ACL_LIB_DIR})

# 用例源文件自动收集：新增用例只需在 cases/ 下新建 .cpp + REGISTER_HCOMM_TEST 宏，无需改 CMake（提升可扩展性）
file(GLOB_RECURSE HCOMM_TEST_CASES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/cases/*.cc"
)
set(HCOMM_TEST_SOURCES
    framework/src/main.cc
    ${HCOMM_TEST_CASES}
)

# shim.cc 提供 memset_s（真实 HcclChannelDescInit inline 调用，MOCK 与非 MOCK 均需）
list(APPEND HCOMM_TEST_SOURCES env/src/shim.cc)
if(MOCK_HCOMM)
    list(APPEND HCOMM_TEST_SOURCES env/src/mock_provider.cc)
endif()

add_executable(hcomm_test ${HCOMM_TEST_SOURCES})

target_include_directories(hcomm_test PRIVATE
    ${HCOMM_CODE_ROOT}/include
    ${HCOMM_CODE_ROOT}/include/hccl
    ${HCOMM_CODE_ROOT}/pkg_inc
    ${HCOMM_CODE_ROOT}/src/pub_inc
    ${CMAKE_CURRENT_SOURCE_DIR}/framework/include
    ${CMAKE_CURRENT_SOURCE_DIR}/env/include
    ${CMAKE_CURRENT_SOURCE_DIR}/utils/include
    ${ACL_INC_DIR}
)

if(MOCK_HCOMM)
    target_compile_definitions(hcomm_test PRIVATE MOCK_HCOMM=1)
    target_compile_options(hcomm_test PRIVATE -O0 -g)
    target_link_libraries(hcomm_test PRIVATE pthread)
else()
    target_compile_definitions(hcomm_test PRIVATE MOCK_HCOMM=0)
    EnsureSharedOrStub(hcomm HCCL_FWK_TO_LINK ${ACL_LIB_DIR})
    EnsureSharedOrStub(hccl HCCL_TO_LINK ${ACL_LIB_DIR})
    target_link_libraries(hcomm_test PRIVATE ${HCCL_FWK_TO_LINK} ${HCCL_TO_LINK} ascendcl pthread)
    link_directories(${ACL_LIB_DIR})
    # post-build: 删除 build 目录下的 libhcomm.so/libhccl.so，强制用运行时库
    add_custom_command(TARGET hcomm_test POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E remove $<TARGET_FILE_DIR:hcomm_test>/libhcomm.so
        COMMAND ${CMAKE_COMMAND} -E remove $<TARGET_FILE_DIR:hcomm_test>/libhccl.so)
endif()

message(STATUS "hcomm_test: MOCK_HCOMM=${MOCK_HCOMM}, ASCEND_HOME_PATH=${ASCEND_HOME_PATH}")
