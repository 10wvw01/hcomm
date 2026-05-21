# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# Licensed under CANN Open Software License v2.0. See LICENSE for details.

# CCU AOT Loader — always compiled regardless of HCCL_CCU_ENABLE_LEGACY_KERNEL.

set(AOT_LOADER_SRCS
    ccuobj_loader.cc
    hccl_ccu_api.cc
)

add_library(hcomm_ccu_aot_loader STATIC ${AOT_LOADER_SRCS})
target_include_directories(hcomm_ccu_aot_loader
    PUBLIC ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
)
