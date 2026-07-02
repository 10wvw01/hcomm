# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------
<<<<<<<< HEAD:test/hccl_vm/src/plugin/checker/src/CMakeLists.txt

add_subdirectory(checker)
add_subdirectory(framework)
add_subdirectory(utils)
add_subdirectory(log)
========
set(src_list
    hccl_kernel_launch_aicpu.cc
)

if(TARGET hcomm)
    target_sources(hcomm PRIVATE
        ${src_list}
    )
    target_include_directories(hcomm PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${HCOMM_DIR}/src/legacy/ascend910/framework/device
    )

endif()
>>>>>>>> origin/9.1.0:src/coll_communicator_mgr/resource_mgr/local/my_rank/comm_engine_reses/kernel_launch/CMakeLists.txt
