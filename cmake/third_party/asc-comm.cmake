# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

# 构建 asc-comm 的 aicpu 数据面 so，并将其安装到 hcomm 打包目录
# 注意：asc-comm 的 aicpu so 工程仍在开发中，下面的 cache 变量均为占位符，
#       等 asc-comm 仓库确定源码路径、cmake 子目录、target 名与 so 产出路径后替换即可。

# asc-comm 源码根目录
set(ASC_COMM_SOURCE_PATH "" CACHE PATH "asc-comm 源码根目录")
# asc-comm 内提供 aicpu so 的 cmake 子目录（相对源码根）
set(ASC_COMM_AICPU_SUBDIR "src/aicore/mc2" CACHE STRING "asc-comm 中 aicpu so 工程的 cmake 子目录")
# asc-comm 产出的 aicpu so 对应的 cmake target 名
set(ASC_COMM_AICPU_TARGET "aicpu_kernel" CACHE STRING "asc-comm aicpu so 的 cmake target 名")
# asc-comm aicpu so 的最终文件名
set(ASC_COMM_AICPU_SO_NAME "libaicpu_kernel.so" CACHE STRING "asc-comm aicpu so 文件名")

# asc-comm 构建产物目录
set(ASC_COMM_AICPU_BUILD_DIR ${CMAKE_BINARY_DIR}/asc-comm-aicpu-build)
set(ASC_COMM_AICPU_INSTALL_DIR ${CMAKE_BINARY_DIR}/asc-comm-aicpu-install)
set(ASC_COMM_AICPU_SO_FILE
    ${ASC_COMM_AICPU_INSTALL_DIR}/${CMAKE_SYSTEM_PROCESSOR}-linux/lib64/${ASC_COMM_AICPU_SO_NAME})
set(ASC_COMM_COPY_FILE_SCRIPT ${CMAKE_CURRENT_LIST_DIR}/copy_file.cmake)

# 源码路径自动探测：优先用外部传入的 ASC_COMM_SOURCE_PATH，否则在常见相对位置查找
if(NOT ASC_COMM_SOURCE_PATH)
    set(_asc_comm_candidates
        "${PROJECT_SOURCE_DIR}/../asc-comm"
        "${PROJECT_SOURCE_DIR}/../../asc-comm"
        "${PROJECT_SOURCE_DIR}/../asc/asc-comm"
        "${PROJECT_SOURCE_DIR}/../../asc/asc-comm"
    )
    if(CANN_3RD_LIB_PATH)
        list(APPEND _asc_comm_candidates "${CANN_3RD_LIB_PATH}/asc-comm")
    endif()
    foreach(_candidate IN LISTS _asc_comm_candidates)
        if(IS_DIRECTORY "${_candidate}/${ASC_COMM_AICPU_SUBDIR}")
            get_filename_component(ASC_COMM_SOURCE_PATH "${_candidate}" REALPATH)
            message(STATUS "[asc-comm] found source dir: ${ASC_COMM_SOURCE_PATH}")
            break()
        endif()
    endforeach()
endif()

if(NOT ASC_COMM_SOURCE_PATH)
    message(FATAL_ERROR "[asc-comm] 未找到 asc-comm 源码目录，请通过 -DASC_COMM_SOURCE_PATH=<path> 指定")
endif()

# 通过 add_subdirectory 复用 asc-comm 自身的 cmake 工程编译 aicpu so
add_subdirectory(
    ${ASC_COMM_SOURCE_PATH}/${ASC_COMM_AICPU_SUBDIR}
    ${ASC_COMM_AICPU_BUILD_DIR}
)

# 将 asc-comm 编译出的 aicpu so 拷贝到统一的 install 暂存目录
add_custom_command(
    OUTPUT ${ASC_COMM_AICPU_SO_FILE}
    COMMAND ${CMAKE_COMMAND}
        -DINPUT=$<TARGET_FILE:${ASC_COMM_AICPU_TARGET}>
        -DOUTPUT=${ASC_COMM_AICPU_SO_FILE}
        -P ${ASC_COMM_COPY_FILE_SCRIPT}
    DEPENDS ${ASC_COMM_AICPU_TARGET}
    VERBATIM
)
add_custom_target(asc_comm_aicpu_so ALL
    DEPENDS ${ASC_COMM_AICPU_SO_FILE}
)

# 打包依赖：让 package 目标依赖 aicpu so 的产出
if(TARGET package)
    add_dependencies(package asc_comm_aicpu_so)
endif()

# 安装到 hcomm 的 aicpu kernel 目录（与 libaicpu_custom.so 等保持一致）
install(FILES ${ASC_COMM_AICPU_SO_FILE}
    DESTINATION ${INSTALL_CCL_KERNEL_JSON_DIR}/kernel
    COMPONENT hcomm
)
