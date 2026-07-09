#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 获取PR详细信息
# 用途：获取PR的提交信息、变更统计等基本信息

set -e

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# 错误处理函数
error_exit() {
    echo -e "${RED}[错误] $1${NC}" >&2
    exit 1
}

# 显示帮助信息
show_help() {
    cat << EOF
用法: $0 <PR编号>

参数:
    PR编号    GitCode Pull Request编号

示例:
    $0 305

说明:
    - 显示PR的详细提交信息
    - 显示变更文件统计
    - 显示代码差异摘要

EOF
}

# 检查参数
if [ $# -ne 1 ]; then
    show_help
    error_exit "需要提供PR编号参数"
fi

PR_NUMBER=$1
BRANCH_NAME="pr_${PR_NUMBER}"

# 检查分支是否存在
if ! git show-ref --verify --quiet refs/heads/$BRANCH_NAME; then
    error_exit "分支 $BRANCH_NAME 不存在，请先运行 fetch_pr.sh"
fi

# 检查upstream/master是否存在
if ! git rev-parse --verify upstream/master >/dev/null 2>&1; then
    error_exit "upstream/master 分支不存在，请先运行 update_master.sh"
fi

echo "=========================================="
echo -e "${BLUE}PR #$PR_NUMBER 信息${NC}"
echo "=========================================="
echo ""

# 提交详情
echo "📝 提交详情:"
echo "----------------------------------------"
COMMIT_INFO=`git log $BRANCH_NAME -1 --format="%H|%an|%ae|%ad|%s|%b"`
COMMIT_HASH=`echo "$COMMIT_INFO" | cut -d'|' -f1`
AUTHOR_NAME=`echo "$COMMIT_INFO" | cut -d'|' -f2`
AUTHOR_EMAIL=`echo "$COMMIT_INFO" | cut -d'|' -f3`
AUTHOR_DATE=`echo "$COMMIT_INFO" | cut -d'|' -f4`
COMMIT_SUBJECT=`echo "$COMMIT_INFO" | cut -d'|' -f5`
COMMIT_BODY=`echo "$COMMIT_INFO" | cut -d'|' -f6-`

echo "提交Hash: $COMMIT_HASH"
echo "作者: $AUTHOR_NAME <$AUTHOR_EMAIL>"
echo "日期: $AUTHOR_DATE"
echo "标题: $COMMIT_SUBJECT"
if [ -n "$COMMIT_BODY" ]; then
    echo ""
    echo "提交说明:"
    echo "$COMMIT_BODY" | sed 's/^/  /'
fi
echo ""

# 变更统计 - 只统计当前PR提交本身的变更
echo "📊 变更统计:"
echo "----------------------------------------"
# 使用 git show 获取单个提交的统计
STAT_OUTPUT=`git show --format="" --numstat $COMMIT_HASH`
FILE_COUNT=`echo "$STAT_OUTPUT" | wc -l`
ADDITIONS=`echo "$STAT_OUTPUT" | awk '{sum+=$1} END {print sum}'`
DELETIONS=`echo "$STAT_OUTPUT" | awk '{sum+=$2} END {print sum}'`

echo "修改文件数: $FILE_COUNT"
echo "新增行数: $ADDITIONS"
echo "删除行数: $DELETIONS"
echo ""

# 变更文件列表
echo "📁 变更文件列表:"
echo "----------------------------------------"
git show --name-status --format="" $COMMIT_HASH

echo ""

# 提交列表
echo "🔄 提交历史:"
echo "----------------------------------------"
git log upstream/master..$BRANCH_NAME --oneline
echo ""

echo "=========================================="
echo -e "${GREEN}✓ 信息获取完成${NC}"
echo "=========================================="
