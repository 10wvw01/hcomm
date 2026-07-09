# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2025 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

if(NOT BUILD_OPEN_PROJECT)
    set(INSTALL_CCL_KERNEL_JSON_DIR ${INSTALL_LIBRARY_DIR})
    set(INSTALL_DPU_KERNEL_JSON_DIR ${INSTALL_LIBRARY_DIR})
    message(STATUS "BUILD_OPEN_PROJECT=${BUILD_OPEN_PROJECT}")
    message(STATUS "TOP_DIR=${TOP_DIR}")
    message(STATUS "CANN_3RD_LIB_PATH=${CANN_3RD_LIB_PATH}")
    message(STATUS "INSTALL_LIBRARY_DIR=${INSTALL_LIBRARY_DIR}")
endif()

if(NOT DEFINED HCOMM_DIR)
    set(HCOMM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/..")
endif()

# AIV算子调测阶段可配置为1以打开AscendC打印功能
if(NOT DEFINED ASCENDC_DUMP)
    set(ASCENDC_DUMP "0")
endif()

message(STATUS "HCOMM_DIR=${HCOMM_DIR}")
message(STATUS "ASCENDC_DUMP=${ASCENDC_DUMP}")
message(STATUS "PRODUCT_SIDE=${PRODUCT_SIDE}")

# 组件间对外头文件目录
add_library(hcomm_headers INTERFACE)
target_include_directories(hcomm_headers INTERFACE
    $<BUILD_INTERFACE:${HCOMM_DIR}/include>
    $<BUILD_INTERFACE:${HCOMM_DIR}/include/hccl>
    $<BUILD_INTERFACE:${HCOMM_DIR}/pkg_inc>
    $<BUILD_INTERFACE:${HCOMM_DIR}/pkg_inc/hccl>
    $<BUILD_INTERFACE:${HCOMM_DIR}/include/hcomm>
    $<BUILD_INTERFACE:${HCOMM_DIR}/include/hcomm/ccu>
    $<BUILD_INTERFACE:${HCOMM_DIR}/pkg_inc/hcomm>
    $<BUILD_INTERFACE:${HCOMM_DIR}/pkg_inc/hcomm/ccu>
)

add_library(hccl_headers INTERFACE)
target_include_directories(hccl_headers INTERFACE
    $<BUILD_INTERFACE:${HCOMM_DIR}/include>
    $<BUILD_INTERFACE:${HCOMM_DIR}/include/hccl>
    $<BUILD_INTERFACE:${HCOMM_DIR}/pkg_inc>
    $<BUILD_INTERFACE:${HCOMM_DIR}/pkg_inc/hccl>
    $<BUILD_INTERFACE:${HCOMM_DIR}/pkg_inc/hcomm>
    $<INSTALL_INTERFACE:include>
    $<INSTALL_INTERFACE:include/hccl>
    $<INSTALL_INTERFACE:include/hccl/external>
    $<INSTALL_INTERFACE:include/hccl/external/hccl>
)

# 获取 src/legacy/ascend950 所有子目录，用于设置头文件搜索路径
set(LEGACY_ASCEND950_INCLUDE_LIST)
FILE(GLOB_RECURSE LEGACY_DIRS LIST_DIRECTORIES TRUE ${HCOMM_DIR}/src/legacy/ascend950)
foreach(dir ${LEGACY_DIRS})
    if((IS_DIRECTORY ${dir}) AND (${dir} MATCHES "src/legacy/ascend950"))
        list(APPEND LEGACY_ASCEND950_INCLUDE_LIST ${dir}) 
    endif()
endforeach()

# 将子目录添加到构建过程
add_subdirectory(legacy)            # 包含 ascend910 和 ascend950
add_subdirectory(base_comm)         # 基础通信组件
add_subdirectory(coll_communicator_mgr) # 集合通信组件

if(PRODUCT_SIDE STREQUAL "device")
    # asc-comm 启用时，仅让 ccl_kernel 编译期屏蔽数据面 C-adapter 函数体（避免与
    # libaicpu_data_plane.so 符号重复），但绝不让 libccl_kernel.so 运行时 NEEDED
    # data_plane.so。libccl_kernel.so 是被 device AICPU loader 独立 dlopen 的
    # registry 库（见 ccl_kernel.ini），其 registry/init 入口（如
    # RunAicpuIndOpCommInit）并不引用数据面符号；只有 ins_executor 等执行路径才用到
    # 迁移到 asc-comm 的 A5 transport/stream 实现。若强链 data_plane.so，会与
    # data_plane 反向依赖 ccl_kernel 形成 .so 循环，导致 dlopen libccl_kernel.so
    # 时 "open so failed"。数据面符号保留为未定义符号，由最终 consumer（custom
    # kernel / example，见 aicpu_custom.cmake 链接 libaicpu_data_plane.so）在加载时
    # 通过全局符号作用域解析。
    if(COMMAND hcomm_configure_ccl_kernel_asc_comm_aicpu_data_plane)
        hcomm_configure_ccl_kernel_asc_comm_aicpu_data_plane()
    endif()

    # 定义 aicpu_custom 库，在 device 侧使用。
    include(legacy/ascend910/framework/aicpu_custom.cmake)
endif()
