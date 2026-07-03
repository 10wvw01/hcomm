# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

# asc-comm 产出 A5 AICPU 数据面整套 libccl_kernel.so + ccl_kernel.json，
# 以 ExternalProject 独立子工程方式构建，hcomm 不直接编译 asc-comm 源码。
# 该产物整体替换 hcomm 自身构建的 ccl_kernel target，打入 aicpu_hcomm.tar.gz。

include(ExternalProject)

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

set(ASC_COMM_ENABLED OFF)
if(_enable_asc_comm STREQUAL "ON")
    if(NOT ASC_COMM_SOURCE_PATH)
        message(FATAL_ERROR "[asc-comm] 未找到 asc-comm 源码目录，请通过 -DASC_COMM_SOURCE_PATH=<path> 指定")
    endif()
    set(ASC_COMM_ENABLED ON)
elseif(_enable_asc_comm STREQUAL "AUTO")
    if(ASC_COMM_SOURCE_PATH)
        set(ASC_COMM_ENABLED ON)
    else()
        message(STATUS "[asc-comm] source dir not found, skip asc-comm AICPU data-plane build")
    endif()
endif()

if(NOT ASC_COMM_ENABLED)
    return()
endif()

if(NOT EXISTS "${ASC_COMM_SOURCE_PATH}/CMakeLists.txt")
    message(FATAL_ERROR "[asc-comm] CMakeLists.txt not found in: ${ASC_COMM_SOURCE_PATH}")
endif()

# asc-comm 安装目录（与 hcomm install 布局对齐）
set(ASC_COMM_BUILD_DIR ${CMAKE_BINARY_DIR}/asc-comm-build)
set(ASC_COMM_INSTALL_DIR ${CMAKE_BINARY_DIR}/asc-comm-install)
# asc-comm 的 config.cmake 用 INSTALL_DEVICE_LIBRARY_DIR（<arch>-linux/devlib/device）放 so，
# 用 INSTALL_CCL_KERNEL_JSON_DIR（opp/built-in/op_impl/aicpu）放 json
if(ENABLE_BUILD_AARCH)
    set(_asc_comm_arch_dir "${CMAKE_SYSTEM_PROCESSOR}-linux")
else()
    set(_asc_comm_arch_dir "${CMAKE_HOST_SYSTEM_PROCESSOR}-linux")
endif()
set(ASC_COMM_INSTALLED_SO
    "${ASC_COMM_INSTALL_DIR}/${_asc_comm_arch_dir}/devlib/device/libccl_kernel.so")
set(ASC_COMM_INSTALLED_JSON
    "${ASC_COMM_INSTALL_DIR}/${INSTALL_CCL_KERNEL_JSON_DIR}/config/ccl_kernel.json")

# 透传关键变量，保证 asc-comm 与 hcomm device 使用同一套工具链和 CANN 环境
set(_asc_comm_cann_prefix "${ASCEND_INSTALL_PATH}")
if(NOT _asc_comm_cann_prefix)
    set(_asc_comm_cann_prefix "${ASCEND_CANN_PACKAGE_PATH}")
endif()
set(_asc_comm_cann_package_path "${ASCEND_CANN_PACKAGE_PATH}")
if(NOT _asc_comm_cann_package_path)
    set(_asc_comm_cann_package_path "${_asc_comm_cann_prefix}")
endif()
set(_asc_comm_acl_rt_include "${_CANN_ACL_RT_INCLUDE_DIR}")
set(_asc_comm_acl_rt_library "${_CANN_acl_rt_SHARED_LIBRARY}")

# 兜底解析 acl_rt。
# 父工程的 find_cann_package(acl_rt) 是个 macro，仅在 TOPLEVEL_PROJECT（或 acl_rt 在
# CANN_BINARY_COMPONENTS 里）时才真正调用 find_package。多仓联编 / CI 场景下 TOPLEVEL_PROJECT
# 可能为 OFF，此时 find_package 被跳过，_CANN_ACL_RT_* 从未被设置，下面守卫就会误报
# "has not found acl_rt"。因此这里在守卫前自己遍历 CANN 前缀解析一遍，保证不依赖父工程是否 find 过。
if(NOT _asc_comm_acl_rt_include OR _asc_comm_acl_rt_include MATCHES "-NOTFOUND$" OR
   NOT _asc_comm_acl_rt_library OR _asc_comm_acl_rt_library MATCHES "-NOTFOUND$")
    set(_asc_comm_acl_rt_prefixes "${_asc_comm_cann_prefix}" "${_asc_comm_cann_package_path}")
    list(APPEND _asc_comm_acl_rt_prefixes ${CMAKE_PREFIX_PATH})
    list(REMOVE_DUPLICATES _asc_comm_acl_rt_prefixes)

    if(NOT _asc_comm_acl_rt_include OR _asc_comm_acl_rt_include MATCHES "-NOTFOUND$")
        foreach(_p IN LISTS _asc_comm_acl_rt_prefixes)
            foreach(_inc "${_p}/include" "${_p}/runtime/include" "${_p}/acllib/include" "${_p}/fwkacllib/include")
                if(EXISTS "${_inc}/acl/acl.h" OR EXISTS "${_inc}/acl/acl_rt.h")
                    set(_asc_comm_acl_rt_include "${_inc}")
                    break()
                endif()
            endforeach()
            if(_asc_comm_acl_rt_include AND NOT _asc_comm_acl_rt_include MATCHES "-NOTFOUND$")
                break()
            endif()
        endforeach()
    endif()

    if(NOT _asc_comm_acl_rt_library OR _asc_comm_acl_rt_library MATCHES "-NOTFOUND$")
        foreach(_p IN LISTS _asc_comm_acl_rt_prefixes)
            foreach(_lib
                    "${_p}/lib64/libacl_rt.so"
                    "${_p}/runtime/lib64/libacl_rt.so"
                    "${_p}/lib64/stub/libacl_rt.so"
                    "${_p}/runtime/lib64/stub/libacl_rt.so"
                    "${_p}/acllib/lib64/libacl_rt.so"
                    "${_p}/fwkacllib/lib64/libacl_rt.so")
                if(EXISTS "${_lib}")
                    set(_asc_comm_acl_rt_library "${_lib}")
                    break()
                endif()
            endforeach()
            if(_asc_comm_acl_rt_library AND NOT _asc_comm_acl_rt_library MATCHES "-NOTFOUND$")
                break()
            endif()
        endforeach()
    endif()

    if(_asc_comm_acl_rt_include AND NOT _asc_comm_acl_rt_include MATCHES "-NOTFOUND$")
        message(STATUS "[asc-comm] resolved acl_rt include: ${_asc_comm_acl_rt_include}")
    endif()
    if(_asc_comm_acl_rt_library AND NOT _asc_comm_acl_rt_library MATCHES "-NOTFOUND$")
        message(STATUS "[asc-comm] resolved acl_rt library: ${_asc_comm_acl_rt_library}")
    endif()
endif()

if(NOT _asc_comm_acl_rt_include OR _asc_comm_acl_rt_include MATCHES "-NOTFOUND$" OR
   NOT _asc_comm_acl_rt_library OR _asc_comm_acl_rt_library MATCHES "-NOTFOUND$")
    message(FATAL_ERROR
        "[asc-comm] acl_rt not found. Searched CANN prefixes: ${_asc_comm_acl_rt_prefixes}. "
        "include=${_asc_comm_acl_rt_include}, library=${_asc_comm_acl_rt_library}. "
        "请确认 CANN 安装完整（含 include/acl/acl.h 与 lib64/libacl_rt.so），"
        "并通过 -p/--package-path 或 source set_env.sh 指向正确的 CANN 路径。")
endif()
set(_asc_comm_cmake_args
    -DCMAKE_INSTALL_PREFIX=${ASC_COMM_INSTALL_DIR}
    -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
    -DCANN_3RD_LIB_PATH=${CANN_3RD_LIB_PATH}
    -DBUILD_OPEN_PROJECT=${BUILD_OPEN_PROJECT}
    -DENABLE_AICPU_DATA_PLANE=ON
    -DENABLE_BUILD_AARCH=${ENABLE_BUILD_AARCH}
)
if(_asc_comm_cann_prefix)
    list(APPEND _asc_comm_cmake_args
        -DASCEND_INSTALL_PATH=${_asc_comm_cann_prefix}
        -DCMAKE_PREFIX_PATH=${_asc_comm_cann_prefix}
    )
endif()
if(_asc_comm_cann_package_path)
    list(APPEND _asc_comm_cmake_args -DASCEND_CANN_PACKAGE_PATH=${_asc_comm_cann_package_path})
endif()
if(_asc_comm_acl_rt_include)
    list(APPEND _asc_comm_cmake_args
        -D_CANN_ACL_RT_INCLUDE_DIR=${_asc_comm_acl_rt_include}
    )
endif()
if(_asc_comm_acl_rt_library)
    list(APPEND _asc_comm_cmake_args
        -D_CANN_acl_rt_SHARED_LIBRARY=${_asc_comm_acl_rt_library}
    )
endif()
set(_asc_comm_cann_cmake_source "")
if(DEFINED FETCHCONTENT_SOURCE_DIR_CANN-CMAKE)
    set(_asc_comm_cann_cmake_source "${FETCHCONTENT_SOURCE_DIR_CANN-CMAKE}")
elseif(DEFINED cann-cmake_SOURCE_DIR)
    set(_asc_comm_cann_cmake_source "${cann-cmake_SOURCE_DIR}")
endif()
if(_asc_comm_cann_cmake_source)
    list(APPEND _asc_comm_cmake_args
        -DFETCHCONTENT_SOURCE_DIR_CANN-CMAKE=${_asc_comm_cann_cmake_source}
    )
endif()

# 工具链透传（asc-comm 需与 hcomm device 同样交叉编译）
# 优先使用 hcomm device 的 toolchain file，保证两边编译器/toolchain 完全一致；
# 同时透传 TOOLCHAIN_DIR，供 asc-comm 自带 toolchain file 兜底推导。
if(DEFINED TOOLCHAIN_DIR)
    list(APPEND _asc_comm_cmake_args -DTOOLCHAIN_DIR=${TOOLCHAIN_DIR})
endif()
if(CMAKE_TOOLCHAIN_FILE)
    list(APPEND _asc_comm_cmake_args -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE})
endif()
if(CMAKE_C_COMPILER)
    list(APPEND _asc_comm_cmake_args -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER})
endif()
if(CMAKE_CXX_COMPILER)
    list(APPEND _asc_comm_cmake_args -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER})
endif()
if(CMAKE_C_AR)
    list(APPEND _asc_comm_cmake_args -DCMAKE_C_AR=${CMAKE_C_AR})
endif()
if(CMAKE_C_COMPILER_LAUNCHER)
    list(APPEND _asc_comm_cmake_args -DCMAKE_C_COMPILER_LAUNCHER=${CMAKE_C_COMPILER_LAUNCHER})
endif()
if(CMAKE_CXX_COMPILER_LAUNCHER)
    list(APPEND _asc_comm_cmake_args -DCMAKE_CXX_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER})
endif()
if(CMAKE_SYSTEM_NAME)
    list(APPEND _asc_comm_cmake_args -DCMAKE_SYSTEM_NAME=${CMAKE_SYSTEM_NAME})
endif()
if(CMAKE_SYSTEM_PROCESSOR)
    list(APPEND _asc_comm_cmake_args -DCMAKE_SYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR})
endif()
if(DEFINED CMAKE_HOST_SYSTEM_PROCESSOR)
    list(APPEND _asc_comm_cmake_args -DCMAKE_HOST_SYSTEM_PROCESSOR=${CMAKE_HOST_SYSTEM_PROCESSOR})
endif()

ExternalProject_Add(asc_comm
    SOURCE_DIR ${ASC_COMM_SOURCE_PATH}
    BINARY_DIR ${ASC_COMM_BUILD_DIR}
    DOWNLOAD_COMMAND ""
    CMAKE_ARGS ${_asc_comm_cmake_args}
    BUILD_ALWAYS TRUE
)

# 导出产物路径，供 device CMakeLists.txt 打包引用
set(ASC_COMM_INSTALLED_SO "${ASC_COMM_INSTALLED_SO}" CACHE FILEPATH "asc-comm built libccl_kernel.so path" FORCE)
set(ASC_COMM_INSTALLED_JSON "${ASC_COMM_INSTALLED_JSON}" CACHE FILEPATH "asc-comm built ccl_kernel.json path" FORCE)
