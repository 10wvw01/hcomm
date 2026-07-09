#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 生成代码检视报告

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SKILL_DIR="$(dirname "$SCRIPT_DIR")"

show_usage() {
    cat << EOF
Usage: $(basename "$0") [OPTIONS] <代码目录路径>

Options:
    -h, --help              显示帮助信息
    -o, --output FILE      输出报告到指定文件
    -t, --title TITLE    指定报告标题

Example:
    $(basename "$0") /home/user/project/src
    $(basename "$0") -o report.md /home/user/project/src
EOF
}

CODE_DIR=""
OUTPUT_FILE=""
TITLE="代码检视报告"
DATE=$(date +%Y-%m-%d)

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
        -t|--title)
            TITLE="$2"
            shift 2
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
DIR_NAME=$(basename "$CODE_DIR")

if [[ -z "$OUTPUT_FILE" ]]; then
    OUTPUT_DIR="$HOME/CodeReview"
    mkdir -p "$OUTPUT_DIR"
    OUTPUT_FILE="${OUTPUT_DIR}/${DIR_NAME}_review_${DATE}.md"
fi

FILE_COUNT=$(find "$CODE_DIR" -type f \( -name "*.h" -o -name "*.cpp" -o -name "*.cc" -o -name "*.hpp" -o -name "*.c" \) 2>/dev/null | wc -l | tr -d ' ')
TOTAL_LINES=$(find "$CODE_DIR" -type f \( -name "*.h" -o -name "*.cpp" -o -name "*.cc" -o -name "*.hpp" -o -name "*.c" \) -exec wc -l {} + 2>/dev/null | tail -1 | awk '{print $1}')

cat > "$OUTPUT_FILE" << EOF
# $TITLE

## 基本信息

| 项目 | 内容 |
|------|------|
| **代码目录** | $CODE_DIR |
| **检视日期** | $DATE |
| **项目名称** | $DIR_NAME |

## 代码统计

| 指标 | 数值 |
|------|------|
| **代码文件数** | $FILE_COUNT |
| **总代码行数** | $TOTAL_LINES |

## 代码结构

\`\`\`
$(find "$CODE_DIR" -type f \( -name "*.h" -o -name "*.cpp" -o -name "*.cc" -o -name "*.hpp" -o -name "*.c" \) | head -30)
\`\`\`

$(if [ $FILE_COUNT -gt 30 ]; then
    echo "... (更多文件)"
fi)

## 代码检视意见

### 优点

1. 代码组织清晰，文件结构合理

### 潜在问题

待详细分析...

### 建议

1. 建议进行详细代码审查

## 总体评价

### 检视结论

**建议**: 待详细检视后给出

---

**检视人**: AI Code Reviewer
**检视日期**: $DATE
EOF

echo "报告已生成: $OUTPUT_FILE"
exit 0
