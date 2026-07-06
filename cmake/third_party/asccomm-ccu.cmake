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

set(ASCCOMM_HCOMM_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# 编译 asc-comm CCU core 与数据面 API（asccomm_ccu_dataplane SO）
add_subdirectory(${ASCCOMM_SOURCE_DIR}/src/ccu asccomm_ccu)

# CCU core 只归入 libhcomm.so。hcomm 包同时交付数据面 SO，但 libhcomm.so
# 不链接该 SO，数据面到 hcomm 的引用由最终进程加载两个库后解析。
if(TARGET hcomm)
    target_sources(hcomm PRIVATE
        $<TARGET_OBJECTS:asccomm_ccu_core_obj>
    )
    target_include_directories(hcomm BEFORE PRIVATE
        ${ASCCOMM_SOURCE_DIR}/include
        ${ASCCOMM_SOURCE_DIR}/include/ccu
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/pub_inc
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_instance
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_kernel
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_microcode
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_representation
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_representation/context
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_representation/interface
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_representation/reps
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_representation/reps/common
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_representation/reps/arithmetic
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_representation/reps/control
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_representation/reps/data
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_representation/reps/loop
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_representation/reps/sync
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_representation/reps/translator
    )

    install(TARGETS asccomm_ccu_dataplane
        LIBRARY DESTINATION ${INSTALL_LIBRARY_DIR} ${INSTALL_OPTIONAL}
        COMPONENT hcomm)
    install(DIRECTORY ${ASCCOMM_SOURCE_DIR}/include/ccu/
        DESTINATION ${CMAKE_SYSTEM_PROCESSOR}-linux/include/ccu
        COMPONENT hcomm
        FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")
endif()
