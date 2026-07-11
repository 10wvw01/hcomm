# ------------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# ------------------------------------------------------------------------------------------------------------

message("Build third party library ibv_extend")
set(IBV_EXTEND_NAME "ibv_extend")
set(IBV_EXTEND_BUILD_PATH "${CMAKE_BINARY_DIR}")
set(IBV_EXTEND_SEARCH_PATHS "${HCOMM_DIR}/../driver/driver/src/custom/nda/")
set(IBV_EXTEND_INSTALL_PATHS "${CMAKE_CURRENT_BINARY_DIR}/${IBV_EXTEND_NAME}/build")
set(IBV_EXTEND_SRC_DIRS
    "${IBV_EXTEND_SEARCH_PATHS}/ibv_extend"
)
set(IBV_EXTEND_INCLUDE_DIR "${IBV_EXTEND_BUILD_PATH}/${IBV_EXTEND_NAME}")
file(MAKE_DIRECTORY "${IBV_EXTEND_INCLUDE_DIR}")

if(EXISTS ${IBV_EXTEND_SEARCH_PATHS})
    foreach(SRC_DIR ${IBV_EXTEND_SRC_DIRS})
        if(EXISTS "${SRC_DIR}")
            file(GLOB SRC_DIR_CONTENTS "${SRC_DIR}/*")
            if(NOT SRC_DIR_CONTENTS)
                message(FATAL_ERROR "${SRC_DIR} have no ibv_extend headers")
            endif()

            file(COPY "${SRC_DIR}/" DESTINATION "${IBV_EXTEND_INCLUDE_DIR}")
            message(STATUS "Successfully copied ${SRC_DIR} to ${IBV_EXTEND_INCLUDE_DIR}.")
        else()
            message(FATAL_ERROR "not found ${SRC_DIR}")
        endif()
    endforeach()
    message(STATUS "built ibv_extend headers.")
else()
    set(IBV_EXTEND_INCLUDE_DIR ${HCOMM_DIR}/src/base_comm/resources/hccp/external_depends/ibv_extend)
    message(STATUS "IBV_EXTEND_INCLUDE_DIR IS ${IBV_EXTEND_INCLUDE_DIR}")
endif()