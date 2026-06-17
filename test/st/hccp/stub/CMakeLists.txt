# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

add_library(hccp_stub SHARED
    hccp_stub.c
    sec_stub.c
    ssl_stub.c
)

target_include_directories(hccp_stub PRIVATE
    ${HCCP_DIR}/inc/network
    ${HCCP_DIR}/inc/private/network
    ${HCCP_DIR}/rdma_service/
    ${HCCP_DIR}/external_depends/nda
    ${HCCP_DIR}/external_depends/ubengine
    ${HCCP_DIR}/external_depends/ccu
    ${HCCP_DIR}/external_depends/net_adapt
    ${ASCEND_CANN_PACKAGE_PATH}/pkg_inc/base/
    ${ASCEND_CANN_PACKAGE_PATH}/include/
    ${ASCEND_CANN_PACKAGE_PATH}/include/toolchain/
    ${ASCEND_CANN_PACKAGE_PATH}/include/driver/
    ${ASCEND_CANN_PACKAGE_PATH}/pkg_inc
    ${ASCEND_CANN_PACKAGE_PATH}/pkg_inc/runtime
    ${ASCEND_CANN_PACKAGE_PATH}/include/
    ${HCOMM_UTILS_INSTALL_PATH}/device/include/tls_adp
    ${HCOMM_UTILS_INSTALL_PATH}/device/include/kms
    ${OPENSSL_INCLUDE_DIR}
    ${RDMA_CORE_INCLUDE_DIR}
)

install(
    TARGETS hccp_stub
    LIBRARY DESTINATION ${HCCP_TEST_DIR}/common
    COMPONENT hccp_test
)

add_library(unified_dlog_stub SHARED
    dlog_stub.c
)

target_include_directories(unified_dlog_stub PRIVATE
    ${ASCEND_CANN_PACKAGE_PATH}/pkg_inc/base/
    ${ASCEND_CANN_PACKAGE_PATH}/include/
    ${ASCEND_CANN_PACKAGE_PATH}/include/toolchain/
    ${ASCEND_CANN_PACKAGE_PATH}/include/driver/
    ${ASCEND_CANN_PACKAGE_PATH}/pkg_inc
    ${ASCEND_CANN_PACKAGE_PATH}/pkg_inc/runtime
    ${ASCEND_CANN_PACKAGE_PATH}/include/
)

install(
    TARGETS unified_dlog_stub
    LIBRARY DESTINATION ${HCCP_TEST_DIR}/common
    COMPONENT hccp_test
)

function(create_hal_library PRODUCT_SIDE)
    set(TARGET_NAME "ascend_hal_${PRODUCT_SIDE}_stub")
    add_library(${TARGET_NAME} SHARED
        ascend_hal_${PRODUCT_SIDE}_stub.c
        ascend_hal_common.c
    )

    string(TOUPPER ${PRODUCT_SIDE} PRODUCT_SIDE_UPPER)

    target_compile_definitions(${TARGET_NAME} PRIVATE
        LOG_SIDE="${PRODUCT_SIDE_UPPER}"
    )

    target_compile_options(${TARGET_NAME} PRIVATE
        -fno-strict-aliasing -fsigned-char -fno-common -std=gnu11 -Wextra
        -g -O0
    )

    target_link_libraries(${TARGET_NAME} PRIVATE
        unified_dlog_stub
    )

    set_target_properties(${TARGET_NAME} PROPERTIES
        OUTPUT_NAME "ascend_hal"
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${PRODUCT_SIDE}
    )

    target_include_directories(${TARGET_NAME} PRIVATE
        ${ASCEND_CANN_PACKAGE_PATH}/include/driver/
    )

    install(
        TARGETS ${TARGET_NAME}
        LIBRARY DESTINATION ${HCCP_TEST_DIR}/${PRODUCT_SIDE}
        COMPONENT hccp_test
    )
endfunction()

create_hal_library(host)
create_hal_library(device)

# hccp_shm_infra: 框架级 shm 段生命周期 API (purge_stale/destroy/destroy_all)。
# 编译进 host 桩库 ascend_hal_host_stub (该库经 test_case/CMakeLists.txt 链接进
# hccp_test.bin), 使 main.cc 的 HccpShmEnvironment 能解析 purge/destroy 符号
# (hccp_test.bin 带 -Wl,--no-undefined, 必须链接期可见)。仅在 main 进程 (Environment) 调用。
target_sources(ascend_hal_host_stub PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/hccp_shm_infra.c
)

add_library(urma SHARED
    urma.c
)

set_target_properties(urma PROPERTIES
    OUTPUT_NAME          "urma"
    SOVERSION            "0"
    VERSION              "0.0.0"
    PREFIX               "lib"
)

target_include_directories(urma PRIVATE
    ${URMA_INCLUDE_DIR}
    ${TEST_DIR}/stub/depends/include
)

# 共享内存 URMA 数据面使用 pthread 跨进程互斥锁 (PTHREAD_PROCESS_SHARED), 对标 ibverbs
target_link_libraries(urma PRIVATE
    pthread
)

# Wave2: urma 数据面改调 hccp_shm_infra (hccp_shm_open/pkt_enqueue/dequeue/alloc_unique_id),
# 须把 infra 编入本 .so, 否则 dlopen 时未定义符号 → 用例段错误 (R5)。数据面 API 全程指针
# 入参、infra 内无全局状态, 多 .so 各持 infra 副本不冲突 (Wave1 §2.4)。
target_sources(urma PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/hccp_shm_infra.c
)

install(
    TARGETS urma
    LIBRARY DESTINATION ${HCCP_TEST_DIR}/common
    COMPONENT hccp_test
)

add_library(ibverbs SHARED
    ibverbs_stub.c
)

target_include_directories(ibverbs PRIVATE
    ${RDMA_CORE_INCLUDE_DIR}
)

# 共享内存 RDMA 数据面使用 pthread 跨进程互斥锁 (PTHREAD_PROCESS_SHARED)
target_link_libraries(ibverbs PRIVATE
    pthread
)

# Wave2: ibverbs 数据面改调 hccp_shm_infra (hccp_shm_open/pkt_enqueue/dequeue/alloc_unique_id),
# 须把 infra 编入本 .so, 否则 dlopen 时未定义符号 → 用例段错误 (R5)。infra 无全局状态,
# 多 .so 各持副本不冲突 (Wave1 §2.4)。
target_sources(ibverbs PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/hccp_shm_infra.c
)

# 安装到 common/: host 进程(LD_LIBRARY_PATH=host:common) dlopen libascend_rdma_lite.so 须解析 ibv_* 符号,
# device 进程(LD_LIBRARY_PATH=common:device) dlopen libibverbs.so 亦经 common 找到
install(
    TARGETS ibverbs
    LIBRARY DESTINATION ${HCCP_TEST_DIR}/common
    COMPONENT hccp_test
)

# Wave2 (seg_host_path 阶段3.5 增量2): host 变体 libibverbs.so —— post_send WRITE/READ 走
# process_vm_writev/readv (HOST 进程经 LD_LIBRARY_PATH=host:common 命中 host/libibverbs.so)。
# 镜像 create_hal_library: 同源 ibverbs_stub.c + hccp_shm_infra.c, host 侧注入 IBV_STUB_HOST 宏
# 分叉 post_send; 共享部分(reg_mr/SEND-RECV/池)两变体同源无副作用; urma 不动。
# device 变体 = 上方既有 ibverbs target (common/, memcpy/pool 不变, 零回归)。
# 不走 exp 路径 → 无需为 host 提供 libhns-rdmav17 exp 桩。
function(create_ibverbs_library PRODUCT_SIDE)
    set(TARGET_NAME "ibverbs_${PRODUCT_SIDE}")
    add_library(${TARGET_NAME} SHARED
        ibverbs_stub.c
        ${CMAKE_CURRENT_SOURCE_DIR}/hccp_shm_infra.c
    )
    if(PRODUCT_SIDE STREQUAL "host")
        target_compile_definitions(${TARGET_NAME} PRIVATE IBV_STUB_HOST)
    endif()
    target_include_directories(${TARGET_NAME} PRIVATE
        ${RDMA_CORE_INCLUDE_DIR}
    )
    target_link_libraries(${TARGET_NAME} PRIVATE
        pthread
    )
    set_target_properties(${TARGET_NAME} PROPERTIES
        OUTPUT_NAME "ibverbs"
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${PRODUCT_SIDE}
    )
    install(
        TARGETS ${TARGET_NAME}
        LIBRARY DESTINATION ${HCCP_TEST_DIR}/${PRODUCT_SIDE}
        COMPONENT hccp_test
    )
endfunction()

create_ibverbs_library(host)

# build.sh 显式构建 ibverbs(device, common/) 但不列 ibverbs_host; 以 ascend_hal_host_stub 依赖带建
# (build.sh 构建 ascend_hal_host_stub), install COMPONENT hccp_test 装 host/。host 进程
# (LD_LIBRARY_PATH=host:common) dlopen 命中 host/libibverbs.so(process_vm 变体)。
add_dependencies(ascend_hal_host_stub ibverbs_host)

add_library(ccu-user-drv SHARED
    ccu_u_stub.c
)

target_include_directories(ccu-user-drv PRIVATE
    ${HCCP_DIR}/external_depends/ccu
)

install(
    TARGETS ccu-user-drv
    LIBRARY DESTINATION ${HCCP_TEST_DIR}/device
    COMPONENT hccp_test
)


add_library(hns-rdmav17 SHARED
    hns-rdmav17_stub.c
)

target_include_directories(hns-rdmav17 PRIVATE
    ${RDMA_CORE_INCLUDE_DIR}
    ${HCCP_DIR}/external_depends/rdma-core/providers/hns
    ${HCCP_DIR}/inc/private/network
    ${ASCEND_CANN_PACKAGE_PATH}/pkg_inc/base/
)

install(
    TARGETS hns-rdmav17
    LIBRARY DESTINATION ${HCCP_TEST_DIR}/device
    COMPONENT hccp_test
)

add_library(hrn3-rdmav34 SHARED
    hrn3-rdmav34_stub.c
)

target_include_directories(hrn3-rdmav34 PRIVATE
    ${RDMA_CORE_INCLUDE_DIR}
)

install(
    TARGETS hrn3-rdmav34
    LIBRARY DESTINATION ${HCCP_TEST_DIR}/device
    COMPONENT hccp_test
)

add_library(ascend_rdma_lite SHARED
    ascend_rdma_lite_stub.c
)

target_include_directories(ascend_rdma_lite PRIVATE
    ${RDMA_CORE_INCLUDE_DIR}
    ${HCCP_DIR}/external_depends/host_lite
     ${HCCP_DIR}/inc/private/network
)

# rdma_lite 数据面桩桥接到 ibverbs 桩 (ibv_post_send/post_recv/poll_cq/create_qp 等),
# 并用 pthread 跨进程会合锁; 须与 libibverbs.so 同处 common/ 供 host 进程加载解析
target_link_libraries(ascend_rdma_lite PRIVATE
    ibverbs
    pthread
)

install(
    TARGETS ascend_rdma_lite
    LIBRARY DESTINATION ${HCCP_TEST_DIR}/common
    COMPONENT hccp_test
)

# libnet_adapt.so 桩: 设备 PROTOCOL_UDMA 初始化 RsNetApiInit 会 dlopen("libnet_adapt.so")
# 解析 7 个 net_adapt 符号; ST 仿真无真实网卡驱动, 用占位桩使初始化通过。
# 装入 common/ 供 device 进程 (继承 LD_LIBRARY_PATH=host:common) dlopen 命中。
add_library(net_adapt SHARED
    net_adapt_stub.c
)

set_target_properties(net_adapt PROPERTIES
    OUTPUT_NAME          "net_adapt"
    SOVERSION            "0"
    VERSION              "0.0.0"
    PREFIX               "lib"
)

target_compile_options(net_adapt PRIVATE
    -fno-strict-aliasing -fsigned-char -fno-common -std=gnu11 -Wextra -g -O0
)

install(
    TARGETS net_adapt
    LIBRARY DESTINATION ${HCCP_TEST_DIR}/common
    COMPONENT hccp_test
)
