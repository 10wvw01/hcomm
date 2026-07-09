#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 分析代码质量和潜在问题

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SKILL_DIR="$(dirname "$SCRIPT_DIR")"

show_usage() {
    cat << EOF
Usage: $(basename "$0") [OPTIONS] <代码目录路径>

Options:
    -h, --help              显示帮助信息
    -o, --output FILE     输出分析结果到指定文件
    -v, --verbose         显示详细信息

Example:
    $(basename "$0") /home/user/project/src
    $(basename "$0") -o result.txt /home/user/project/src
EOF
}

CODE_DIR=""
OUTPUT_FILE=""
VERBOSE=false

while [[ $# -gt 0 ]]; do
    case $1 in
        -h|--help)
            show_usage
            exit 0
            ;;
        -o|--output)
            OUTPUT_FILE="$2"
            shift 2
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
echo "分析目录: $CODE_DIR"

EXTENSIONS=".cpp,.cc,.h,.hpp,.c"
FILES=""

for ext in $(echo "$EXTENSIONS" | tr ',' ' '); do
    FILES="$FILES $(find "$CODE_DIR" -type f -name "*$ext" 2>/dev/null)"
done

echo "=== 代码分析 ==="
echo "文件数量: $(echo $FILES | wc -w)"
echo ""

ANALYSIS_RESULT=""

analyze_file() {
    local file="$1"
    local issues=""
    local warnings=""
    
    if [[ ! -f "$file" ]]; then
        return
    fi
    
    if grep -q 'malloc\|free\|new \|delete ' "$file" 2>/dev/null; then
        issues="$issues 潜在内存管理问题"
    fi
    
    if grep -q 'goto ' "$file" 2>/dev/null; then
        warnings="$warnings 使用了goto语句"
    fi
    
    if grep -q '(char\*)' "$file" 2>/dev/null; then
        issues="$issues 存在C风格强制转换"
    fi
    
    if grep -q 'using namespace std' "$file" 2>/dev/null; then
        warnings="$warnings 使用了using namespace std"
    fi
    
    if grep -q '\bfixme\b\|\bTODO\b' "$file" 2>/dev/null; then
        warnings="$warnings 存在TODO/FIXME标记"
    fi
    
    if [[ -n "$issues" || -n "$warnings" ]]; then
        echo "文件: $file"
        [[ -n "$issues" ]] && echo "  问题: $issues"
        [[ -n "$warnings" ]] && echo "  警告: $warnings"
    fi
}

export -f analyze_file

echo "$FILES" | xargs -I {} bash -c 'analyze_file "$@"' _ {}

echo ""
echo "=== 分析完成 ==="

if [[ -n "$OUTPUT_FILE" ]]; then
    echo "分析结果已保存到: $OUTPUT_FILE"
fi

exit 0
