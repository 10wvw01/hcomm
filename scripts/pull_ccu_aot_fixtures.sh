#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# Licensed under CANN Open Software License v2.0. See LICENSE for details.
#
# Pull CCU AOT fixture .ccuobj files from the ccu_translator repo's
# expected/ directory into the parity test fixtures/ directory.
#
# Usage:
#   ./scripts/pull_ccu_aot_fixtures.sh [CCU_TRANSLATOR_DIR]
#
# Default CCU_TRANSLATOR_DIR: /mnt/workspace/qmy/ccu_translator

set -euo pipefail

CCU_TRANSLATOR_DIR="${1:-/mnt/workspace/qmy/ccu_translator}"
FIXTURES_DIR="$(dirname "$0")/../test/ut/framework/ccu_aot/fixtures"

if [ ! -d "$CCU_TRANSLATOR_DIR/examples/cc/expected" ]; then
    echo "ERROR: $CCU_TRANSLATOR_DIR/examples/cc/expected not found"
    echo "Ensure ccu_translator repo is available and fixtures are generated."
    exit 1
fi

mkdir -p "$FIXTURES_DIR"

echo "Copying .ccuobj fixtures from $CCU_TRANSLATOR_DIR/examples/cc/expected/"
cp "$CCU_TRANSLATOR_DIR"/examples/cc/expected/*.ccuobj "$FIXTURES_DIR/"

echo "Fixtures copied:"
ls -la "$FIXTURES_DIR"/*.ccuobj 2>/dev/null || echo "(none found)"
