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
set(ASC_COMM_DEFAULT_AUTH_USER "aoe_public" CACHE STRING "default asc-comm git user when token authentication is enabled")
set(ASC_COMM_DEFAULT_AUTH_PASSWORD "KTZ21WLiB_fZv67g9kzGQiyc")
set(ASC_COMM_GIT_USER_FROM_TOKEN "")
set(ASC_COMM_GIT_USER "${ASC_COMM_DEFAULT_AUTH_USER}" CACHE STRING "asc-comm git user for https authentication" FORCE)
if(DEFINED ENV{ASC_COMM_GIT_TOKEN} AND NOT "$ENV{ASC_COMM_GIT_TOKEN}" STREQUAL "")
    set(ASC_COMM_GIT_PASSWORD "$ENV{ASC_COMM_GIT_TOKEN}")
elseif(DEFINED ENV{ASC_COMM_GIT_PASSWORD} AND NOT "$ENV{ASC_COMM_GIT_PASSWORD}" STREQUAL "")
    set(ASC_COMM_GIT_PASSWORD "$ENV{ASC_COMM_GIT_PASSWORD}")
elseif(DEFINED ASC_COMM_GIT_TOKEN AND NOT "${ASC_COMM_GIT_TOKEN}" STREQUAL "")
    set(ASC_COMM_GIT_PASSWORD "${ASC_COMM_GIT_TOKEN}")
elseif(DEFINED ASC_COMM_GIT_PASSWORD AND NOT "${ASC_COMM_GIT_PASSWORD}" STREQUAL "")
    set(ASC_COMM_GIT_PASSWORD "${ASC_COMM_GIT_PASSWORD}")
elseif(NOT "${ASC_COMM_DEFAULT_AUTH_PASSWORD}" STREQUAL "")
    set(ASC_COMM_GIT_PASSWORD "${ASC_COMM_DEFAULT_AUTH_PASSWORD}")
elseif(DEFINED ENV{GITCODE_TOKEN} AND NOT "$ENV{GITCODE_TOKEN}" STREQUAL "")
    set(ASC_COMM_GIT_PASSWORD "$ENV{GITCODE_TOKEN}")
elseif(DEFINED ENV{GITCODE_PASSWORD} AND NOT "$ENV{GITCODE_PASSWORD}" STREQUAL "")
    set(ASC_COMM_GIT_PASSWORD "$ENV{GITCODE_PASSWORD}")
elseif(DEFINED ENV{GIT_PASSWORD} AND NOT "$ENV{GIT_PASSWORD}" STREQUAL "")
    set(ASC_COMM_GIT_PASSWORD "$ENV{GIT_PASSWORD}")
elseif(DEFINED ENV{git_token} AND NOT "$ENV{git_token}" STREQUAL "")
    set(ASC_COMM_GIT_PASSWORD "$ENV{git_token}")
    if(DEFINED ENV{gitcode_name} AND NOT "$ENV{gitcode_name}" STREQUAL "")
        set(ASC_COMM_GIT_USER_FROM_TOKEN "$ENV{gitcode_name}")
    endif()
elseif(DEFINED ENV{access_token} AND NOT "$ENV{access_token}" STREQUAL "")
    set(ASC_COMM_GIT_PASSWORD "$ENV{access_token}")
    if(DEFINED ENV{user_name} AND NOT "$ENV{user_name}" STREQUAL "")
        set(ASC_COMM_GIT_USER_FROM_TOKEN "$ENV{user_name}")
    endif()
endif()
unset(ASC_COMM_GIT_TOKEN CACHE)
unset(ASC_COMM_GIT_PASSWORD CACHE)
if(DEFINED ASC_COMM_GIT_PASSWORD AND NOT "${ASC_COMM_GIT_PASSWORD}" STREQUAL ""
        AND "${ASC_COMM_GIT_USER}" STREQUAL "")
    if(NOT "${ASC_COMM_GIT_USER_FROM_TOKEN}" STREQUAL "")
        set(ASC_COMM_GIT_USER "${ASC_COMM_GIT_USER_FROM_TOKEN}")
    else()
        set(ASC_COMM_GIT_USER "${ASC_COMM_DEFAULT_AUTH_USER}")
    endif()
endif()
if(NOT "${ASC_COMM_GIT_USER}" STREQUAL "")
    set(ASC_COMM_GIT_USER "${ASC_COMM_GIT_USER}" CACHE STRING "asc-comm git user for https authentication" FORCE)
endif()
set(ASC_COMM_DEFAULT_GIT_URL "https://gitcode.com/cann/asc-comm.git")
if(DEFINED ASC_COMM_GIT_PASSWORD AND NOT "${ASC_COMM_GIT_PASSWORD}" STREQUAL ""
        AND NOT "${ASC_COMM_GIT_USER}" STREQUAL "")
    set(ASC_COMM_DEFAULT_GIT_URL "https://${ASC_COMM_GIT_USER}@gitcode.com/cann/asc-comm.git")
endif()
if(NOT DEFINED ASC_COMM_GIT_URL
        OR ASC_COMM_GIT_URL STREQUAL "https://gitcode.com/cann/asc-comm.git"
        OR ASC_COMM_GIT_URL MATCHES "^https://[^/@]+@gitcode\\.com/cann/asc-comm\\.git$")
    set(ASC_COMM_GIT_URL "${ASC_COMM_DEFAULT_GIT_URL}" CACHE STRING "asc-comm git url" FORCE)
else()
    set(ASC_COMM_GIT_URL "${ASC_COMM_GIT_URL}" CACHE STRING "asc-comm git url")
endif()
if(DEFINED ASC_COMM_GIT_PASSWORD AND NOT "${ASC_COMM_GIT_PASSWORD}" STREQUAL ""
        AND NOT "${ASC_COMM_GIT_USER}" STREQUAL "")
    set(ASC_COMM_GIT_ASKPASS "${CMAKE_BINARY_DIR}/asc_comm_git_askpass.sh")
    file(WRITE "${ASC_COMM_GIT_ASKPASS}"
"#!/bin/sh
case \"$1\" in
    *Username*) printf '%s\\n' \"$ASC_COMM_GIT_USER\" ;;
    *) printf '%s\\n' \"$ASC_COMM_GIT_PASSWORD\" ;;
esac
")
    file(CHMOD "${ASC_COMM_GIT_ASKPASS}"
        PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
    )
    set(ENV{GIT_ASKPASS} "${ASC_COMM_GIT_ASKPASS}")
    set(ENV{ASC_COMM_GIT_USER} "${ASC_COMM_GIT_USER}")
    set(ENV{ASC_COMM_GIT_PASSWORD} "${ASC_COMM_GIT_PASSWORD}")
endif()
set(ENV{GIT_TERMINAL_PROMPT} "0")
include(ExternalProject)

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

set(ASC_COMM_SOURCE_PATH "")
set(ASC_COMM_USE_LOCAL_SOURCE FALSE)
set(ASC_COMM_SOURCE_CANDIDATES
    "${PROJECT_SOURCE_DIR}/../asc/asc-comm"
    "${PROJECT_SOURCE_DIR}/../../asc/asc-comm"
    "${PROJECT_SOURCE_DIR}/../../asc-comm"
    "${PROJECT_SOURCE_DIR}/../asc-comm"
)
if(CANN_3RD_LIB_PATH)
    list(APPEND ASC_COMM_SOURCE_CANDIDATES "${CANN_3RD_LIB_PATH}/asc-comm")
endif()

foreach(source_candidate IN LISTS ASC_COMM_SOURCE_CANDIDATES)
    if(IS_DIRECTORY "${source_candidate}/src/aicore/mc2")
        get_filename_component(ASC_COMM_SOURCE_PATH "${source_candidate}" REALPATH)
        set(ASC_COMM_USE_LOCAL_SOURCE TRUE)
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
    set(ASC_COMM_USE_LOCAL_SOURCE FALSE)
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

if(ASC_COMM_USE_LOCAL_SOURCE AND CANN_3RD_LIB_PATH AND IS_DIRECTORY "${CANN_3RD_LIB_PATH}")
    get_filename_component(ASC_COMM_MC2_3RD_LIB_PATH "${CANN_3RD_LIB_PATH}" REALPATH)
    message(STATUS
        "[ThirdPartyLib][asc-comm] Use existing CANN_3RD_LIB_PATH for local mc2 source: "
        "${ASC_COMM_MC2_3RD_LIB_PATH}")
else()
    set(ASC_COMM_MC2_3RD_LIB_PATH "${CMAKE_BINARY_DIR}/asc-comm-mc2-third-party")
    file(MAKE_DIRECTORY "${ASC_COMM_MC2_3RD_LIB_PATH}" "${ASC_COMM_MC2_3RD_LIB_PATH}/lib_cache")
endif()

set(ASC_COMM_MC2_CANN_CMAKE_SOURCE_DIR "")
if(EXISTS "${CMAKE_BINARY_DIR}/_deps/cann-cmake-src/function/prepare.cmake")
    set(ASC_COMM_MC2_CANN_CMAKE_SOURCE_DIR "${CMAKE_BINARY_DIR}/_deps/cann-cmake-src")
endif()

set(ASC_COMM_MC2_ASCEND_INSTALL_PATH "${ASCEND_INSTALL_PATH}")
if(NOT ASC_COMM_MC2_ASCEND_INSTALL_PATH)
    set(ASC_COMM_MC2_ASCEND_INSTALL_PATH "${ASCEND_CANN_PACKAGE_PATH}")
endif()

set(ASC_COMM_MC2_COMMON_CMAKE_ARGS)
foreach(arg_name
        ASCEND_CANN_PACKAGE_PATH
        CMAKE_C_COMPILER_LAUNCHER
        CMAKE_CXX_COMPILER_LAUNCHER
        CMAKE_MAKE_PROGRAM
        CMAKE_PREFIX_PATH)
    if(DEFINED ${arg_name} AND NOT "${${arg_name}}" STREQUAL "")
        list(APPEND ASC_COMM_MC2_COMMON_CMAKE_ARGS "-D${arg_name}=${${arg_name}}")
    endif()
endforeach()
if(ASC_COMM_MC2_ASCEND_INSTALL_PATH AND NOT DEFINED CMAKE_PREFIX_PATH)
    list(APPEND ASC_COMM_MC2_COMMON_CMAKE_ARGS
        -DCMAKE_PREFIX_PATH=${ASC_COMM_MC2_ASCEND_INSTALL_PATH}
    )
endif()
if(ASC_COMM_MC2_ASCEND_INSTALL_PATH)
    list(APPEND ASC_COMM_MC2_COMMON_CMAKE_ARGS
        -DASCEND_INSTALL_PATH=${ASC_COMM_MC2_ASCEND_INSTALL_PATH}
    )
endif()
if(CMAKE_BUILD_TYPE)
    list(APPEND ASC_COMM_MC2_COMMON_CMAKE_ARGS -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE})
endif()
if(CUSTOM_ASCEND_CANN_PACKAGE_PATH)
    list(APPEND ASC_COMM_MC2_COMMON_CMAKE_ARGS
        -DCUSTOM_ASCEND_CANN_PACKAGE_PATH=${CUSTOM_ASCEND_CANN_PACKAGE_PATH}
    )
endif()
if(ASC_COMM_MC2_CANN_CMAKE_SOURCE_DIR
        AND NOT EXISTS "${ASC_COMM_MC2_3RD_LIB_PATH}/cann-cmake/function/prepare.cmake")
    list(APPEND ASC_COMM_MC2_COMMON_CMAKE_ARGS
        -DFETCHCONTENT_SOURCE_DIR_CANN-CMAKE=${ASC_COMM_MC2_CANN_CMAKE_SOURCE_DIR}
    )
endif()

set(ASC_COMM_MC2_HOST_CMAKE_ARGS ${ASC_COMM_MC2_COMMON_CMAKE_ARGS})
foreach(arg_name
        CMAKE_C_COMPILER
        CMAKE_CXX_COMPILER
        CMAKE_SYSTEM_NAME
        CMAKE_SYSTEM_PROCESSOR
        CMAKE_TOOLCHAIN_FILE)
    if(DEFINED ${arg_name} AND NOT "${${arg_name}}" STREQUAL "")
        list(APPEND ASC_COMM_MC2_HOST_CMAKE_ARGS "-D${arg_name}=${${arg_name}}")
    endif()
endforeach()

set(ASC_COMM_MC2_TOOLCHAIN_DIR "${ASC_COMM_MC2_ASCEND_INSTALL_PATH}/toolkit/toolchain/hcc")
if(DEFINED TOOLCHAIN_DIR AND NOT "${TOOLCHAIN_DIR}" STREQUAL "")
    set(ASC_COMM_MC2_TOOLCHAIN_DIR "${TOOLCHAIN_DIR}")
elseif(DEFINED ENV{TOOLCHAIN_DIR} AND NOT "$ENV{TOOLCHAIN_DIR}" STREQUAL "")
    set(ASC_COMM_MC2_TOOLCHAIN_DIR "$ENV{TOOLCHAIN_DIR}")
endif()
set(ASC_COMM_MC2_HCC_C_COMPILER "${ASC_COMM_MC2_TOOLCHAIN_DIR}/bin/aarch64-target-linux-gnu-gcc")
set(ASC_COMM_MC2_HCC_CXX_COMPILER "${ASC_COMM_MC2_TOOLCHAIN_DIR}/bin/aarch64-target-linux-gnu-g++")
set(ASC_COMM_MC2_HCC_AR "${ASC_COMM_MC2_TOOLCHAIN_DIR}/bin/aarch64-target-linux-gnu-ar")
set(ASC_COMM_MC2_DEVICE_TOOLCHAIN_FILE "${CMAKE_BINARY_DIR}/asc_comm_mc2_aarch64_hcc_toolchain.cmake")
file(WRITE "${ASC_COMM_MC2_DEVICE_TOOLCHAIN_FILE}"
"set(TOOLCHAIN_DIR \"${ASC_COMM_MC2_TOOLCHAIN_DIR}\" CACHE PATH \"hcc toolchain directory\" FORCE)
include(\"${PROJECT_SOURCE_DIR}/cmake/aarch64-hcc-toolchain.cmake\")
")
set(ASC_COMM_MC2_DEVICE_CMAKE_ARGS
    ${ASC_COMM_MC2_COMMON_CMAKE_ARGS}
    -DTOOLCHAIN_DIR=${ASC_COMM_MC2_TOOLCHAIN_DIR}
    -DCMAKE_TOOLCHAIN_FILE=${ASC_COMM_MC2_DEVICE_TOOLCHAIN_FILE}
    -DCMAKE_C_COMPILER=${ASC_COMM_MC2_HCC_C_COMPILER}
    -DCMAKE_CXX_COMPILER=${ASC_COMM_MC2_HCC_CXX_COMPILER}
    -DCMAKE_C_AR=${ASC_COMM_MC2_HCC_AR}
    -DCMAKE_SYSTEM_NAME=Linux
    -DCMAKE_SYSTEM_PROCESSOR=aarch64
)

ExternalProject_Add(asc_comm_mc2_host_external
    SOURCE_DIR ${ASC_COMM_SOURCE_PATH}/src/aicore/mc2
    BINARY_DIR ${ASC_COMM_MC2_HOST_BUILD_DIR}
    DOWNLOAD_COMMAND ""
    UPDATE_COMMAND ""
    CMAKE_ARGS
        ${ASC_COMM_MC2_HOST_CMAKE_ARGS}
        -DCANN_3RD_LIB_PATH=${ASC_COMM_MC2_3RD_LIB_PATH}
        -DCMAKE_INSTALL_PREFIX=${ASC_COMM_MC2_HOST_INSTALL_DIR}
        -DBUILD_OPEN_PROJECT=ON
        -DENABLE_BUILD_DEVICE=OFF
        -DENABLE_TEST=OFF
        -DDEVICE_MODE=FALSE
        -DKERNEL_MODE=OFF
        -DPRODUCT_SIDE=host
    BUILD_ALWAYS TRUE
)
add_custom_target(asc_comm_mc2_client ALL
    DEPENDS asc_comm_mc2_host_external
)

ExternalProject_Add(asc_comm_mc2_device_external
    SOURCE_DIR ${ASC_COMM_SOURCE_PATH}/src/aicore/mc2
    BINARY_DIR ${ASC_COMM_MC2_DEVICE_BUILD_DIR}
    DOWNLOAD_COMMAND ""
    UPDATE_COMMAND ""
    CMAKE_ARGS
        ${ASC_COMM_MC2_DEVICE_CMAKE_ARGS}
        -DCANN_3RD_LIB_PATH=${ASC_COMM_MC2_3RD_LIB_PATH}
        -DCMAKE_INSTALL_PREFIX=${ASC_COMM_MC2_DEVICE_INSTALL_DIR}
        -DBUILD_OPEN_PROJECT=ON
        -DENABLE_BUILD_DEVICE=ON
        -DENABLE_TEST=OFF
        -DDEVICE_MODE=TRUE
        -DKERNEL_MODE=TRUE
        -DPRODUCT_SIDE=device
    BUILD_ALWAYS TRUE
)
add_custom_target(asc_comm_mc2_server ALL
    DEPENDS asc_comm_mc2_device_external
)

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
