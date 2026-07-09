# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2025 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------
set(src_to_test_list
    main.cc
    hccl_api_base_test.cc
    # ut_HcommCcuProfiling_test.cc
    ut_HcommAivProfiling_test.cc
    ut_hcclCommTaskExceptionLite.cc
    ut_cluster_monitor.cc
    ut_ccuTaskexception_test.cc
    ut_ccuTaskException_InitChannelMap_test.cc
    ut_GenerateTaskErrMsg_GetTaskParam_test.cc
    ut_hcclCommDfx.cc
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/dfx/profiling/profiling_handler.cc
)

add_executable(hccl_utest_test_dfx_resource ${src_to_test_list})

#头文件搜索路径
target_include_directories(hccl_utest_test_dfx_resource PRIVATE
    ${UT_COMMON_INCLUDE_LIST}
    ${HCCL_CODE_ROOT}/externel_depends/tsch
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/notify
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/socket
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/service/one_sided_service
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/service
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/aiv
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/connection
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/notify
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/transport
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/transport/aicpu
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/buffer
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/buffer/aicpu
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/notify/aicpu
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/stream
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/stream/aicpu
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/socket
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_context
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_device
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_device/ccu_component
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_device/ccu_component/ccu_channel
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_device/ccu_component/ccu_channel/ccu_channel_v1
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_device/ccu_component/ccu_pfe
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_representation
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_representation/context
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_representation/interface
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_representation/reps
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_representation/reps/arithmetic
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_representation/reps/common
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_representation/reps/control
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_representation/reps/data
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_representation/reps/loop
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_representation/reps/sync
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_representation/reps/translator
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/dfx
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_microcode
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_transport
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/resource/connection
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/resource/connection/aicpu
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/resource/connection/ub_ci_updater
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/resource/net_dev
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/resource/mem
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/resource/task
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_manager
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/aiv
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/aiv/aiv_ins
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/aiv/aiv_mc2
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/ccu
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/ccu/ccu_ins
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/ccu/ccu_manager
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/ccu/ccu_mc2
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/device_mode
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/dfx
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/dfx/aicpu
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/dfx/aicpu/common
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/dfx/aicpu/profiling
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/dfx/aicpu/task_exception
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/dfx/common
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/dfx/profiling
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/dfx/task_exception
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/entrance
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/entrance/hcom
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/entrance/hcom_comm
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/entrance/one_sided_service
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/entrance/op_base
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/fault_recovery
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/misc
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/misc/json_parser
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/misc/mask_event
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/misc/whitelist
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/resource_manager/connection/ub_ci_updater
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/alg_registry
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_aiv_instruction
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_aiv_instruction/aiv_interface
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_ccu_context
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_ccu_context/all_gather
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_ccu_context/all_reduce
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_ccu_context/all_to_all
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_ccu_context/broadcast
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_ccu_context/reduce
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_ccu_context/reduce_scatter
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_ccu_context/scatter
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_executor
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_executor/ins_alg_executor
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_executor/ins_alg_executor/all_gather
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_executor/ins_alg_executor/all_reduce
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_executor/ins_alg_executor/all_to_all
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_executor/ins_alg_executor/broadcast
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_executor/ins_alg_executor/reduce
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_executor/ins_alg_executor/reduce_scatter
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_executor/ins_alg_executor/scatter
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_executor/ins_alg_executor/send_recv
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_executor/prim_alg_executor
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_template
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_template/aiv_alg_template
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_template/ccu_alg_template
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_template/ins_alg_template
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_template/prim_alg_template
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/alg_topo_match
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/utils
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/utils/common
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/utils/device
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/coll_alg_factory/utils/host
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/interface
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/interface/device
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/interface/host
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/alg/selector
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/instruction
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/service/collective/primitive
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/resource/net_dev
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/resource/task
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/topo/topo_addr_info/include
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/topo/topo_addr_info/src
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/include
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/local_build
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_device/ccu_component/ccu_channel/ccu_channel_v1
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_device/ccu_component/ccu_pfe
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_transport
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_device
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_device/ccu_component
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/unified_platform/ccu/ccu_manager
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/communicator/aicpu/daemon
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/communicator/aicpu/one_sided_component
    ${HCCL_CODE_ROOT}/src/legacy/ascend950/framework/communicator/hostdpu
    ${JSON_INCLUDE_DIR}
    ${HCCL_CODE_ROOT}/src/base_comm
    ${HCCL_CODE_ROOT}/src/base_comm/resources/comm_engine_res/engine_ctxs
    ${HCCL_CODE_ROOT}/src/base_comm/resources/comm_engine_res/launch
    ${HCCL_CODE_ROOT}/src/base_comm/primitives/api_c_adpt/nic_plugin
)
 
target_compile_definitions(hccl_utest_test_dfx_resource PRIVATE
    _GLIBCXX_USE_CXX11_ABI=0
    google=ascend_private
    -DOPEN_HCCL_TEST
    ORION_MODE
    OPEN_BUILD_PROJECT
    ENABLE_EXPERIMENTAL
)
 
target_compile_options(hccl_utest_test_dfx_resource PRIVATE
    -U_FORTIFY_SOURCE
    -fno-var-tracking-assignments
    -Os
    -O0 -g --coverage -fprofile-arcs -ftest-coverage -fno-access-control
    $<$<STREQUAL:${ENABLE_ASAN},true>:-fsanitize=address -fsanitize-recover=address,all -fno-omit-frame-pointer>
)

target_link_libraries(hccl_utest_test_dfx_resource PRIVATE
    $<BUILD_INTERFACE:intf_llt_pub>
    $<BUILD_INTERFACE:rdma_core_headers>
    $<$<STREQUAL:${ENABLE_ASAN},true>:-fsanitize=address>
    -pthread
    hccl_llt
    -Wl,--allow-multiple-definition
    -lgcov
    -lrt
    -ldl
)
add_dependencies(hccl_utest_test_dfx_resource hccl_llt)

enable_testing()
add_test(NAME hccl_utest_test_dfx_resource COMMAND hccl_utest_test_dfx_resource)
