# --------------------------------------------------------------------------------------------------
# Copyright (c) 2025 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# --------------------------------------------------------------------------------------------------
set(src_list
    ${CMAKE_CURRENT_SOURCE_DIR}/hcclCommTaskException.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/ccuTaskException.cc
)

if(TARGET hcomm)
    target_sources(hcomm PRIVATE
        ${src_list}
    )
    target_include_directories(hcomm PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_kernel
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_instance
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_device
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_transport
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/pub_inc
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_representation
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_representation/interface
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_representation/context
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_representation/reps/common
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_representation/reps/arithmetic
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_representation/reps/control
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_representation/reps/data
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_representation/reps/loop
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_representation/reps/sync
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_representation/reps/translator
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../base_comm/resource/ccu/ccu_microcode
    )
endif()
