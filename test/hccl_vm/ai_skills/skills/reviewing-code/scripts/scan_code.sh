#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 扫描代码文件并统计信息

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SKILL_DIR="$(dirname "$SCRIPT_DIR")"

show_usage() {
    cat << EOF
Usage: $(basename "$0") [OPTIONS] <代码目录路径>

Options:
    -h, --help              显示帮助信息
    -e, --extension EXT    指定文件扩展名（如 .cpp,.h）
    -r, --recursive        递归扫描子目录
    -v, --verbose         显示详细信息

Example:
    $(basename "$0") /home/user/project/src
    $(basename "$0") -e ".cpp,.h" /home/user/project/src
EOF
}

CODE_DIR=""
EXTENSIONS=".cpp,.cc,.h,.hpp,.c"
RECURSIVE=true
VERBOSE=false

while [[ $# -gt 0 ]]; do
    case $1 in
        -h|--help)
            show_usage
            exit 0
            ;;
        -e|--extension)
            EXTENSIONS="$2"
            shift 2
            ;;
        -r|--recursive)
            RECURSIVE=true
            shift
            ;;
        -v|--verbose)
            VERBOSE=true
            shift
            ;;
        -*)
            echo "Unknown option: $1"
            show_usage
            exit 1
            ;;
        *)
            CODE_DIR="$1"
            shift
            ;;
    esac
done

if [[ -z "$CODE_DIR" ]]; then
    echo "Error: 请指定代码目录路径"
    show_usage
    exit 1
fi

if [[ ! -d "$CODE_DIR" ]]; then
    echo "Error: 目录不存在: $CODE_DIR"
    exit 1
fi

CODE_DIR=$(cd "$CODE_DIR" && pwd)
echo "扫描目录: $CODE_DIR"

FIND_CMD="find \"$CODE_DIR\" -type f"
if [[ "$RECURSIVE" != "true" ]]; then
    FIND_CMD="$FIND_CMD -maxdepth 1"
fi

FIRST=true
for ext in $(echo "$EXTENSIONS" | tr ',' ' '); do
    if [[ "$FIRST" == "true" ]]; then
        FIND_CMD="$FIND_CMD -name '*$ext'"
        FIRST=false
    else
        FIND_CMD="$FIND_CMD -o -name '*$ext'"
    fi
done

FILES=$(eval "$FIND_CMD" 2>/dev/null)

FILE_COUNT=0
TOTAL_LINES=0
LANG_STATS=""

for ext in $(echo "$EXTENSIONS" | tr ',' ' '); do
    ext_files=$(echo "$FILES" | grep -E "\.$ext$" | wc -l | tr -d ' ')
    if [[ $ext_files -gt 0 ]]; then
        LANG_STATS="$LANG_STATS $ext:$ext_files"
    fi
done

while read -r file; do
    if [[ -f "$file" ]]; then
        ((FILE_COUNT++))
        lines=$(wc -l < "$file" 2>/dev/null || echo 0)
        TOTAL_LINES=$((TOTAL_LINES + lines))
    fi
done <<< "$FILES"

echo "=== 代码统计 ==="
echo "文件总数: $FILE_COUNT"
echo "总代码行数: $TOTAL_LINES"

if [[ "$VERBOSE" == "true" ]]; then
    echo ""
    echo "=== 文件列表 ==="
    echo "$FILES" | head -20
    if [[ $FILE_COUNT -gt 20 ]]; then
        echo "... (共 $FILE_COUNT 个文件)"
    fi
fi

exit 0
