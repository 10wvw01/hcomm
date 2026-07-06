#!/bin/bash
# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software; you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# -----------------------------------------------------------------------------------------------------------
# MOCK 模式运行：无 NPU 无 hccl_vm，单进程跑全部用例。
# 用法: bash run_mock.sh [build_dir]
# -----------------------------------------------------------------------------------------------------------
set -e
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${1:-${SCRIPT_DIR}/build_mock}"

source "${ASCEND_HOME_PATH:-/home/yzh/Ascend/cann-9.1.0/cann-9.1.0}/set_env.sh" 2>/dev/null || true

mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"
cmake -S "${SCRIPT_DIR}/.." -B . -DMOCK_HCCL=ON -DST_TASKS=hcomm_test
cmake --build . -j64

echo "=== MOCK run: --list ==="
./hcomm_test --list
echo "=== MOCK run: all cases ==="
./hcomm_test --cluster_info "${SCRIPT_DIR}/ranktable.json" --rank 0
