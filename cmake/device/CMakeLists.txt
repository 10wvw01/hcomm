# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2025 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

cmake_minimum_required(VERSION 3.14)

set(PRODUCT_SIDE "device")
set(HCOMM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../" CACHE PATH "Project top directory")
include(${HCOMM_DIR}/cmake/fetch_cann_cmake.cmake)
project(hcomm_device)
option(ENABLE_HCOMM_AICPU_DATA_PLANE "Build legacy AICPU data-plane targets in hcomm." OFF)
option(ENABLE_ASC_COMM_AICPU_DATA_PLANE "Build A5 AICPU data-plane from asc-comm source tree." ON)
set(ASC_COMM_SOURCE_DIR "${HCOMM_DIR}/third_party/asc-comm" CACHE PATH "asc-comm source tree path")

# 初始化 CANN 项目配置
init_cann_project(PREPEND_MODULE_PATH)

message(STATUS "BUILD_OPEN_PROJECT=${BUILD_OPEN_PROJECT}")
message(STATUS "ASCEND_INSTALL_PATH=${ASCEND_INSTALL_PATH}")
message(STATUS "ASCEND_CANN_PACKAGE_PATH=${ASCEND_CANN_PACKAGE_PATH}")
message(STATUS "CANN_3RD_LIB_PATH=${CANN_3RD_LIB_PATH}")
message(STATUS "ENABLE_HCOMM_AICPU_DATA_PLANE=${ENABLE_HCOMM_AICPU_DATA_PLANE}")
message(STATUS "ENABLE_ASC_COMM_AICPU_DATA_PLANE=${ENABLE_ASC_COMM_AICPU_DATA_PLANE}")
message(STATUS "ASC_COMM_SOURCE_DIR=${ASC_COMM_SOURCE_DIR}")

if(ENABLE_HCOMM_AICPU_DATA_PLANE AND ENABLE_ASC_COMM_AICPU_DATA_PLANE)
    message(FATAL_ERROR "ENABLE_HCOMM_AICPU_DATA_PLANE and ENABLE_ASC_COMM_AICPU_DATA_PLANE cannot both be ON")
endif()

if(NOT TOOLCHAIN_DIR)
    if(DEFINED ENV{TOOLCHAIN_DIR})
        set(TOOLCHAIN_DIR "$ENV{TOOLCHAIN_DIR}")
    else()
        set(TOOLCHAIN_ROOT "${ASCEND_CANN_PACKAGE_PATH}")
        get_filename_component(TOOLCHAIN_ROOT_NAME "${TOOLCHAIN_ROOT}" NAME)
        if(TOOLCHAIN_ROOT_NAME MATCHES "^(aarch64|arm64|x86_64)-linux$")
            get_filename_component(TOOLCHAIN_ROOT "${TOOLCHAIN_ROOT}" DIRECTORY)
        endif()
        set(TOOLCHAIN_DIR "${TOOLCHAIN_ROOT}/toolkit/toolchain/hcc")
    endif()
endif()
message(STATUS "TOOLCHAIN_DIR=${TOOLCHAIN_DIR}")

# cmake 配置
include(${HCOMM_DIR}/cmake/config.cmake)
include(${HCOMM_DIR}/cmake/func.cmake)
include(${HCOMM_DIR}/version.cmake)

# 查找依赖包
find_cann_package(acl_rt MODULE REQUIRED)
find_cann_package(aicpu_sharder MODULE REQUIRED)
find_cann_package(asc_devkit MODULE REQUIRED)
find_cann_package(ascend_hal MODULE REQUIRED)
find_cann_package(atrace MODULE REQUIRED)
find_cann_package(error_manager MODULE REQUIRED)
find_cann_package(metadef MODULE REQUIRED)
find_cann_package(mmpa MODULE REQUIRED)
find_cann_package(msprof MODULE REQUIRED)
find_cann_package(runtime MODULE REQUIRED)
find_cann_package(securec MODULE REQUIRED)
find_cann_package(unified_dlog MODULE REQUIRED)

# third_party
include(${HCOMM_DIR}/cmake/hcomm_utils.cmake)
include(${HCOMM_DIR}/cmake/third_party/ubengine.cmake)
add_cann_third_party(json)
add_cann_third_party(openssl)
add_cann_third_party(rdma-core)

# 添加子目录
add_cann_subdirectories_relative(${HCOMM_DIR}
    ${HCOMM_DIR}/src
)

# 打包并签名：cann-hcomm-compat.tar.gz
cann_pack_targets_and_files(
    OUTPUT_TARGET "pack_cann_hcomm_compat"
    OUTPUT "cann-hcomm-compat.tar.gz"
    TARGETS rs_device ra_adp net_co hccp_service.bin tls_adp ascend_kms
    MANIFEST "hccp_compat_bin_hash.cfg"
    SIZE_LIMIT 3968 # 文件大小限制为 3968 KB（即当前发布包 3779 KB 的 105%），超出则会报错
    GEN_INI         # 生成版本号文件
)
sign_file(
    OUTPUT_TARGET sign_cann_hcomm_compat
    INPUT "cann-hcomm-compat.tar.gz"
    CONFIG "${HCOMM_DIR}/scripts/sign/hcomm_check_cfg.xml"
    RESULT_VAR "cann_hcomm_compat_signed_file"
    DEPENDS pack_cann_hcomm_compat
)

# 打包并签名：cann-hccd-compat.tar.gz
cann_pack_targets_and_files(
    OUTPUT_TARGET "pack_cann_hccd_compat"
    OUTPUT "cann-hccd-compat.tar.gz"
    TARGETS rs ra ra_hdc ra_peer hccd tls_adp ascend_kms
    MANIFEST "bin_hash.cfg"
    TAR_ROOT_DIR "lib64"
)
sign_file(
    OUTPUT_TARGET sign_cann_hccd_compat
    INPUT "cann-hccd-compat.tar.gz"
    CONFIG "${HCOMM_DIR}/scripts/sign/hcomm_check_cfg.xml"
    RESULT_VAR "cann_hccd_compat_signed_file"
    DEPENDS pack_cann_hccd_compat sign_cann_hcomm_compat
)

if(ENABLE_HCOMM_AICPU_DATA_PLANE)
    # 打包并签名：aicpu_hcomm.tar.gz
    pack_targets_and_files(
        OUTPUT_TARGET "pack_aicpu_hcomm"
        OUTPUT "aicpu_hcomm.tar.gz"
        TARGETS ccl_kernel ccl_kernel_plf
        MANIFEST "bin_hash.cfg"
        TAR_ROOT_DIR "aicpu_kernels_device"
    )
    sign_file(
        OUTPUT_TARGET sign_aicpu_hcomm
        INPUT "aicpu_hcomm.tar.gz"
        CONFIG "${HCOMM_DIR}/scripts/sign/hcomm_check_cfg.xml"
        RESULT_VAR "aicpu_hcomm_signed_file"
        DEPENDS pack_aicpu_hcomm sign_cann_hccd_compat
    )
endif()

if(ENABLE_ASC_COMM_AICPU_DATA_PLANE)
    if(NOT EXISTS "${ASC_COMM_SOURCE_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "asc-comm source tree is missing: ${ASC_COMM_SOURCE_DIR}")
    endif()

    include(ExternalProject)
    set(ASC_COMM_AICPU_BUILD_DIR "${CMAKE_CURRENT_BINARY_DIR}/asc_comm_aicpu_build")
    set(ASC_COMM_AICPU_SO "${ASC_COMM_AICPU_BUILD_DIR}/libccl_kernel.so")
    set(ASC_COMM_AICPU_JSON "${ASC_COMM_AICPU_BUILD_DIR}/ccl_kernel.json")

    ExternalProject_Add(asc_comm_aicpu_data_plane
        SOURCE_DIR "${ASC_COMM_SOURCE_DIR}"
        BINARY_DIR "${ASC_COMM_AICPU_BUILD_DIR}"
        CMAKE_ARGS
            -DTOOLCHAIN_DIR=${TOOLCHAIN_DIR}
            -DCMAKE_TOOLCHAIN_FILE=${ASC_COMM_SOURCE_DIR}/cmake/aarch64-hcc-toolchain.cmake
            -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
            -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
            -DCMAKE_C_COMPILER_LAUNCHER=${CMAKE_C_COMPILER_LAUNCHER}
            -DCMAKE_CXX_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER}
            -DCMAKE_C_AR=${CMAKE_C_AR}
            -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
            -DCMAKE_INSTALL_PREFIX=${CMAKE_CURRENT_BINARY_DIR}/asc_comm_aicpu_install
            -DASCEND_CANN_PACKAGE_PATH=${ASCEND_CANN_PACKAGE_PATH}
            -DASCEND_INSTALL_PATH=${ASCEND_INSTALL_PATH}
            -DCANN_3RD_LIB_PATH=${CANN_3RD_LIB_PATH}
            -DBUILD_OPEN_PROJECT=${BUILD_OPEN_PROJECT}
            -DENABLE_AICPU_DATA_PLANE=ON
            -DPRODUCT_SIDE=device
            -D_CANN_ACL_RT_INCLUDE_DIR=${_CANN_ACL_RT_INCLUDE_DIR}
            -D_CANN_acl_rt_SHARED_LIBRARY=${_CANN_acl_rt_SHARED_LIBRARY}

        INSTALL_COMMAND ""
        BUILD_BYPRODUCTS "${ASC_COMM_AICPU_SO}" "${ASC_COMM_AICPU_JSON}"
        BUILD_ALWAYS TRUE
    )

    pack_targets_and_files(
        OUTPUT_TARGET "pack_asc_comm_aicpu_hcomm"
        OUTPUT "aicpu_hcomm.tar.gz"
        FILES "${ASC_COMM_AICPU_SO}"
        MANIFEST "bin_hash.cfg"
        TAR_ROOT_DIR "aicpu_kernels_device"
        DEPENDS asc_comm_aicpu_data_plane
    )
    sign_file(
        OUTPUT_TARGET sign_asc_comm_aicpu_hcomm
        INPUT "aicpu_hcomm.tar.gz"
        CONFIG "${HCOMM_DIR}/scripts/sign/hcomm_check_cfg.xml"
        RESULT_VAR "asc_comm_aicpu_hcomm_signed_file"
        DEPENDS pack_asc_comm_aicpu_hcomm sign_cann_hccd_compat
    )
endif()

# 安装 cann-hcomm-compat.tar.gz
install(FILES ${cann_hcomm_compat_signed_file}
    DESTINATION ${INSTALL_DEVICE_TAR_DIR} ${INSTALL_OPTIONAL}
    COMPONENT hcomm
    PERMISSIONS OWNER_READ GROUP_READ
)
# 安装 cann-hcomm-compat.ini
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/cann-hcomm-compat.ini
    DESTINATION ${INSTALL_DEVICE_TAR_DIR} ${INSTALL_OPTIONAL}
    COMPONENT hcomm
)
# 安装 cann-hccd-compat.tar.gz
install(FILES ${cann_hccd_compat_signed_file}
    DESTINATION ${INSTALL_DEVICE_TAR_DIR} ${INSTALL_OPTIONAL}
    COMPONENT hcomm
    PERMISSIONS OWNER_READ GROUP_READ
)
if(ENABLE_HCOMM_AICPU_DATA_PLANE)
    # 安装 aicpu_hcomm.tar.gz
    install(FILES ${aicpu_hcomm_signed_file}
        DESTINATION ${INSTALL_CCL_KERNEL_JSON_DIR}/kernel ${INSTALL_OPTIONAL}
        COMPONENT hcomm
    )
endif()
if(ENABLE_ASC_COMM_AICPU_DATA_PLANE)
    # 安装 asc-comm AICPU 数据面 so 包和 json 描述文件
    install(FILES ${asc_comm_aicpu_hcomm_signed_file}
        DESTINATION ${INSTALL_CCL_KERNEL_JSON_DIR}/kernel ${INSTALL_OPTIONAL}
        COMPONENT hcomm
    )
    install(FILES ${ASC_COMM_AICPU_JSON}
        DESTINATION ${INSTALL_CCL_KERNEL_JSON_DIR}/config ${INSTALL_OPTIONAL}
        COMPONENT hcomm
    )
endif()

# 设置子工程打包
set_cann_subprj_package()
