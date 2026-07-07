# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2025 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------
cmake_minimum_required(VERSION 3.16.0)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(ENABLE_CLANG_TIDY "Run clang-tidy during C/C++ compilation." OFF)
option(ENABLE_TRACY "Compile Tracy client sources into HCOMM targets." OFF)
if(ENABLE_CLANG_TIDY)
    find_program(CLANG_TIDY_BIN NAMES clang-tidy clang-tidy-18 clang-tidy-17 clang-tidy-16)
    if(CLANG_TIDY_BIN)
        set(CMAKE_C_CLANG_TIDY "${CLANG_TIDY_BIN};--config-file=${CMAKE_SOURCE_DIR}/.clang-tidy")
        set(CMAKE_CXX_CLANG_TIDY "${CLANG_TIDY_BIN};--config-file=${CMAKE_SOURCE_DIR}/.clang-tidy")
        message(STATUS "clang-tidy enabled: ${CLANG_TIDY_BIN}")
    else()
        message(WARNING "ENABLE_CLANG_TIDY is ON, but clang-tidy was not found.")
    endif()
endif()
option(BUILD_OPEN_PROJECT   "Build open hcomm project."     ON)
option(ENABLE_BUILD_DEVICE  "Build hcomm device project."   OFF)
option(ENABLE_BUILD_AARCH   "Build hcomm aarch project."    OFF)
option(ENABLE_EXPERIMENTAL  "Build experimental components." OFF)

# 默认只编译 host 侧
if(NOT DEFINED PRODUCT_SIDE)
    set(PRODUCT_SIDE "host")
endif()

# 构建 Device 侧需设置 TOOLCHAIN_DIR 环境变量
if(DEFINED ENV{TOOLCHAIN_DIR} AND ENABLE_BUILD_DEVICE)
    set(ENABLE_DEVICE ON)
else()
    set(ENABLE_DEVICE OFF)
endif()

message(STATUS "ASCEND_CANN_PACKAGE_PATH=${ASCEND_CANN_PACKAGE_PATH}")
message(STATUS "CANN_3RD_LIB_PATH=${CANN_3RD_LIB_PATH}")
message(STATUS "PRODUCT_SIDE=${PRODUCT_SIDE}")
message(STATUS "BUILD_OPEN_PROJECT=${BUILD_OPEN_PROJECT}")
message(STATUS "ENABLE_BUILD_DEVICE=${ENABLE_BUILD_DEVICE}")
message(STATUS "ENABLE_BUILD_AARCH=${ENABLE_BUILD_AARCH}")
message(STATUS "ENABLE_EXPERIMENTAL=${ENABLE_EXPERIMENTAL}")

set(HCOMM_DIR         "${CMAKE_CURRENT_SOURCE_DIR}")
set(HCC_TOOLCHAIN_DIR "${ASCEND_CANN_PACKAGE_PATH}/toolkit/toolchain/hcc")
set(HCC_CXX_COMPILER  "${HCC_TOOLCHAIN_DIR}/bin/aarch64-target-linux-gnu-g++")
set(HCC_C_COMPILER    "${HCC_TOOLCHAIN_DIR}/bin/aarch64-target-linux-gnu-gcc")
set(HCC_C_AR          "${HCC_TOOLCHAIN_DIR}/bin/aarch64-target-linux-gnu-ar")

# 交叉编译场景（x86机器上编译arm包）
if(ENABLE_BUILD_AARCH)
    message(STATUS "TOOLCHAIN_DIR=${HCC_TOOLCHAIN_DIR}")
    set(CMAKE_SYSTEM_NAME Linux)
    set(CMAKE_SYSTEM_PROCESSOR aarch64)
    set(TOOLCHAIN_DIR      ${HCC_TOOLCHAIN_DIR})
    set(CMAKE_CXX_COMPILER ${HCC_CXX_COMPILER})
    set(CMAKE_C_COMPILER   ${HCC_C_COMPILER})
endif()

# 引入CANN/cmake库
include(cmake/fetch_cann_cmake.cmake)
project(hcomm)

# 初始化 CANN 项目配置
init_cann_project(PREPEND_MODULE_PATH)
add_cann_target_options()

# 采用 C++17 标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_FLAGS_RELEASE "")
set(CMAKE_CXX_FLAGS_RELEASE "")

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL "12.0.0" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS "13.0.0")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-error=stringop-overread")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wno-error=stringop-overread")
endif()

# 获取 CPU 核心数
if(${CMAKE_SYSTEM_NAME} STREQUAL "Linux")
    execute_process(
        COMMAND nproc
        OUTPUT_VARIABLE CPU_CORES
        OUTPUT_STRIP_TRAILING_WHITESPACE
    ) 
elseif(${CMAKE_SYSTEM_NAME} STREQUAL "Windows")
    execute_process(
        COMMAND wmic cpu get NumberOfCores /value
        OUTPUT_VARIABLE CPU_CORES
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    # 解析输出
    string(REGEX REPLACE "NumberOfCores=([0-9]+)" "\\1" CPU_CORES "${CPU_CORES}")
else()
    # 默认设置为 1
    set(CPU_CORES 1)
endif()

math(EXPR JOBS "${CPU_CORES} * 2")
message(STATUS "Detected JOBS: ${JOBS}")
set(CMAKE_JOB_POOL_COMPILE "${JOBS}")
set(CMAKE_JOB_POOL_LINK "${JOBS}")

if(ENABLE_TEST)
    enable_testing()
    include(cmake/config.cmake)
    include(cmake/intf_pub_gccnative.cmake)
    # 三方件
    include(cmake/third_party/mockcpp.cmake)
    add_cann_third_party(json)
    add_cann_third_party(gtest)
    add_cann_third_party(rdma-core)
    if(NOT DEFINED RDMA_CORE_INCLUDE_DIR OR NOT IS_DIRECTORY "${RDMA_CORE_INCLUDE_DIR}")
        message(WARNING "add_cann_third_party(rdma-core) did not provide a valid RDMA_CORE_INCLUDE_DIR, fallback to local rdma-core setup")
        include(cmake/third_party/rdma-core-local.cmake)
    endif()
    # 添加子目录
    add_subdirectory(test)

elseif(BUILD_OPEN_PROJECT)
    include(cmake/config.cmake)
    include(cmake/package.cmake)
    include(cmake/func.cmake)
    include(version.cmake)
    # 三方件
    include(cmake/hcomm_utils.cmake)
    include(cmake/third_party/ubengine.cmake)
    add_cann_third_party(json)
    add_cann_third_party(openssl)
    add_cann_third_party(rdma-core)
    if(NOT DEFINED RDMA_CORE_INCLUDE_DIR OR NOT IS_DIRECTORY "${RDMA_CORE_INCLUDE_DIR}")
        message(WARNING "add_cann_third_party(rdma-core) did not provide a valid RDMA_CORE_INCLUDE_DIR, fallback to local rdma-core setup")
        include(cmake/third_party/rdma-core-local.cmake)
    endif()
    if(ENABLE_TRACY AND EXISTS "${HCOMM_DIR}/cmake/third_party/tracy.cmake")
        include(cmake/third_party/tracy.cmake)
    else()
        set(ENABLE_TRACY OFF)
    endif()
    # 查找依赖包
    find_cann_package(acl_rt MODULE REQUIRED)
    find_cann_package(asc_devkit MODULE REQUIRED)
    find_cann_package(ascend_hal MODULE REQUIRED)
    find_cann_package(atrace MODULE REQUIRED)
    find_cann_package(error_manager MODULE REQUIRED)
    find_cann_package(mmpa MODULE REQUIRED)
    find_cann_package(msprof MODULE REQUIRED)
    find_cann_package(runtime MODULE REQUIRED)
    find_cann_package(securec MODULE REQUIRED)
    find_cann_package(tsdclient MODULE REQUIRED)
    find_cann_package(unified_dlog MODULE REQUIRED)
    # 检查构建依赖
    check_cann_pkg_build_deps("hcomm")
    add_version_info_targets()
    # 配置打包
    pack_built_in()
    # 添加子目录
    add_subdirectory(src)
    add_subdirectory(python)

    # Device 侧编译构建
    if(ENABLE_DEVICE)
        include(ExternalProject)
        ExternalProject_Add(hcomm_device
            SOURCE_DIR ${HCOMM_DIR}/cmake/device
            BINARY_DIR ${HCOMM_DEVICE_BUILD_PATH}
            CMAKE_ARGS
                -DTOOLCHAIN_DIR=${HCC_TOOLCHAIN_DIR}
                -DCMAKE_TOOLCHAIN_FILE=${HCOMM_DIR}/cmake/aarch64-hcc-toolchain.cmake
                -DCMAKE_C_COMPILER=${HCC_C_COMPILER}
                -DCMAKE_CXX_COMPILER=${HCC_CXX_COMPILER}
                -DCMAKE_C_COMPILER_LAUNCHER=${CMAKE_C_COMPILER_LAUNCHER}
                -DCMAKE_CXX_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER}
                -DCMAKE_C_AR=${HCC_C_AR}
                -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
                -DCMAKE_INSTALL_PREFIX=${HCOMM_DEVICE_INSTALL_PATH}
                -DASCEND_INSTALL_PATH=${ASCEND_INSTALL_PATH}
                -DBUILD_OPEN_PROJECT=${BUILD_OPEN_PROJECT}
                -DCANN_3RD_LIB_PATH=${CANN_3RD_LIB_PATH}
                -DOPENSSL_SRC_BASE_DIR=${OPENSSL_SRC_BASE_DIR}
                -DENABLE_TRACY=${ENABLE_TRACY}
                -DENABLE_SIGN=${ENABLE_SIGN}
                -DCUSTOM_SIGN_SCRIPT=${CUSTOM_SIGN_SCRIPT}
                -DVERSION_INFO=${VERSION_INFO}
            INSTALL_COMMAND ${CMAKE_CPACK_COMMAND}
            BUILD_ALWAYS TRUE
        )

        # 安装 device 侧编译产物
        install(FILES
            ${HCOMM_DEVICE_BUILD_PATH}/device-hcomm.tar.gz
            DESTINATION .
            COMPONENT hcomm
        )
    elseif(DEFINED BUILD_DEVICE_DIR AND EXISTS "${BUILD_DEVICE_DIR}/device_build/device-hcomm.tar.gz")
        # CMakePresets 分阶段构建：解包预构建的 device 产物，铺到运行时布局
        # （ccl_kernel.json / libaicpu_custom.so / libccl_kernel.so 等，否则运行时 LoadBinaryFromFile 找不到）
        set(HCOMM_DEVICE_EXTRACT_DIR "${CMAKE_BINARY_DIR}/device_extracted")
        file(REMOVE_RECURSE "${HCOMM_DEVICE_EXTRACT_DIR}")
        file(MAKE_DIRECTORY "${HCOMM_DEVICE_EXTRACT_DIR}")
        execute_process(
            COMMAND ${CMAKE_COMMAND} -E tar xfz "${BUILD_DEVICE_DIR}/device_build/device-hcomm.tar.gz"
            WORKING_DIRECTORY "${HCOMM_DEVICE_EXTRACT_DIR}"
            RESULT_VARIABLE _device_tar_rc
        )
        if(_device_tar_rc EQUAL 0)
            install(DIRECTORY "${HCOMM_DEVICE_EXTRACT_DIR}/" DESTINATION . COMPONENT hcomm)
        else()
            message(WARNING "Extract device-hcomm.tar.gz failed: ${_device_tar_rc}")
        endif()
    endif()

    set(HCCL_HEAD
        include/hccl/hccl_comm.h
        include/hccl/hccl_types.h
        src/legacy/ascend910/pub_inc/hccn_rping.h
        include/hccl/hccl_rank_graph.h
        include/hccl/hccl_ccu_res.h
        include/hccl/hccl_res.h
        include/hccl/hccl_sym_win.h
        include/hccl/hccl_launch.h
    )

    set(HCOMM_HEAD
        include/hcomm_primitives.h
    )

    install(FILES
        ${HCCL_HEAD}
        DESTINATION ${INSTALL_INCLUDE_DIR}/hccl/ ${INSTALL_OPTIONAL}
        COMPONENT hcomm
    )
    if(NOT BUILD_OPEN_PROJECT)
        install(FILES 
            ${HCOMM_HEAD} 
            DESTINATION ${INSTALL_INCLUDE_DIR}/ ${INSTALL_OPTIONAL}
            COMPONENT hcomm 
        )
    endif()
    install(FILES
        include/hcomm_primitives.h
        DESTINATION ${INSTALL_INCLUDE_DIR}/hcomm/ ${INSTALL_OPTIONAL}
        COMPONENT hcomm
    )
    install(FILES
        include/hcomm_res.h
        include/hcomm_res_defs.h
        DESTINATION ${INSTALL_INCLUDE_DIR}/hcomm/ ${INSTALL_OPTIONAL}
        COMPONENT hcomm
    )
    if(ENABLE_TRACY AND EXISTS "${HCOMM_DIR}/tools/tracy_src/public")
        install(DIRECTORY
            tools/tracy_src/public/client/
            tools/tracy_src/public/common/
            tools/tracy_src/public/tracy/
            DESTINATION ${INSTALL_INCLUDE_DIR}/hcomm/tracy
            COMPONENT hcomm
            FILES_MATCHING PATTERN "*.hpp"
        )
    endif()

    set(HCCL_PKG_HEAD
        pkg_inc/hccl/base.h
        pkg_inc/hccl/hccl_ex.h
        pkg_inc/hccl/hccl_one_sided_services.h
        pkg_inc/hccl/hccl_res_expt.h
        pkg_inc/hccl/hcom.h
        pkg_inc/hccl/hccl_diag.h
        pkg_inc/hccl/hcomm_diag.h
        pkg_inc/hccl/dtype_common.h
        pkg_inc/hccl/workflow.h
        pkg_inc/hccl/hccl_inner.h
        pkg_inc/hccl/hccl_ctrl_plane.h
    )
    install(FILES
        ${HCCL_PKG_HEAD}
        DESTINATION ${INSTALL_PKG_INCLUDE_DIR}/hccl/ ${INSTALL_OPTIONAL}
        COMPONENT hcomm
    )
    set(HCCL_INC_CCU_HEAD
        include/ccu/ccu_address.hpp
        include/ccu/ccu_array.hpp
        include/ccu/ccu_buffer.hpp
        include/ccu/ccu_control_flow_macro.h
        include/ccu/ccu_event.hpp
        include/ccu/ccu_func.hpp
        include/ccu/ccu_launch.h
        include/ccu/ccu_local_addr.hpp
        include/ccu/ccu_loop.hpp
        include/ccu/ccu_primitives.hpp
        include/ccu/ccu_remote_addr.hpp
        include/ccu/ccu_res.h
        include/ccu/ccu_types.h
        include/ccu/ccu_utils.hpp
        include/ccu/ccu_variable.hpp
    )
    install(FILES
        ${HCCL_INC_CCU_HEAD}
        DESTINATION ${INSTALL_INCLUDE_DIR}/hcomm/ccu/ ${INSTALL_OPTIONAL}
        COMPONENT hcomm
    )

    set(HCCL_PKG_INC_CCU_HEAD
        pkg_inc/hcomm/ccu/ccu_primitives_impl.h
    )
    install(FILES
        ${HCCL_PKG_INC_CCU_HEAD}
        DESTINATION ${INSTALL_PKG_INCLUDE_DIR}/hcomm/ccu/ ${INSTALL_OPTIONAL}
        COMPONENT hcomm
    )

    set(HCOMM_PKG_HEAD
        pkg_inc/hcomm/hcomm_primitives_expt.h
        pkg_inc/hcomm/hcomm_res_entity_defs.h
    )
    install(FILES
        ${HCOMM_PKG_HEAD}
        DESTINATION ${INSTALL_PKG_INCLUDE_DIR}/hcomm/ ${INSTALL_OPTIONAL}
        COMPONENT hcomm
    )

    if(ENABLE_EXPERIMENTAL AND EXISTS "${HCOMM_DIR}/experimental/base_comm/nic_plugin/CMakeLists.txt")
        add_subdirectory(experimental/base_comm/nic_plugin)
    endif()
endif()
