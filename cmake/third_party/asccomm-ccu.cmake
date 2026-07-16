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
set(ASCCOMM_CCU_ROOT "${ASCCOMM_SOURCE_DIR}/src/ccu")
set(ASCCOMM_CCU_COMPAT_HEADER "${ASCCOMM_CCU_ROOT}/dataplane/hcomm/ccu_dataplane_compat.h")

file(GLOB_RECURSE ASCCOMM_CCU_REP_SOURCES CONFIGURE_DEPENDS
    "${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/resources/ccu/ccu_representation/*.cc"
)

set(ASCCOMM_CCU_SOURCES
    ${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/primitives/api_c_adpt/ccu/ccu_primitives_impl.cc
    ${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/primitives/api_c_adpt/ccu/ccu_launch.cc
    ${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/resources/ccu/ccu_instance/ccu_instance.cc
    ${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/resources/ccu/ccu_instance/ccu_instance_mgr.cc
    ${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/resources/ccu/ccu_instance/ccu_res_pack.cc
    ${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/resources/ccu/ccu_kernel/ccu_kernel.cc
    ${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/resources/ccu/ccu_kernel/ccu_kernel_mgr.cc
    ${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/resources/ccu/ccu_microcode/ccu_assist.cc
    ${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/resources/ccu/ccu_microcode/ccu_microcode.cc
    ${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/resources/ccu/ccu_microcode/ccu_microcode_v2_.cc
    ${ASCCOMM_CCU_REP_SOURCES}
)

set_source_files_properties(${ASCCOMM_CCU_SOURCES} PROPERTIES
    COMPILE_DEFINITIONS "BUILD_OPEN_PROJECT;CANN_VERSION_NUM=90100000"
    COMPILE_OPTIONS "-w;-fPIC;-include;${ASCCOMM_CCU_COMPAT_HEADER}"
)

if(TARGET hcomm)
    target_include_directories(hcomm BEFORE PRIVATE
        ${ASCCOMM_SOURCE_DIR}/include
        ${ASCCOMM_SOURCE_DIR}/include/ccu
        ${ASCCOMM_SOURCE_DIR}/include/ccu/hcomm
        ${ASCCOMM_SOURCE_DIR}/include/ccu/hcomm/ccu
        ${ASCCOMM_CCU_ROOT}/dataplane/hcomm/base_comm/primitives/api_c_adpt/ccu
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/pub_inc
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_device
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_device/ccu_comp
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_channel
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_channel/ccu_channel_ctx_v1
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_device/ccu_comp/ccu_channel/ccu_pfe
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
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/ccu_transport
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/endpoint_pairs/channels/ccu
    )
    target_sources(hcomm PRIVATE
        ${ASCCOMM_CCU_SOURCES}
    )

    install(DIRECTORY ${ASCCOMM_SOURCE_DIR}/include/ccu/
        DESTINATION ${CMAKE_SYSTEM_PROCESSOR}-linux/include/ccu
        COMPONENT hcomm
        FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")
endif()
