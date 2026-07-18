# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2025 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

# order_launch_thread_mgr.cc 编译进 hccl_v2（OrderLaunchThreadMgr 单例需被 hccl_v2 内的 communicator_impl 直接调用）
if(TARGET hccl_v2)
    target_sources(hccl_v2 PRIVATE
        order_launch_thread_mgr.cc
    )
    target_include_directories(hccl_v2 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()

# order_launch_c_adpt.cc 编译进 hcomm（需访问 hcomm target 的 ThreadMgr/CommEngineResMgr，同时 hcomm 链接 hccl_v2 可访问 OrderLaunchThreadMgr）
if(TARGET hcomm)
    target_sources(hcomm PRIVATE
        order_launch_c_adpt.cc
    )
    target_include_directories(hcomm PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()

if(TARGET ccl_kernel)
    target_include_directories(ccl_kernel PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()
