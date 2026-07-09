#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 清理PR临时分支（增强版）
# 用途：删除拉取PR时创建的临时分支
# 改进：增强错误处理，支持自动清理

set -e

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m'

# 默认配置
REPO_PATH="${REPO_PATH:-.}"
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

# 信息输出函数
info_msg() {
    echo -e "${GREEN}[信息] $1${NC}"
}

# 显示帮助信息
show_help() {
    cat << EOF
用法: $0 [选项] <PR编号>

参数:
    PR编号    要清理的GitCode Pull Request编号

选项:
    -r, --repo <路径>  指定仓库路径（默认: 当前目录）
    -f, --force        强制模式，删除分支时不需要确认（自动化模式）
    -y, --yes          同 --force
    -h, --help         显示此帮助信息

环境变量:
    REPO_PATH    目标仓库路径（默认: 当前目录）
    FORCE_MODE   强制模式（默认: false，设为 true 或 yes 时启用）

示例:
    # 在当前目录清理（必须在git仓库中）
    $0 305

    # 指定仓库路径清理
    $0 --repo /path/to/repo 305
    REPO_PATH=/path/to/repo $0 305

    # 自动化模式（强制删除）
    $0 --force 305
    $0 -r /path/to/repo -f 305
    REPO_PATH=/path/to/repo FORCE_MODE=true $0 305

说明:
    - 删除拉取PR时创建的临时分支 pr_<PR编号>
    - 如果当前在目标分支上，自动切换回master
    - 如果分支不存在，给出警告但不报错
    - 使用 --force 或 -y 选项可在自动化模式下跳过确认
    - 增强错误处理，支持自动清理

EOF
}

# 解析命令行参数
while [[ $# -gt 0 ]]; do
    case $1 in
        -r|--repo)
            REPO_PATH="$2"
            shift 2
            ;;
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
if [ $# -ne 1 ]; then
    show_help
    error_exit "需要提供PR编号参数"
fi

PR_NUMBER=$1
BRANCH_NAME="pr_${PR_NUMBER}"

# 检查仓库路径是否存在
if [ ! -d "$REPO_PATH" ]; then
    warning_msg "仓库路径不存在: $REPO_PATH"
    warning_msg "跳过清理"
    exit 0
fi

# 进入仓库目录
cd "$REPO_PATH" 2>/dev/null || {
    warning_msg "无法进入仓库目录: $REPO_PATH"
    warning_msg "跳过清理"
    exit 0
}

# 检查是否是git仓库
if [ ! -d ".git" ]; then
    warning_msg "目录不是git仓库: $REPO_PATH"
    warning_msg "跳过清理"
    exit 0
fi

# 检查分支是否存在
if ! git show-ref --verify --quiet refs/heads/$BRANCH_NAME 2>/dev/null; then
    warning_msg "分支 $BRANCH_NAME 不存在，无需清理"
    exit 0
fi

# 获取当前分支
CURRENT_BRANCH=$(git branch --show-current 2>/dev/null) || CURRENT_BRANCH=""

# 如果当前在目标分支上，先切换
if [ "$CURRENT_BRANCH" = "$BRANCH_NAME" ]; then
    info_msg "当前在分支 $BRANCH_NAME 上，正在切换到 master ..."
    
    if ! git checkout master 2>/dev/null; then
        # 如果 master 不存在，尝试切换到 main
        if ! git checkout main 2>/dev/null; then
            warning_msg "无法切换到 master 或 main 分支"
            warning_msg "尝试强制删除当前分支..."
            git checkout --detach 2>/dev/null || {
                warning_msg "无法切换分支，跳过清理"
                exit 0
            }
        else
            success_msg "已切换到 main 分支"
        fi
    else
        success_msg "已切换到 master 分支"
    fi
fi

# 删除分支
info_msg "正在删除分支 $BRANCH_NAME ..."

if ! git branch -D $BRANCH_NAME 2>/dev/null; then
    warning_msg "无法删除分支 $BRANCH_NAME"
    warning_msg "尝试使用 --force 强制删除..."
    
    if ! git branch -D --force $BRANCH_NAME 2>/dev/null; then
        error_exit "删除分支 $BRANCH_NAME 失败"
    fi
fi

success_msg "已删除分支 $BRANCH_NAME"
echo ""
echo "✓ 清理完成"

exit 0
