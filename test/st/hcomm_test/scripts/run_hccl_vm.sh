#!/bin/bash
# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software; you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# -----------------------------------------------------------------------------------------------------------
# hccl-vm 模式运行：非 MOCK 二进制，由 hccl-vm run（one_shot）包裹，自动注入 LD_PRELOAD + 注册 rank。
# 前置: test/hccl_vm 已构建并安装（hccl_vm_install/）；/etc/hccl_rootinfo.json 指向 topo.json。
# 用法: bash run_hccl_vm.sh [hccl_vm_install_dir] [cluster_config]
# -----------------------------------------------------------------------------------------------------------
set -e
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
HT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build_vm"
HCCL_VM_INSTALL="${1:-${HT_DIR}/../../../hccl_vm/hccl_vm_install}"
CLUSTER_CONFIG="${2:-ascend950_cluster_4_server_normal}"

source "${ASCEND_HOME_PATH:-/home/yzh/Ascend/cann-9.1.0/cann-9.1.0}/set_env.sh" 2>/dev/null || true

# 构建 non-MOCK 二进制
mkdir -p "${BUILD_DIR}"
cmake -S "${HT_DIR}" -B "${BUILD_DIR}" -DMOCK_HCCL=OFF -DST_TASKS=hcomm_test >/dev/null 2>&1
cmake --build "${BUILD_DIR}" -j64 >/dev/null 2>&1

# 生成 topo.json + rootinfo（若未生成）
if [ ! -f "${HCCL_VM_INSTALL}/data/topo.json" ]; then
    bash "${HCCL_VM_INSTALL}/script/generate_cluster_topo.sh" "${CLUSTER_CONFIG}" >/dev/null 2>&1 || true
fi
if [ ! -f /etc/hccl_rootinfo.json ]; then
    cat > /etc/hccl_rootinfo.json << EOF
{ "version": "2.0", "topo_file_path": "${HCCL_VM_INSTALL}/data/topo.json" }
EOF
fi

export HCCL_VM_INSTALL_ROOT="${HCCL_VM_INSTALL}"
export LD_LIBRARY_PATH="${HCCL_VM_INSTALL}/lib/x86_64:${HCCL_VM_INSTALL}/../build/output:${LD_LIBRARY_PATH}"

echo "=== hccl-vm run: --list (hccl_vm mode) ==="
"${HCCL_VM_INSTALL}/bin/hccl-vm" run "${CLUSTER_CONFIG}" "${BUILD_DIR}/hcomm_test" --list --hccl_vm 2>&1 | grep -E "===|coll_comm|skipHcclVm"

echo "=== hccl-vm run: all non-skip cases (rank 0) ==="
"${HCCL_VM_INSTALL}/bin/hccl-vm" run "${CLUSTER_CONFIG}" "${BUILD_DIR}/hcomm_test" \
    --cluster_info "${HT_DIR}/ranktable-2p.json" --rank 0 --hccl_vm 2>&1 | grep -E "\[PASS\]|\[FAIL\]|Summary"
