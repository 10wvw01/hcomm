#!/usr/bin/env bash
# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

set -euo pipefail

CONFIG="${CONFIG:-./control_json/910b2_info.json}"
RPC_HOST_BIN="${RPC_HOST_BIN:-./build/rpc_host}"
REMOTE_RPC_HOST="${REMOTE_RPC_HOST:-./bin/rpc_host}"
REMOTE_CONFIG="${REMOTE_CONFIG:-./control_json/910b2_info.json}"

usage() {
    echo "Usage: $0 {deploy|topo [--plot]|probe|controller}"
}

deploy() {
    chmod 600 "${CONFIG}"
    python3 ./dispatcher/exec_realtime_cmd.py "pkill -f '${REMOTE_RPC_HOST}' || true"
    python3 ./dispatcher/disp_file_scp.py "${RPC_HOST_BIN}" "${REMOTE_RPC_HOST}"
    python3 ./dispatcher/disp_file_scp.py "${CONFIG}" "${REMOTE_CONFIG}"
    python3 ./dispatcher/exec_realtime_cmd.py -l "${REMOTE_RPC_HOST} -f ${REMOTE_CONFIG}"
}

topo() {
    ./build/probe_topo -f "${CONFIG}"
    if [[ "${PLOT_TOPO:-0}" == "1" || "${1:-}" == "--plot" ]]; then
        python3 ./plot/topo_plot.py
    fi
}

controller() {
    ./build/probe_controller -f "${CONFIG}"
}

case "${1:-}" in
    deploy)
        deploy
        ;;
    probe)
        controller
        ;;
    topo)
        shift
        topo "$@"
        ;;
    controller)
        controller
        ;;
    *)
        usage
        exit 2
        ;;
esac
