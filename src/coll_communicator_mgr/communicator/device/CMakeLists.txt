# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2025 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

set(src_list
    aicpu_indop_process.cc
    coll_comm_aicpu_mgr.cc
    coll_comm_aicpu.cc
    hccl_aicpu_hdc_handler.cc
    coll_comm_aicpu_destroy_func.cc
    independent_op_aicpu_interface.cc
    resource_mgr/local/my_rank/comm_engine_reses/threads/thread_aicpu_mgr.cc
    resource_mgr/local/my_rank/comm_engine_reses/notify/notify_aicpu_mgr.cc
    resource_mgr/local/my_rank/comm_engine_reses/comm_engine_res_aicpu_mgr.cc
    resource_mgr/remote/channel_aicpu_mgr.cc
)

if(TARGET ccl_kernel)
    target_sources(ccl_kernel PRIVATE
        ${src_list}
    )
    target_include_directories(ccl_kernel PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${HCOMM_DIR}/src/coll_communicator_mgr/dfx/ns_recovery/aicpu
        ${CMAKE_CURRENT_SOURCE_DIR}/resource_mgr/local/my_rank/comm_engine_reses
        ${CMAKE_CURRENT_SOURCE_DIR}/resource_mgr/remote
    )
endif()

add_subdirectory(resource_mgr)

if(TARGET hcomm)
    target_include_directories(hcomm PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()
