# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software; you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------


add_library(stub_sal SHARED)

target_sources(stub_sal PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/mock_sal.cc
)

target_include_directories(stub_sal PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${HCOMM_UT_DIR}/stub/depends/include
    ${HCOMM_DIR}/src/legacy/ascend910/pub_inc
)

target_link_libraries(stub_sal PRIVATE
    $<BUILD_INTERFACE:intf_pub_stub>
)
