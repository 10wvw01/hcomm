# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

# 将 asc-comm 作为 device 子工程，仅构建 A5 AICPU 数据面库。
# libccl_kernel.so 和 ccl_kernel.json 仍由 HCOMM 构建。

option(ENABLE_ASC_COMM "Build asc-comm AICPU data plane" ON)

set(ASC_COMM_SOURCE_PATH "" CACHE PATH "asc-comm source root (empty: auto-detect)")

if(NOT ENABLE_ASC_COMM)
    return()
endif()

# 自动发现 asc-comm 源码目录
if(NOT ASC_COMM_SOURCE_PATH)
    set(_asc_comm_candidates
        "${HCOMM_DIR}/../asc-comm"
        "${HCOMM_DIR}/../asc/asc-comm"
        "${HCOMM_DIR}/../../asc-comm"
        "${HCOMM_DIR}/../../asc/asc-comm"
        "${HCOMM_DIR}/../../../asc-comm"
        "${HCOMM_DIR}/../../../asc/asc-comm"
        "${CANN_3RD_LIB_PATH}/asc-comm"
    )
    foreach(_c IN LISTS _asc_comm_candidates)
        if(EXISTS "${_c}/CMakeLists.txt" AND EXISTS "${_c}/cmake/aicpu_data_plane_sources.cmake")
            get_filename_component(ASC_COMM_SOURCE_PATH "${_c}" REALPATH)
            message(STATUS "[asc-comm] found source dir: ${ASC_COMM_SOURCE_PATH}")
            break()
        endif()
    endforeach()
endif()

if(NOT ASC_COMM_SOURCE_PATH)
    message(FATAL_ERROR "[asc-comm] 未找到 asc-comm 源码目录，请通过 -DASC_COMM_SOURCE_PATH=<path> 指定")
endif()

if(NOT EXISTS "${ASC_COMM_SOURCE_PATH}/CMakeLists.txt")
    message(FATAL_ERROR "[asc-comm] CMakeLists.txt not found in: ${ASC_COMM_SOURCE_PATH}")
endif()

# 复用 device 工程已初始化的 CANN 依赖，避免 asc-comm 子工程重复加载三方库。
# 统一构建模式还会通过 ENABLE_UNIFIED_BUILD 启用 add_cann_third_party，因此两个开关都需关闭。
set(_asc_comm_saved_toplevel "${TOPLEVEL_PROJECT}")
set(_asc_comm_saved_unified "${ENABLE_UNIFIED_BUILD}")
set(TOPLEVEL_PROJECT OFF)
set(ENABLE_UNIFIED_BUILD OFF)
add_subdirectory("${ASC_COMM_SOURCE_PATH}" "${CMAKE_BINARY_DIR}/asc-comm-build")
set(TOPLEVEL_PROJECT "${_asc_comm_saved_toplevel}")
set(ENABLE_UNIFIED_BUILD "${_asc_comm_saved_unified}")

if(TARGET ccl_kernel OR TARGET ccl_kernel_json)
    message(FATAL_ERROR
        "[asc-comm] detected legacy ccl_kernel/ccl_kernel_json target from asc-comm. "
        "Please update asc-comm so its AICPU data-plane target is aicpu_data_plane.")
endif()
if(NOT TARGET aicpu_data_plane)
    message(FATAL_ERROR "[asc-comm] target aicpu_data_plane not found")
endif()
