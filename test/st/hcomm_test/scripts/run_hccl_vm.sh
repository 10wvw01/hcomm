#!/bin/bash
# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software; you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# -----------------------------------------------------------------------------------------------------------
# hccl-vm 模式运行：非 MOCK 二进制，由 hccl-vm CLI 包裹注入 LD_PRELOAD。
# 用法: bash run_hccl_vm.sh [hccl_vm_install_dir]
# 前置: test/hccl_vm 已构建并安装（hccl_vm_install/）。
# -----------------------------------------------------------------------------------------------------------
set -e
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build_vm"
HCCL_VM_INSTALL="${1:-${SCRIPT_DIR}/../../../hccl_vm/hccl_vm_install}"

source "${ASCEND_HOME_PATH:-/home/yzh/Ascend/cann-9.1.0/cann-9.1.0}/set_env.sh" 2>/dev/null || true

mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"
cmake -S "${SCRIPT_DIR}/.." -B . -DMOCK_HCCL=OFF -DST_TASKS=hcomm_test
cmake --build . -j64

echo "=== hccl-vm run: --list (hccl_vm mode) ==="
./hcomm_test --list --hccl_vm

echo "=== hccl-vm run: all non-skip cases (rank 0) ==="
# hccl-vm 包裹：rank 0
if command -v hccl-vm >/dev/null 2>&1; then
    hccl-vm start 0 bash -c "./hcomm_test --cluster_info ${SCRIPT_DIR}/ranktable.json --rank 0 --hccl_vm"
else
    echo "[run_hccl_vm] hccl-vm not in PATH; fallback direct run (real NPU mode)"
    ./hcomm_test --cluster_info "${SCRIPT_DIR}/ranktable.json" --rank 0 --hccl_vm
fi
