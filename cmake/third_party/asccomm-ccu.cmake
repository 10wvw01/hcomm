# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

# ASCCOMM_SOURCE_DIR 应由上层 CMakeLists.txt 提前设置（路径查找 + FetchContent）
if(NOT ASCCOMM_SOURCE_DIR)
    message(STATUS "[asccomm-ccu] asc-comm source not found, skipping CCU data-plane build")
    return()
endif()

message(STATUS "[asccomm-ccu] ASCCOMM_SOURCE_DIR=${ASCCOMM_SOURCE_DIR}")

# 编译 asc-comm CCU core 与数据面 API（asccomm_ccu_dataplane SO）
set(ASCCOMM_CCU_INSTALL_LIBDIR ${INSTALL_LIBRARY_DIR})
set(ASCCOMM_CCU_INSTALL_INCLUDEDIR ${CMAKE_SYSTEM_PROCESSOR}-linux/include/ccu)
set(ASCCOMM_CCU_INSTALL_COMPONENT hcomm)
if(BUILD_TESTING)
    enable_testing()
endif()
add_subdirectory(${ASCCOMM_SOURCE_DIR}/src/ccu asccomm_ccu)

# hcomm 仅使用私有生命周期 ABI 动态加载数据面，不链接 asc-comm。
if(TARGET hcomm)
    target_include_directories(hcomm PRIVATE
        ${ASCCOMM_SOURCE_DIR}/src/ccu/abi
    )
endif()
