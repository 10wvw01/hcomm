# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

# asc-comm 默认只产出 A5 AICPU 纯数据面库 libaicpu_data_plane.so。
# HCOMM 内置 AICPU kernel registry（libccl_kernel.so + ccl_kernel.json）仍由 hcomm
# 自身构建，避免 RunAicpuIndOpCommInit 等控制/资源初始化入口落入 asc-comm。
# 以 add_subdirectory 方式纳入 device 构建（同进程），复用同一套 CANN 环境、
# 工具链与 find_cann_package 结果，无需 ExternalProject 的变量透传 / acl_rt 兜底。

set(ENABLE_ASC_COMM "ON" CACHE STRING "Build asc-comm AICPU data plane: AUTO, ON, or OFF")
set_property(CACHE ENABLE_ASC_COMM PROPERTY STRINGS AUTO ON OFF)

set(ASC_COMM_SOURCE_PATH "" CACHE PATH "asc-comm source root (empty: auto-detect)")

string(TOUPPER "${ENABLE_ASC_COMM}" _enable_asc_comm)
if(NOT _enable_asc_comm MATCHES "^(AUTO|ON|OFF)$")
    message(FATAL_ERROR "ENABLE_ASC_COMM must be AUTO, ON, or OFF")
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

set(_asc_comm_enabled OFF)
set(ASC_COMM_AICPU_DATA_PLANE_ENABLED OFF)
if(_enable_asc_comm STREQUAL "ON")
    if(NOT ASC_COMM_SOURCE_PATH)
        message(FATAL_ERROR "[asc-comm] 未找到 asc-comm 源码目录，请通过 -DASC_COMM_SOURCE_PATH=<path> 指定")
    endif()
    set(_asc_comm_enabled ON)
elseif(_enable_asc_comm STREQUAL "AUTO")
    if(ASC_COMM_SOURCE_PATH)
        set(_asc_comm_enabled ON)
    else()
        message(STATUS "[asc-comm] source dir not found, skip asc-comm AICPU data-plane build")
    endif()
endif()

if(NOT _asc_comm_enabled)
    # 未启用 asc-comm 时，由 hcomm 自带的 hcomm_utils 提供三方 target
    include(${HCOMM_DIR}/cmake/hcomm_utils.cmake)
    return()
endif()

if(NOT EXISTS "${ASC_COMM_SOURCE_PATH}/CMakeLists.txt")
    message(FATAL_ERROR "[asc-comm] CMakeLists.txt not found in: ${ASC_COMM_SOURCE_PATH}")
endif()

# 以子工程方式纳入构建。asc-comm 的 fetch_cann_cmake.cmake 在非顶层
# (PROJECT_SOURCE_DIR 已设) 时整体跳过，init_cann_project 因 CANN_PROJECT_INITED
# 守卫跳过，find_cann_package 因 TOPLEVEL_PROJECT=OFF 被宏跳过 —— 直接复用 device
# 已 find 的 acl_rt 等结果。
#
# hcomm_utils 统一由 asc-comm 这份提供：预先 include 让 include_guard(GLOBAL) 生效，
# 避免 add_subdirectory 后 asc-comm CMakeLists.txt:50 重复 include 重复创建
# ascend_kms_headers / tls_adp 等 IMPORTED target。
include(${ASC_COMM_SOURCE_PATH}/cmake/hcomm_utils.cmake)
# 临时关闭 TOPLEVEL_PROJECT 与 ENABLE_UNIFIED_BUILD，使 asc-comm 子工程里的
# find_cann_package / add_cann_third_party 被宏跳过（复用 device 已 find/add 的结果）。
# 两个宏的门控条件分别是：
#   find_cann_package:  TOPLEVEL_PROJECT OR ... OR CANN_BINARY_COMPONENTS_ALL
#   add_cann_third_party: TOPLEVEL_PROJECT OR ENABLE_UNIFIED_BUILD
# 只关 TOPLEVEL_PROJECT 不够 —— CI 联编会传 -DENABLE_UNIFIED_BUILD=true，导致 asc-comm 的
# add_cann_third_party(openssl) 仍执行 include(openssl.cmake)，触发 include_guard(GLOBAL)
# 抢先记录路径，device 侧同名 include 被 guard 跳过，OPENSSL_INCLUDE_DIR 等普通变量只在
# asc-comm 子作用域设置而不传播到 device 父作用域，rs.c 编译时报 openssl/crypto.h 找不到。
set(_asc_comm_saved_toplevel "${TOPLEVEL_PROJECT}")
set(_asc_comm_saved_unified "${ENABLE_UNIFIED_BUILD}")
set(TOPLEVEL_PROJECT OFF)
set(ENABLE_UNIFIED_BUILD OFF)
add_subdirectory(${ASC_COMM_SOURCE_PATH} ${CMAKE_BINARY_DIR}/asc-comm-build)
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

set(ASC_COMM_AICPU_DATA_PLANE_TARGET aicpu_data_plane CACHE STRING "asc-comm pure AICPU data-plane target" FORCE)
set(ASC_COMM_AICPU_DATA_PLANE_ENABLED ON)

# asc-comm 启用时，让 ccl_kernel 编译期屏蔽数据面 C-adapter 函数体（这些函数由
# libaicpu_data_plane.so 提供实现），避免符号重复定义。
#
# 注意：这里只设置编译宏，绝不给 ccl_kernel 链接 libaicpu_data_plane.so。
# libccl_kernel.so 是被 device AICPU loader 独立 dlopen 的 registry 库，若对
# data_plane.so 产生运行时 NEEDED，会与 data_plane 反向依赖 ccl_kernel 形成 .so
# 循环，导致 dlopen libccl_kernel.so 时 "open so failed"。ccl_kernel 中引用到的
# 数据面符号保留为未定义符号，由最终 consumer（custom kernel / example，链接
# libaicpu_data_plane.so）在加载时通过全局符号作用域解析。
function(hcomm_configure_ccl_kernel_asc_comm_aicpu_data_plane)
    if(NOT ASC_COMM_AICPU_DATA_PLANE_ENABLED OR NOT TARGET ccl_kernel)
        return()
    endif()
    if(NOT TARGET ${ASC_COMM_AICPU_DATA_PLANE_TARGET})
        message(FATAL_ERROR "[asc-comm] target ${ASC_COMM_AICPU_DATA_PLANE_TARGET} not found")
    endif()

    target_compile_definitions(ccl_kernel PRIVATE HCOMM_AICPU_DATA_PLANE_EXTERNAL)
    message(STATUS "[asc-comm] ccl_kernel uses external data-plane (no runtime NEEDED on ${ASC_COMM_AICPU_DATA_PLANE_TARGET})")
endfunction()
