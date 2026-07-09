#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 更新master分支到upstream/master
# 用途：在代码检视前确保基于最新的代码基线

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

# 警告输出函数
warning_msg() {
    echo -e "${YELLOW}[警告] $1${NC}"
}

# 检查是否在git仓库中
if [ ! -d ".git" ]; then
    error_exit "当前目录不是git仓库"
fi

# 检查upstream是否存在
if ! git remote | grep -q "^upstream$"; then
    error_exit "未找到upstream远程仓库，请先配置upstream"
fi

# 拉取upstream/master
echo "正在拉取 upstream/master ..."
if ! git fetch upstream master 2>/dev/null; then
    warning_msg "git fetch upstream master 失败，尝试 git fetch upstream ..."
    if ! git fetch upstream; then
        error_exit "无法拉取upstream仓库，请检查网络连接"
    fi
fi
success_msg "已拉取 upstream/master"

# 检查upstream/master是否存在
if ! git rev-parse --verify upstream/master >/dev/null 2>&1; then
    error_exit "upstream/master 分支不存在"
fi

# 获取当前分支
CURRENT_BRANCH=`git branch --show-current`

# 检查是否有未提交的修改
if [ -n "`git status --porcelain`" ]; then
    warning_msg "当前工作目录有未提交的修改"
    if [ "$CURRENT_BRANCH" != "master" ]; then
        error_exit "请先提交或暂存修改后再继续"
    fi
    echo "使用 -f 强制切换到master将会丢失未提交的修改"
    exit 1
fi

# 切换到master分支
if [ "$CURRENT_BRANCH" != "master" ]; then
    echo "正在切换到 master 分支 ..."
    git checkout master || error_exit "无法切换到master分支"
    success_msg "已切换到 master 分支"
fi

# 重置到upstream/master
echo "正在重置本地 master 到 upstream/master ..."
LOCAL_MASTER=`git rev-parse master`
UPSTREAM_MASTER=`git rev-parse upstream/master`

if [ "$LOCAL_MASTER" = "$UPSTREAM_MASTER" ]; then
    success_msg "本地 master 已经是最新版本，无需更新"
else
    git reset --hard upstream/master || error_exit "无法重置到upstream/master"
    success_msg "已更新 master 到最新版本 (from $LOCAL_MASTER to $UPSTREAM_MASTER)"
fi

echo ""
echo "✓ master 分支更新完成"
