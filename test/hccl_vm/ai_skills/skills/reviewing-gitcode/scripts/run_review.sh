#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 主控脚本：执行完整的PR检视流程
# 特点：阶段2部分并行执行（拉取PR和检查现有报告并行）

set -e

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

# 配置
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK_DIR=~/projects/hcomm
REVIEW_REPO=~/projects/Hcomm_Review

# 加载错误处理库
source "$SCRIPT_DIR/lib/error_handler.sh"

# 显示帮助信息
show_help() {
    cat << EOF
用法: $0 <PR编号>

参数:
    PR编号    要检视的GitCode Pull Request编号

环境变量:
    WORK_DIR         工作目录（默认: ~/projects/hcomm）
    REVIEW_REPO      检视报告仓库路径（默认: ~/projects/Hcomm_Review）
    REPO_PATH        仓库路径（用于清理）

示例:
    $0 305
    WORK_DIR=/custom/path $0 305

说明:
    - 完整执行PR检视流程
    - 阶段2采用部分并行执行优化
    - 自动处理错误和资源清理

EOF
}

# 检查参数
if [ $# -ne 1 ]; then
    show_help
    error_msg "需要提供PR编号参数"
    exit 1
fi

PR_NUMBER=$1

# 验证PR编号是数字
if ! [[ "$PR_NUMBER" =~ ^[0-9]+$ ]]; then
    error_msg "PR编号必须是数字: $PR_NUMBER"
    exit 1
fi

# 设置清理钩子
setup_cleanup_hook "$PR_NUMBER"

# 记录开始时间
START_TIME=$(date +%s)

echo -e "${BLUE}========================================${NC}"
echo -e "${BLUE}  PR #$PR_NUMBER 代码检视流程${NC}"
echo -e "${BLUE}========================================${NC}"
echo ""

# ========================================
# 阶段 1: 准备阶段（串行）
# ========================================
echo -e "${BLUE}=== 阶段 1: 准备阶段 ===${NC}"
echo ""

# 步骤 1: 初始化工作环境
echo "步骤 1: 初始化工作环境..."
if [ ! -d "$WORK_DIR" ]; then
    handle_error "初始化" "工作目录不存在: $WORK_DIR" "$PR_NUMBER"
fi

cd "$WORK_DIR" || handle_error "初始化" "无法进入工作目录: $WORK_DIR" "$PR_NUMBER"

if [ ! -d ".git" ]; then
    handle_error "初始化" "工作目录不是git仓库: $WORK_DIR" "$PR_NUMBER"
fi

success_msg "工作环境初始化完成"
echo ""

# 步骤 2: 更新 master 分支
echo "步骤 2: 更新 master 分支..."
if ! bash "$SCRIPT_DIR/update_master.sh"; then
    handle_error "更新master" "update_master.sh 执行失败" "$PR_NUMBER"
fi
echo ""

# 步骤 3: 解析 PR 信息（已在参数中获取）
echo "步骤 3: 解析 PR 信息..."
info_msg "PR编号: #$PR_NUMBER"
success_msg "PR信息解析完成"
echo ""

# ========================================
# 阶段 2: 信息收集（部分并行）
# ========================================
echo -e "${BLUE}=== 阶段 2: 信息收集（部分并行） ===${NC}"
echo ""

echo "并行执行：拉取 PR 和检查现有报告..."
echo ""

# 步骤 4: 拉取 PR 提交（后台执行）
(
    if ! bash "$SCRIPT_DIR/fetch_pr.sh" $PR_NUMBER; then
        echo -e "${RED}[步骤4失败] 拉取PR失败${NC}" >&2
        exit 1
    fi
    echo -e "${GREEN}[步骤4完成] PR拉取完成${NC}"
) &
FETCH_PID=$!

# 步骤 6: 检查现有报告（后台执行，与步骤4并行）
(
    REVIEW_REPO_PATH="$REVIEW_REPO" bash "$SCRIPT_DIR/check_existing_review.sh" $PR_NUMBER
    echo -e "${GREEN}[步骤6完成] 现有报告检查完成${NC}"
) &
CHECK_PID=$!

# 等待拉取完成
wait $FETCH_PID
FETCH_EXIT_CODE=$?

if [ $FETCH_EXIT_CODE -ne 0 ]; then
    handle_error "拉取PR" "fetch_pr.sh 执行失败（退出码: $FETCH_EXIT_CODE）" "$PR_NUMBER"
fi

echo ""

# 步骤 5: 查看提交信息（依赖步骤4完成）
echo "步骤 5: 查看提交信息..."
if ! bash "$SCRIPT_DIR/get_pr_info.sh" $PR_NUMBER; then
    handle_error "查看提交信息" "get_pr_info.sh 执行失败" "$PR_NUMBER"
fi
echo ""

# 等待检查完成
wait $CHECK_PID
CHECK_EXIT_CODE=$?

if [ $CHECK_EXIT_CODE -ne 0 ]; then
    warning_msg "检查现有报告失败（退出码: $CHECK_EXIT_CODE），继续执行..."
fi

echo ""
success_msg "阶段 2 完成：信息收集完成"
echo ""

# ========================================
# 阶段 3: 代码分析（并行）
# ========================================
echo -e "${BLUE}=== 阶段 3: 代码分析 ===${NC}"
echo ""

# 获取 commit hash
COMMIT_HASH=$(git log pr_${PR_NUMBER} -1 --format="%H")
info_msg "当前提交Hash: $COMMIT_HASH"

# 获取变更统计
STAT_OUTPUT=$(git show --format="" --numstat $COMMIT_HASH)
FILE_COUNT=$(echo "$STAT_OUTPUT" | wc -l)
ADDITIONS=$(echo "$STAT_OUTPUT" | awk '{sum+=$1} END {print sum}')
DELETIONS=$(echo "$STAT_OUTPUT" | awk '{sum+=$2} END {print sum}')

echo ""
echo "变更统计:"
echo "  修改文件数: $FILE_COUNT"
echo "  新增行数: $ADDITIONS"
echo "  删除行数: $DELETIONS"
echo ""

# 判断是否需要深入分析
NEED_DEEP_ANALYSIS=false
if [ $FILE_COUNT -gt 10 ] || [ $ADDITIONS -gt 500 ]; then
    NEED_DEEP_ANALYSIS=true
    warning_msg "变更规模较大，建议进行深入分析"
fi

# 步骤 7: 分析代码变更
echo "步骤 7: 分析代码变更..."
DIFF_FILE="/tmp/review_${PR_NUMBER}_diff.txt"
git --no-pager diff ${COMMIT_HASH}^ ${COMMIT_HASH} > "$DIFF_FILE"
success_msg "代码变更分析完成"
echo ""

# 步骤 8: 深入分析（如需要）
if [ "$NEED_DEEP_ANALYSIS" = true ]; then
    echo "步骤 8: 深入分析..."
    info_msg "变更规模较大，建议人工深入分析以下方面："
    echo "  - 资源管理（内存、句柄等）"
    echo "  - 错误处理路径"
    echo "  - 性能影响"
    echo "  - 兼容性问题"
    success_msg "深入分析提示完成"
    echo ""
fi

# 步骤 9: 代码规范检查
echo "步骤 9: 代码规范检查..."
info_msg "建议检查以下规范："
echo "  - 华为C++编码规范"
echo "  - 命名规范"
echo "  - 格式规范"
echo "  - 代码质量"
success_msg "代码规范检查提示完成"
echo ""

success_msg "阶段 3 完成：代码分析完成"
echo ""

# ========================================
# 阶段 4: 报告生成（串行）
# ========================================
echo -e "${BLUE}=== 阶段 4: 报告生成 ===${NC}"
echo ""

# 步骤 10: 生成检视报告
echo "步骤 10: 生成检视报告..."
REPORT_FILE="${REVIEW_REPO}/PR_${PR_NUMBER}_review.md"

if [ -f "$REPORT_FILE" ]; then
    warning_msg "检视报告已存在: $REPORT_FILE"
    info_msg "请基于现有报告进行修改"
else
    info_msg "请生成检视报告: $REPORT_FILE"
    info_msg "报告模板参考 SKILL.md 中的报告模板"
fi

echo ""

# 步骤 11: 提交报告
echo "步骤 11: 提交检视报告..."
echo "请执行以下命令提交报告："
echo "  cd $REVIEW_REPO"
echo "  git add PR_${PR_NUMBER}_review.md"
echo "  git commit -m 'Add review report for PR #${PR_NUMBER}'"
echo "  git push"
echo ""

success_msg "阶段 4 完成：报告生成提示完成"
echo ""

# ========================================
# 阶段 5: 清理阶段（串行）
# ========================================
echo -e "${BLUE}=== 阶段 5: 清理阶段 ===${NC}"
echo ""

# 步骤 12: 提交 PR 评论
echo "步骤 12: 提交 PR 评论..."
echo "请执行以下命令提交PR评论："
echo "  python3 $SCRIPT_DIR/post_pr_comment.py \\"
echo "    --pr_id $PR_NUMBER \\"
echo "    --md_file $REPORT_FILE"
echo ""

# 步骤 13: 清理临时分支
echo "步骤 13: 清理临时分支..."
REPO_PATH="$WORK_DIR" bash "$SCRIPT_DIR/cleanup_pr_branch.sh" --force $PR_NUMBER
echo ""

success_msg "阶段 5 完成：清理完成"
echo ""

# ========================================
# 完成
# ========================================
END_TIME=$(date +%s)
DURATION=$((END_TIME - START_TIME))
MINUTES=$((DURATION / 60))
SECONDS=$((DURATION % 60))

echo -e "${BLUE}========================================${NC}"
echo -e "${GREEN}✓ PR #$PR_NUMBER 检视流程完成${NC}"
echo -e "${BLUE}========================================${NC}"
echo ""
echo "总耗时: ${MINUTES}分${SECONDS}秒"
echo ""
echo "后续步骤："
echo "  1. 完成检视报告: $REPORT_FILE"
echo "  2. 提交报告到仓库"
echo "  3. 提交PR评论"
echo ""

# 记录成功状态
record_success "检视流程" "$PR_NUMBER"

exit 0
