#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 提交检视报告到Hcomm_Review仓库
# 用途：将生成的检视报告提交并推送到指定仓库

set -e

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# 默认配置：使用当前目录
REVIEW_REPO_PATH="${REVIEW_REPO_PATH:-.}"
REPORT_BRANCH="${REPORT_BRANCH:-master}"
FORCE_MODE="${FORCE_MODE:-false}"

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
用法: $0 [选项] <PR编号> [报告文件路径]

参数:
    PR编号        GitCode Pull Request编号
    报告文件路径  检视报告的完整路径（可选，默认为标准路径）

选项:
    -f, --force   强制模式，跳过交互式确认（自动化模式）
    -y, --yes     同 --force，自动确认所有提示
    -h, --help    显示此帮助信息

环境变量:
    REVIEW_REPO_PATH  检视报告仓库路径（默认: 当前目录）
    REPORT_BRANCH     目标分支（默认: master）
    FORCE_MODE        强制模式（默认: false，设为 true 或 yes 时启用）

示例:
    # 交互式提交
    $0 305
    $0 305 /path/to/PR_305_review.md

    # 自动化模式（跳过确认）
    $0 --force 305
    $0 -y 305
    FORCE_MODE=true $0 305
    REVIEW_REPO_PATH=/custom/path $0 --force 305

说明:
    - 将检视报告提交到指定仓库
    - 自动生成提交信息
    - 自动推送到远程仓库
    - 如果仓库目录不存在，自动创建
    - 使用 --force 或 -y 选项可在自动化模式下跳过交互式确认

EOF
}

# 解析命令行参数
while [[ $# -gt 0 ]]; do
    case $1 in
        -f|--force|-y|--yes)
            FORCE_MODE=true
            shift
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
if [ $# -lt 1 ]; then
    show_help
    error_exit "需要提供PR编号参数"
fi

PR_NUMBER=$1

# 确定报告文件路径
if [ $# -eq 2 ]; then
    REPORT_FILE="$2"
else
    REPORT_FILE="${REVIEW_REPO_PATH}/PR_${PR_NUMBER}_review.md"
fi

REPORT_FILENAME=`basename "$REPORT_FILE"`

# 检查报告文件是否存在
if [ ! -f "$REPORT_FILE" ]; then
    error_exit "检视报告文件不存在: $REPORT_FILE"
fi

# 检查或创建仓库目录
if [ ! -d "$REVIEW_REPO_PATH" ]; then
    echo "检视报告仓库目录不存在，正在创建: $REVIEW_REPO_PATH"
    mkdir -p "$REVIEW_REPO_PATH" || error_exit "无法创建目录: $REVIEW_REPO_PATH"
    warning_msg "目录已创建，但不是git仓库，请手动初始化"
    exit 1
fi

# 检查是否是git仓库
if [ ! -d "$REVIEW_REPO_PATH/.git" ]; then
    error_exit "目录不是git仓库: $REVIEW_REPO_PATH"
fi

echo "=========================================="
echo -e "${BLUE}提交检视报告${NC}"
echo "=========================================="
echo ""
echo "PR编号: #$PR_NUMBER"
echo "报告文件: $REPORT_FILE"
echo "仓库路径: $REVIEW_REPO_PATH"
echo "目标分支: $REPORT_BRANCH"
echo "强制模式: $FORCE_MODE"
echo ""

# 进入仓库目录
cd "$REVIEW_REPO_PATH" || error_exit "无法进入仓库目录: $REVIEW_REPO_PATH"

# 检查是否有已跟踪文件的修改（不包括未跟踪文件）
MODIFIED_FILES=`git diff --name-only --diff-filter=M 2>/dev/null || true`
STAGED_FILES=`git diff --cached --name-only 2>/dev/null || true`
HAS_MODIFIED=false

if [ -n "$MODIFIED_FILES" ] || [ -n "$STAGED_FILES" ]; then
    HAS_MODIFIED=true
fi

if [ "$HAS_MODIFIED" = true ]; then
    warning_msg "仓库有已修改但未提交的文件"
    echo "已修改的文件:"
    [ -n "$MODIFIED_FILES" ] && echo "$MODIFIED_FILES"
    [ -n "$STAGED_FILES" ] && echo "$STAGED_FILES"
    echo ""

    if [ "$FORCE_MODE" != true ]; then
        read -p "是否继续提交报告？(y/N): " -n 1 -r
        echo
        if [[ ! $REPLY =~ ^[Yy]$ ]]; then
            error_exit "操作已取消"
        fi
    else
        echo "强制模式已启用，跳过确认"
    fi
fi

# 获取提交主题（从PR编号）
COMMIT_MESSAGE="Add PR #${PR_NUMBER} code review report"

# 添加文件
echo "正在添加文件: $REPORT_FILENAME ..."
git add "$REPORT_FILE" || error_exit "无法添加文件"

# 提交
echo "正在提交: $COMMIT_MESSAGE"
git commit -m "$COMMIT_MESSAGE" || error_exit "提交失败"

# 获取远程仓库信息
REMOTE=`git remote get-url origin 2>/dev/null || echo "未配置"`

echo ""
success_msg "提交成功"
echo ""
echo "提交信息:"
git log -1 --pretty=format:"  Hash: %h%n  作者: %an%n  日期: %ad%n  信息: %s%n"

echo ""
echo "=========================================="
echo "准备推送到远程仓库"
echo "=========================================="
echo "远程仓库: $REMOTE"
echo "目标分支: $REPORT_BRANCH"
echo ""

# 推送
echo "正在推送到 origin/$REPORT_BRANCH ..."
if git push origin "$REPORT_BRANCH"; then
    success_msg "推送成功"
    echo ""
    echo "✓ 检视报告已提交并推送"
else
    error_exit "推送失败"
fi
