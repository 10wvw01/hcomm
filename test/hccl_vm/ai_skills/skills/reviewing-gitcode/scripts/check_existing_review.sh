#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 检查是否已存在检视报告
# 用途：在生成新报告前检查是否已有报告，如已有则读取内容

set -e

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# 默认配置：使用当前目录
REVIEW_REPO_PATH="${REVIEW_REPO_PATH:-.}"

# 错误处理函数
error_exit() {
    echo -e "${RED}[错误] $1${NC}" >&2
    exit 1
}

# 成功输出函数
success_msg() {
    echo -e "${GREEN}[成功] $1${NC}"
}

# 警告输出函数
warning_msg() {
    echo -e "${YELLOW}[警告] $1${NC}"
}

# 显示帮助信息
show_help() {
    cat << EOF
用法: $0 [选项] <PR编号>

参数:
    PR编号    GitCode Pull Request编号

选项:
    -p, --path <路径>  指定检视报告仓库路径（默认: 当前目录）
    -h, -- --help         显示此帮助信息

环境变量:
    REVIEW_REPO_PATH  检视报告仓库路径（默认: 当前目录）

示例:
    # 检查 PR #305 的报告是否存在
    $0 305

    # 指定仓库路径
    $0 --path /custom/path 305

    # 使用环境变量
    REVIEW_REPO_PATH=/path/to/repo $0 305

说明:
    - 检查指定PR的检视报告是否存在
    - 如果存在，读取并显示基本信息
    - 返回报告文件路径供后续使用

EOF
}

# 解析命令行参数
while [[ $# -gt 0 ]]; do
    case $1 in
        -p|--path)
            REVIEW_REPO_PATH="$2"
            shift 2
            ;;
        -h|--help)
            show_help
            exit 0
            ;;
        -*)
            error_exit "未知选项: $1"
            ;;
        *)
            break
            ;;
    esac
done

# 检查参数
if [ $# -ne 1 ]; then
    show_help
    error_exit "需要提供PR编号参数"
fi

PR_NUMBER=$1
REPORT_FILE="${REVIEW_REPO_PATH}/PR_${PR_NUMBER}_review.md"

echo "=========================================="
echo -e "${BLUE}检查检视报告${NC}"
echo "=========================================="
echo ""

# 检查仓库路径
if [ ! -d "$REVIEW_REPO_PATH" ]; then
    echo "检视报告仓库目录不存在: $REVIEW_REPO_PATH"
    echo "报告文件: 不存在（仓库目录不存在）"
    echo "返回值: new"
    exit 0
fi

# 检查报告文件
if [ ! -f "$REPORT_FILE" ]; then
    echo "检视报告文件不存在: $REPORT_FILE"
    echo "返回值: new"
    exit 0
fi

# 报告存在
success_msg "发现已存在的检视报告"
echo ""
echo "报告文件: $REPORT_FILE"

# 获取文件统计信息
FILE_SIZE=`ls -lh "$REPORT_FILE" | awk '{print $5}'`
FILE_MOD_TIME=`stat -c %y "$REPORT_FILE" 2>/dev/null || stat -f "%Sm" "$REPORT_FILE"`

echo "文件大小: $FILE_SIZE"
echo "修改时间: $FILE_MOD_TIME"
echo ""

# 尝试提取报告基本信息
echo "报告基本信息:"
echo "----------------------------------------"

# 提取基本信息部分
BASIC_INFO=`sed -n '/## 基本信息/,/## 变更概述/p' "$REPORT_FILE" | sed '$d' | sed '/^## /d' | grep -v "^$"`

if [ -n "$BASIC_INFO" ]; then
    echo "$BASIC_INFO"
else
    warning_msg "无法提取基本信息，可能报告格式不标准"
fi

echo ""

# 尝试提取检视结论
echo "检视结论:"
echo "----------------------------------------"
CONCLUSION=`grep -A 5 "### 检视结论" "$REPORT_FILE" | head -6`

if [ -n "$CONCLUSION" ]; then
    echo "$CONCLUSION"
else
    warning_msg "无法提取检视结论"
fi

echo ""

# 显示返回值
echo "=========================================="
echo -e "${GREEN}✓ 检查完成${NC}"
echo "=========================================="
echo ""
echo "返回值: exists"
echo "报告路径: $REPORT_FILE"
