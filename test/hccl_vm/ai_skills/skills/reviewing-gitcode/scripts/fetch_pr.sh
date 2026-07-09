#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 拉取GitCode平台的PR
# 用途：从upstream拉取指定PR到本地临时分支

set -e

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# 错误处理函数
error_exit() {
    echo -e "${RED}[错误] $1${NC}" >&2
    exit 1
}

# 成功输出函数
success_msg() {
    echo -e "${GREEN}[成功] $1${NC}"
}

# 显示帮助信息
show_help() {
    cat << EOF
用法: $0 <PR编号>

参数:
    PR编号    要拉取的GitCode Pull Request编号

示例:
    $0 305

说明:
    - 从upstream远程仓库拉取指定PR
    - 创建临时分支 pr_<PR编号>
    - 如果分支已存在，自动删除后重新拉取

EOF
}

# 检查参数
if [ $# -ne 1 ]; then
    show_help
    error_exit "需要提供PR编号参数"
fi

PR_NUMBER=$1

# 验证PR编号是数字
if ! [[ "$PR_NUMBER" =~ ^[0-9]+$ ]]; then
    error_exit "PR编号必须是数字: $PR_NUMBER"
fi

BRANCH_NAME="pr_${PR_NUMBER}"

# 检查是否在git仓库中
if [ ! -d ".git" ]; then
    error_exit "当前目录不是git仓库"
fi

# 检查upstream是否存在
if ! git remote | grep -q "^upstream$"; then
    error_exit "未找到upstream远程仓库，请先配置upstream"
fi

# 检查upstream/master是否存在
if ! git rev-parse --verify upstream/master >/dev/null 2>&1; then
    error_exit "upstream/master 分支不存在，请先运行 update_master.sh"
fi

# 如果分支已存在，先删除
if git show-ref --verify --quiet refs/heads/$BRANCH_NAME; then
    echo "分支 $BRANCH_NAME 已存在，正在删除..."
    git branch -D $BRANCH_NAME || error_exit "无法删除已存在的分支 $BRANCH_NAME"
fi

# 拉取PR
echo "正在拉取 PR #$PR_NUMBER ..."
PR_REF="+refs/merge-requests/${PR_NUMBER}/head:${BRANCH_NAME}"

if ! git fetch upstream $PR_REF 2>&1; then
    error_exit "无法拉取 PR #$PR_NUMBER，请检查PR编号是否正确"
fi

success_msg "已拉取 PR #$PR_NUMBER 到分支 $BRANCH_NAME"

# 获取并显示提交Hash
COMMIT_HASH=`git rev-parse $BRANCH_NAME`

# 显示PR基本信息
echo ""
echo "PR 信息:"
echo "  PR编号: #$PR_NUMBER"
echo "  本地分支: $BRANCH_NAME"
echo "  提交Hash: $COMMIT_HASH"

# 显示提交信息
echo ""
echo "提交信息:"
git log $BRANCH_NAME -1 --pretty=format:"  作者: %an <%ae>%n  日期: %ad%n  标题: %s%n"

# 显示与master的差异统计
echo ""
echo "变更统计:"
git diff --stat upstream/master...$BRANCH_NAME

echo ""
echo "✓ PR 拉取完成，使用以下命令查看详细差异:"
echo "  git diff upstream/master...$BRANCH_NAME"
