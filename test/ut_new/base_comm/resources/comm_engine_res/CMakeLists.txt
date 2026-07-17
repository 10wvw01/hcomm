# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

add_executable(ut_base_comm_engine_res)

target_include_directories(ut_base_comm_engine_res PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}

    # UT 头文件搜索路径
    ${HCOMM_UT_DIR}/common
    ${HCOMM_UT_DIR}/stub
    ${HCOMM_UT_DIR}/stub/depends/include
    ${HCOMM_UT_DIR}/stub/depends/include/driver
    ${HCOMM_UT_DIR}/stub/depends/pkg_inc
    ${HCOMM_UT_DIR}/stub/depends/pkg_inc/base
    ${HCOMM_UT_DIR}/stub/depends/pkg_inc/runtime
    ${HCOMM_UT_DIR}/stub/depends/pkg_inc/profiling

    # 业务代码头文件搜索路径
    ${HCOMM_DIR}/include
    ${HCOMM_DIR}/include/hccl
    ${HCOMM_DIR}/pkg_inc
    ${HCOMM_DIR}/pkg_inc/hccl
    ${HCOMM_DIR}/pkg_inc/legacy
    ${HCOMM_DIR}/pkg_inc/legacy/hccl

    ${HCOMM_DIR}/src/base_comm/common
    ${HCOMM_DIR}/src/base_comm/resources/comm_engine_res
    ${HCOMM_DIR}/src/coll_communicator_mgr/resource_mgr/local/my_rank/comm_engine_reses/engine_ctxs

    ${HCOMM_DIR}/src/legacy/ascend910/pub_inc
    ${HCOMM_DIR}/src/legacy/ascend910/algorithm/pub_inc
    ${HCOMM_DIR}/src/legacy/ascend910/common/error_manager
    ${HCOMM_DIR}/src/legacy/ascend910/common/debug/profiling/inc
    ${HCOMM_DIR}/src/legacy/ascend910/framework/communicator/impl/independent_op

    ${HCOMM_DIR}/src/legacy/ascend950/common
    ${HCOMM_DIR}/src/legacy/ascend950/common/types
    ${HCOMM_DIR}/src/legacy/ascend950/common/utils
    ${HCOMM_DIR}/src/legacy/ascend950/common/exception
    ${HCOMM_DIR}/src/legacy/ascend950/unified_platform/pub_inc
    ${HCOMM_DIR}/src/legacy/ascend950/unified_platform/resource/buffer
    ${HCOMM_DIR}/src/legacy/ascend950/unified_platform/resource/stream/aicpu
    ${HCOMM_DIR}/src/legacy/ascend950/unified_platform/resource/notify/aicpu
    ${HCOMM_DIR}/src/legacy/ascend950/unified_platform/resource/connection/aicpu
    ${HCOMM_DIR}/src/legacy/ascend950/unified_platform/external_system
    ${HCOMM_DIR}/src/legacy/ascend950/framework/dfx/common
    ${HCOMM_DIR}/src/legacy/ascend950/service/collective
)

target_link_libraries(ut_base_comm_engine_res PRIVATE
    $<BUILD_INTERFACE:intf_pub_llt>
    stub_acl_rt
    stub_c_sec
)

# 添加子目录
add_subdirectory(launch)

# 注册到 CTest
enable_testing()
add_test(NAME ut_base_comm_engine_res COMMAND ut_base_comm_engine_res)
