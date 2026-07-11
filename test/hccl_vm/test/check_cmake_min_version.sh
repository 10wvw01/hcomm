#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

set -euo pipefail

TEST_DIR="${BASH_SOURCE[0]%/*}"
HCCL_VM_ROOT="$(cd "${TEST_DIR}/.." && pwd)"
INSTALLER="${HCCL_VM_ROOT}/hccl_vm_installer"

source "${INSTALLER}"

# 验证低于最低版本的 3.16 和 3.17 被拒绝
if cmake_version_meets_minimum "3.16.9"; then
    echo "cmake 3.16.9 不应满足 HCCL-VM 最低版本要求" >&2
    exit 1
fi
if cmake_version_meets_minimum "3.17.9"; then
    echo "cmake 3.17.9 不应满足 HCCL-VM 最低版本要求" >&2
    exit 1
fi

# 验证最低版本及更高版本被接受
if ! cmake_version_meets_minimum "3.18.0"; then
    echo "cmake 3.18.0 应满足 HCCL-VM 最低版本要求" >&2
    exit 1
fi
if ! cmake_version_meets_minimum "3.28.1"; then
    echo "cmake 3.28.1 应满足 HCCL-VM 最低版本要求" >&2
    exit 1
fi
# 验证 CMake、README 和安装器采用同一最低版本合同
CMAKE_CONTENT="$(<"${HCCL_VM_ROOT}/CMakeLists.txt")"
README_CONTENT="$(<"${HCCL_VM_ROOT}/README.md")"
INSTALLER_CONTENT="$(<"${INSTALLER}")"
[[ "${CMAKE_CONTENT}" == *"cmake_minimum_required(VERSION 3.18)"* ]]
[[ "${README_CONTENT}" == *"cmake ≥ 3.18.0"* ]]
[[ "${INSTALLER_CONTENT}" == *'elif ! cmake_version_meets_minimum "${_cmake_ver}"; then'* ]]
[[ "${INSTALLER_CONTENT}" == *"低于 HCCL-VM 要求的 cmake >= 3.18.0"* ]]

echo "HCCL-VM CMake 最低版本合同检查通过"
