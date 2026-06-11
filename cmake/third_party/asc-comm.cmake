# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

set(ASC_COMM_TAG_ID master CACHE STRING "asc-comm git ref for mc2 components")
set(ASC_COMM_DEFAULT_AUTH_USER "aoe_public")
set(ASC_COMM_DEFAULT_AUTH_PASSWORD "KTZ21WLiB_fZv67g9kzGQiyc")
set(ASC_COMM_GIT_URL
    "https://${ASC_COMM_DEFAULT_AUTH_USER}:${ASC_COMM_DEFAULT_AUTH_PASSWORD}@gitcode.com/pengcheng1024/asc-comm-pkg.git")
set(ASC_COMM_COPY_FILE_SCRIPT ${CMAKE_CURRENT_LIST_DIR}/copy_file.cmake)

foreach(pkg
        acl_rt
        error_manager
        mmpa
        runtime
        securec
        unified_dlog)
    if(NOT TARGET ${pkg})
        find_cann_package(${pkg} MODULE REQUIRED)
    endif()
endforeach()

if(NOT TARGET json)
    add_cann_third_party(json)
endif()


message(STATUS "[ThirdPartyLib][asc-comm-cmake] pcpcpc project source dir: ${PROJECT_SOURCE_DIR}")
set(ASC_COMM_SOURCE_PATH "")
set(ASC_COMM_SOURCE_CANDIDATES
    "${PROJECT_SOURCE_DIR}/../asc/asc-comm"
    "${PROJECT_SOURCE_DIR}/../../asc/asc-comm"
    "${PROJECT_SOURCE_DIR}/../../asc-comm"
    "${PROJECT_SOURCE_DIR}/../asc-comm"
    "${PROJECT_SOURCE_DIR}/../../../asc-comm"
    "${PROJECT_SOURCE_DIR}/../../../asc/asc-comm"
)

message(STATUS "[pcpcpcpccpcpcp][asc-comm-cmake] project source dir: ${CMAKE_CURRENT_SOURCE_DIR}")

if(CANN_3RD_LIB_PATH)
    list(APPEND ASC_COMM_SOURCE_CANDIDATES "${CANN_3RD_LIB_PATH}/asc-comm")
endif()

message(STATUS "[ThirdPartyLib][asc-comm] canidates asc comm source dir: ${ASC_COMM_SOURCE_CANDIDATES}")

foreach(source_candidate IN LISTS ASC_COMM_SOURCE_CANDIDATES)
    if(IS_DIRECTORY "${source_candidate}/src/aicore/mc2")
        get_filename_component(ASC_COMM_SOURCE_PATH "${source_candidate}" REALPATH)
        message(STATUS "[ThirdPartyLib][asc-comm] Find source dir: ${ASC_COMM_SOURCE_PATH}")
        break()
    endif()
endforeach()

if(NOT ASC_COMM_SOURCE_PATH)
    include(FetchContent)
    FetchContent_Declare(
        asc-comm
        GIT_REPOSITORY ${ASC_COMM_GIT_URL}
        GIT_TAG ${ASC_COMM_TAG_ID}
        GIT_PROGRESS TRUE
        SOURCE_DIR ${CANN_3RD_LIB_PATH}/asc-comm
    )
    FetchContent_Populate(asc-comm)
    set(ASC_COMM_SOURCE_PATH ${CANN_3RD_LIB_PATH}/asc-comm)
endif()

set(ASC_COMM_MC2_HOST_BUILD_DIR ${CMAKE_BINARY_DIR}/asc-comm-mc2-host-build)
set(ASC_COMM_MC2_HOST_INSTALL_DIR ${CMAKE_BINARY_DIR}/asc-comm-mc2-host-install)
set(ASC_COMM_MC2_DEVICE_BUILD_DIR ${CMAKE_BINARY_DIR}/asc-comm-mc2-device-build)
set(ASC_COMM_MC2_DEVICE_INSTALL_DIR ${CMAKE_BINARY_DIR}/asc-comm-mc2-device-install)
set(ASC_COMM_MC2_CLIENT_FILE
    ${ASC_COMM_MC2_HOST_INSTALL_DIR}/${CMAKE_SYSTEM_PROCESSOR}-linux/lib64/libmc2_client.so)
set(ASC_COMM_MC2_COMPAT_FILE
    ${ASC_COMM_MC2_HOST_INSTALL_DIR}/${CMAKE_SYSTEM_PROCESSOR}-linux/lib64/libmc2_compat.so)
set(ASC_COMM_MC2_SERVER_JSON_FILE
    ${ASC_COMM_MC2_HOST_INSTALL_DIR}/opp/built-in/op_impl/aicpu/config/libmc2_server.json)
set(ASC_COMM_MC2_SERVER_TAR_FILE
    ${ASC_COMM_MC2_DEVICE_INSTALL_DIR}/opp/built-in/op_impl/aicpu/kernel/mc2_server.tar.gz)
set(ASC_COMM_MC2_VARS
    DEVICE_MODE
    KERNEL_MODE
    PRODUCT_SIDE
    BUILD_OPEN_PROJECT
    ENABLE_BUILD_DEVICE
    ENABLE_TEST
    ASCENDC_DIR
    ASCCOMM_CANN_INCLUDE_DIRS
    HCCL_CC_DIR
    HCCL_CC_INCLUDE_DIR
    HCCL_PUBLIC_INCLUDE_DIR
    HCCL_LOCAL_HEADER_DIRS
)

foreach(var IN LISTS ASC_COMM_MC2_VARS)
    if(DEFINED ${var})
        set(ASC_COMM_SAVED_${var}_DEFINED TRUE)
        set(ASC_COMM_SAVED_${var} "${${var}}")
    else()
        set(ASC_COMM_SAVED_${var}_DEFINED FALSE)
    endif()
endforeach()

set(BUILD_OPEN_PROJECT ON)
set(ENABLE_BUILD_DEVICE OFF)
set(ENABLE_TEST OFF)
set(DEVICE_MODE FALSE)
set(KERNEL_MODE OFF)
set(PRODUCT_SIDE host)
add_subdirectory(
    ${ASC_COMM_SOURCE_PATH}/src/aicore/mc2
    ${ASC_COMM_MC2_HOST_BUILD_DIR}
)

add_custom_command(
    OUTPUT
        ${ASC_COMM_MC2_CLIENT_FILE}
        ${ASC_COMM_MC2_COMPAT_FILE}
        ${ASC_COMM_MC2_SERVER_JSON_FILE}
    COMMAND ${CMAKE_COMMAND}
        -DMC2_CLIENT_INPUT=$<TARGET_FILE:mc2_client>
        -DMC2_CLIENT_OUTPUT=${ASC_COMM_MC2_CLIENT_FILE}
        -DMC2_COMPAT_INPUT=$<TARGET_FILE:mc2_compat>
        -DMC2_COMPAT_OUTPUT=${ASC_COMM_MC2_COMPAT_FILE}
        -DMC2_SERVER_JSON_INPUT=${ASC_COMM_MC2_HOST_BUILD_DIR}/src/libmc2_server.json
        -DMC2_SERVER_JSON_OUTPUT=${ASC_COMM_MC2_SERVER_JSON_FILE}
        -P ${ASC_COMM_COPY_FILE_SCRIPT}
    DEPENDS mc2_client mc2_compat aicpu_kernel_json
    VERBATIM
)
add_custom_target(asc_comm_mc2_client ALL
    DEPENDS
        ${ASC_COMM_MC2_CLIENT_FILE}
        ${ASC_COMM_MC2_COMPAT_FILE}
        ${ASC_COMM_MC2_SERVER_JSON_FILE}
)

set(DEVICE_MODE TRUE)
set(KERNEL_MODE TRUE)
set(PRODUCT_SIDE device)
add_subdirectory(
    ${ASC_COMM_SOURCE_PATH}/src/aicore/mc2
    ${ASC_COMM_MC2_DEVICE_BUILD_DIR}
)

if(NOT TARGET asc_comm_device_headers)
    add_library(asc_comm_device_headers INTERFACE)
    target_include_directories(asc_comm_device_headers INTERFACE
        ${ASC_COMM_SOURCE_PATH}/include/aicore/mc2/internal
        ${ASC_COMM_SOURCE_PATH}/include/aicore/mc2
    )
endif()


add_custom_command(
    OUTPUT ${ASC_COMM_MC2_SERVER_TAR_FILE}
    COMMAND ${CMAKE_COMMAND}
        -DMC2_SERVER_TAR_INPUT=${CMAKE_BINARY_DIR}/mc2_server.tar.gz
        -DMC2_SERVER_TAR_OUTPUT=${ASC_COMM_MC2_SERVER_TAR_FILE}
        -P ${ASC_COMM_COPY_FILE_SCRIPT}
    DEPENDS generate_device_aicpu_package
    VERBATIM
)
add_custom_target(asc_comm_mc2_server ALL
    DEPENDS ${ASC_COMM_MC2_SERVER_TAR_FILE}
)

foreach(var IN LISTS ASC_COMM_MC2_VARS)
    if(ASC_COMM_SAVED_${var}_DEFINED)
        set(${var} "${ASC_COMM_SAVED_${var}}")
    else()
        unset(${var})
    endif()
endforeach()

install(FILES ${ASC_COMM_MC2_CLIENT_FILE}
    DESTINATION ${INSTALL_LIBRARY_DIR}
    COMPONENT hcomm
)

install(FILES ${ASC_COMM_MC2_COMPAT_FILE}
    DESTINATION ${INSTALL_LIBRARY_DIR}
    COMPONENT hcomm
)

install(FILES ${ASC_COMM_MC2_SERVER_TAR_FILE}
    DESTINATION opp/built-in/op_impl/aicpu/kernel
    COMPONENT hcomm
)

install(FILES ${ASC_COMM_MC2_SERVER_JSON_FILE}
    DESTINATION opp/built-in/op_impl/aicpu/config
    COMPONENT hcomm
)
