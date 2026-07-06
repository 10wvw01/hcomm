# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

# 查找 asc-comm 源码路径（多候选路径）
if(NOT ASCCOMM_SOURCE_DIR)
    foreach(_candidate
        "${CMAKE_CURRENT_SOURCE_DIR}/asc-comm"
        "${CANN_3RD_LIB_PATH}/asc-comm"
        "${CMAKE_CURRENT_SOURCE_DIR}/../asc-comm")
        if(EXISTS "${_candidate}/src/ccu/CMakeLists.txt")
            get_filename_component(ASCCOMM_SOURCE_DIR "${_candidate}" ABSOLUTE)
            break()
        endif()
    endforeach()
endif()

if(NOT ASCCOMM_SOURCE_DIR)
    message(STATUS "[asccomm-ccu] asc-comm source not found, skipping CCU data-plane build")
    return()
endif()

message(STATUS "[asccomm-ccu] ASCCOMM_SOURCE_DIR=${ASCCOMM_SOURCE_DIR}")

set(ASCCOMM_HCOMM_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(ASCCOMM_HCCL_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../hccl")
set(ASCCOMM_ASCDEVKIT_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../asc-devkit")

# 编译 asc-comm CCU 数据面（asccomm_ccu_dataplane SO）
add_subdirectory(${ASCCOMM_SOURCE_DIR}/src/ccu asccomm_ccu)

# hcomm 链接 asccomm_ccu_dataplane（NEEDED 依赖，--no-as-needed 确保不被丢弃）
if(TARGET hcomm)
    target_include_directories(hcomm BEFORE PRIVATE
        ${ASCCOMM_SOURCE_DIR}/include
        ${ASCCOMM_SOURCE_DIR}/include/ccu
        ${ASCCOMM_SOURCE_DIR}/include/ccu/hcomm
        ${ASCCOMM_SOURCE_DIR}/include/ccu/hcomm/ccu
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/primitives/api_c_adpt/ccu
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
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/hccp/external_depends/ccu
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/hccp/rdma_service/ctx
    )
    target_link_libraries(hcomm -Wl,--no-as-needed asccomm_ccu_dataplane -Wl,--as-needed)

    install(TARGETS asccomm_ccu_dataplane
        LIBRARY DESTINATION ${INSTALL_LIBRARY_DIR} ${INSTALL_OPTIONAL}
        COMPONENT hcomm)
    install(FILES
        ${HCOMM_DIR}/include/ccu/ccu_types.h
        ${HCOMM_DIR}/include/ccu/ccu_launch.h
        ${HCOMM_DIR}/include/ccu/ccu_res.h
        DESTINATION ${CMAKE_SYSTEM_PROCESSOR}-linux/include/ccu
        ${INSTALL_OPTIONAL} COMPONENT hcomm)
endif()

# hccl_v2 也需要 asc-comm CCU pub_inc 头文件路径
if(TARGET hccl_v2)
    target_include_directories(hccl_v2 PRIVATE
        ${ASCCOMM_SOURCE_DIR}/src/ccu/dataplane/hcomm/base_comm/resources/ccu/pub_inc
    )
endif()
