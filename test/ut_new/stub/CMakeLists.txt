# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

# 桩函数使用的接口库
add_library(intf_pub_stub INTERFACE)

target_compile_definitions(intf_pub_stub INTERFACE
    _GLIBCXX_USE_CXX11_ABI=0
)

target_compile_options(intf_pub_stub INTERFACE
    $<$<COMPILE_LANGUAGE:CXX>:-std=c++17>
    -O0 -g
    -w
    -fPIC
    -pipe
    -Wno-unused-parameter
    -fno-access-control
)

target_link_libraries(intf_pub_stub INTERFACE
    GTest::gmock
    -Wl,--as-needed
    -lrt
    -ldl
    -pthread
    -Wl,--no-as-needed
)

# 添加子目录
add_subdirectory(acl_rt)
add_subdirectory(c_sec)
add_subdirectory(dlog)
add_subdirectory(mmpa)
add_subdirectory(msprof)
add_subdirectory(sal)
