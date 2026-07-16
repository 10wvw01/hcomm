# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

# ASCCOMM_SOURCE_DIR 应由上层 CMakeLists.txt 提前设置（路径查找 + FetchContent）
if(NOT ASCCOMM_SOURCE_DIR)
    message(STATUS "[asccomm-ccu] asc-comm source not found, skipping CCU data-plane build")
    return()
endif()

message(STATUS "[asccomm-ccu] ASCCOMM_SOURCE_DIR=${ASCCOMM_SOURCE_DIR}")
set(ASCOMM_HCOMM_SOURCE_DIR "${HCOMM_DIR}" CACHE PATH "Original hcomm source tree")

if(NOT TARGET asccomm_ccu_dataplane)
    add_subdirectory(
        ${ASCCOMM_SOURCE_DIR}/src/ccu
        ${CMAKE_BINARY_DIR}/third_party/asccomm-ccu
    )
endif()

install(DIRECTORY ${ASCCOMM_SOURCE_DIR}/include/ccu/
    DESTINATION ${CMAKE_SYSTEM_PROCESSOR}-linux/include/ccu
    COMPONENT hcomm
    FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")
