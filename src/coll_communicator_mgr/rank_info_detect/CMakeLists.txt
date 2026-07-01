# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

set(rootinfo_detect_sources
    rank_info_detect_service.cc
    rank_info_detect_client.cc
    rank_info_detect.cc
    bootstrap_ip.cc
    root_info_listen.cc
    rank_info_dispatcher.cc
    socket_agent.cc
    whitelist.cc
)

set(rootinfo_detect_include_dirs
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${HCOMM_DIR}/src/coll_communicator_mgr/rank_graphs
    ${HCOMM_DIR}/src/coll_communicator_mgr/rank_graphs/common
    ${HCOMM_DIR}/src/coll_communicator_mgr/rank_graphs/phy_topo
    ${HCOMM_DIR}/src/coll_communicator_mgr/rank_graphs/phy_topo_builder
    ${HCOMM_DIR}/src/coll_communicator_mgr/rank_graphs/rank_graph
    ${HCOMM_DIR}/src/coll_communicator_mgr/rank_graphs/rank_graph_builder
    ${HCOMM_DIR}/src/coll_communicator_mgr/rank_graphs/rank_table_info
    ${HCOMM_DIR}/src/coll_communicator_mgr/rank_graphs/topo_info
    ${HCOMM_DIR}/src/legacy/ascend950/framework/topo/topo_addr_info/include
    ${HCOMM_DIR}/src/base_comm/resources/endpoints/server_socket
)

foreach(target hcomm hccl_v2)
    if(TARGET ${target})
        target_sources(${target} PRIVATE ${rootinfo_detect_sources})
        target_include_directories(${target} BEFORE PRIVATE ${rootinfo_detect_include_dirs})
        if("${target}" STREQUAL "hcomm")
            target_compile_definitions(${target} PRIVATE HCOMM_ROOTINFO_USE_SERVER_SOCKET_MANAGER)
        endif()
    endif()
endforeach()
