# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

target_sources(ut_base_comm_engine_res PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/ut_aicpu_launch_manager.cc
    ${CMAKE_CURRENT_SOURCE_DIR}/aicpu_launch_stub.cc
    ${HCOMM_DIR}/src/base_comm/resources/comm_engine_res/launch/aicpu_launch_manager.cc
)

target_include_directories(ut_base_comm_engine_res PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/mocks
    ${HCOMM_DIR}/src/base_comm/resources/comm_engine_res/launch
    ${HCOMM_DIR}/src/base_comm/resources/comm_engine_res/threads
    ${HCOMM_DIR}/src/coll_communicator_mgr/common
    ${HCOMM_DIR}/src/coll_communicator_mgr/communicator/device
    ${HCOMM_DIR}/src/legacy/ascend910/algorithm/base/alg_template
    ${HCOMM_DIR}/src/legacy/ascend910/algorithm/base/communicator
    ${HCOMM_DIR}/src/legacy/ascend910/common/launch_aicpu
    ${HCOMM_DIR}/src/legacy/ascend910/pub_inc
    ${HCOMM_DIR}/src/legacy/ascend910/platform/common
    ${HCOMM_DIR}/src/legacy/ascend910/platform/resource/notify
    ${HCOMM_DIR}/src/legacy/ascend910/platform/task
    ${HCOMM_DIR}/include/hccl
    ${HCOMM_DIR}/include
)
