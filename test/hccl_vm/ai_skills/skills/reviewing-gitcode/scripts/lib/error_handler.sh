#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 错误处理库
# 提供统一的错误处理、重试机制和资源清理功能

# 颜色输出
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m'

# 错误处理函数
handle_error() {
    local step=$1
    local error_msg=$2
    local pr_number=$3
    
    echo ""
    echo -e "${RED}========================================${NC}"
    echo -e "${RED}[错误] 步骤 $step 失败${NC}"
    echo -e "${RED}========================================${NC}"
    echo "错误信息: $error_msg"
    echo ""
    
    # 自动清理
    if [ -n "$pr_number" ]; then
        echo -e "${YELLOW}正在清理临时资源...${NC}"
        cleanup_pr_resources "$pr_number"
    fi
    
    # 记录失败状态
    local script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    local status_file="$script_dir/../../.last_run_status"
    mkdir -p "$(dirname "$status_file")"
    echo "FAILED:$step:$error_msg:$(date -Iseconds)" >> "$status_file"
    
    echo ""
    echo -e "${RED}检视流程已终止${NC}"
    exit 1
}

# 清理PR相关资源
cleanup_pr_resources() {
    local pr_number=$1
    local repo_path=${REPO_PATH:-~/projects/hcomm}
    
    if [ ! -d "$repo_path" ]; then
        echo "  仓库路径不存在: $repo_path"
        return 0
    fi
    
    cd "$repo_path" 2>/dev/null || return 0
    
    # 切换回 master
    local current_branch=$(git branch --show-current 2>/dev/null)
    if [ "$current_branch" = "pr_${pr_number}" ]; then
        echo "  切换回 master 分支..."
        git checkout master 2>/dev/null || git checkout main 2>/dev/null || true
    fi
    
    # 删除临时分支
    if git show-ref --verify --quiet refs/heads/pr_${pr_number} 2>/dev/null; then
        echo "  删除临时分支 pr_${pr_number}..."
        git branch -D pr_${pr_number} 2>/dev/null || true
    fi
    
    echo -e "${GREEN}  ✓ 清理完成${NC}"
}

# 带重试的函数执行
with_retry() {
    local max_attempts=${1:-3}
    local attempt=1
    local delay=2
    shift
    
    while [ $attempt -le $max_attempts ]; do
        if "$@"; then
            return 0
        fi
        
        local exit_code=$?
        
        if [ $attempt -lt $max_attempts ]; then
            echo -e "${YELLOW}⚠️  重试 $attempt/$max_attempts (退出码: $exit_code)，等待 ${delay}s...${NC}"
            sleep $delay
            delay=$((delay * 2))
        fi
        
        attempt=$((attempt + 1))
    done
    
    return 1
}

# 设置退出时的清理钩子
setup_cleanup_hook() {
    local pr_number=$1
    local repo_path=${REPO_PATH:-~/projects/hcomm}
    
    cleanup_on_exit() {
        local exit_code=$?
        
        # 只在非正常退出时清理
        if [ $exit_code -ne 0 ]; then
            echo ""
            echo -e "${YELLOW}⚠️  检视过程中断 (退出码: $exit_code)${NC}"
            echo -e "${YELLOW}正在清理临时资源...${NC}"
            
            cd "$repo_path" 2>/dev/null || return 0
            
            # 切换回 master
            local current_branch=$(git branch --show-current 2>/dev/null)
            if [ "$current_branch" = "pr_${pr_number}" ]; then
                git checkout master 2>/dev/null || git checkout main 2>/dev/null || true
            fi
            
            # 删除临时分支
            git branch -D pr_${pr_number} 2>/dev/null || true
            
            echo -e "${GREEN}✓ 清理完成${NC}"
        fi
    }
    
    trap cleanup_on_exit EXIT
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

# 错误输出函数
error_msg() {
    echo -e "${RED}[错误] $1${NC}" >&2
}

# 记录成功状态
record_success() {
    local step=$1
    local pr_number=$2
    
    local script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    local status_file="$script_dir/../../.last_run_status"
    mkdir -p "$(dirname "$status_file")"
    echo "SUCCESS:$step:$(date -Iseconds):PR_${pr_number}" >> "$status_file"
}

# 获取最后运行状态
get_last_status() {
    local script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    local status_file="$script_dir/../../.last_run_status"
    
    if [ -f "$status_file" ]; then
        tail -1 "$status_file"
    else
        echo "NO_STATUS"
    fi
}
