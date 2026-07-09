#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 提交检视报告

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SKILL_DIR="$(dirname "$SCRIPT_DIR")"

show_usage() {
    cat << EOF
Usage: $(basename "$0") [OPTIONS] <报告文件路径>

Options:
    -h, --help              显示帮助信息
    -r, --repo PATH        指定报告仓库路径
    -m, --message MSG      提交信息
    -f, --force            强制模式，跳过确认
    -y, --yes              同 --force

Example:
    $(basename "$0") ~/CodeReview/report.md
    $(basename "$0") -r ~/projects/CodeReview -m "Add review report" ~/CodeReview/report.md
EOF
}

REPORT_FILE=""
REPO_PATH=""
COMMIT_MSG=""
FORCE=false

while [[ $# -gt 0 ]]; do
    case $1 in
        -h|--help)
            show_usage
            exit 0
            ;;
        -r|--repo)
            REPO_PATH="$2"
            shift 2
            ;;
        -m|--message)
            COMMIT_MSG="$2"
            shift 2
            ;;
        -f|--force|-y|--yes)
            FORCE=true
            shift
            ;;
        -*)
            REPORT_FILE="$1"
            shift
            ;;
    esac
done

if [[ -z "$REPORT_FILE" ]]; then
    echo "Error: 请指定报告文件路径"
    show_usage
    exit 1
fi

if [[ ! -f "$REPORT_FILE" ]]; then
    echo "Error: 报告文件不存在: $REPORT_FILE"
    exit 1
fi

REPORT_FILE=$(realpath "$REPORT_FILE")

if [[ -z "$REPO_PATH" ]]; then
    REPO_PATH=$(dirname "$REPORT_FILE")
fi

if [[ ! -d "$REPO_PATH" ]]; then
    echo "Error: 仓库目录不存在: $REPO_PATH"
    exit 1
fi

cd "$REPO_PATH"

if [[ ! -d ".git" ]]; then
    echo "Error: 目录不是git仓库: $REPO_PATH"
    echo "请手动初始化: git init"
    exit 1
fi

if [[ -z "$COMMIT_MSG" ]]; then
    COMMIT_MSG="Add code review report - $(basename "$REPORT_FILE")"
fi

git add "$REPORT_FILE"

if [[ "$FORCE" != "true" ]]; then
    echo "将要提交文件: $REPORT_FILE"
    echo "提交信息: $COMMIT_MSG"
    echo ""
    read -p "确认提交? (y/n) " -n 1 -r
    echo
    if [[ ! $REPLY =~ ^[Yy]$ ]]; then
        echo "已取消"
        exit 0
    fi
fi

git commit -m "$COMMIT_MSG"

echo "报告已提交"
git status

exit 0
