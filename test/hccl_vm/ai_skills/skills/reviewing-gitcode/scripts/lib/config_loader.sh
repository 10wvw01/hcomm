#!/bin/bash
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.

# 配置加载库
# 用于加载和解析配置文件

# 默认配置值
DEFAULT_WORK_DIR=~/projects/hcomm
DEFAULT_REVIEW_REPO=~/projects/Hcomm_Review
DEFAULT_UPSTREAM_NAME=upstream
DEFAULT_REPO_PATH=CANN/hcomm
DEFAULT_API_BASE=https://api.gitcode.com/api/v5

# 配置变量（默认值）
WORK_DIR="${WORK_DIR:-$DEFAULT_WORK_DIR}"
REVIEW_REPO="${REVIEW_REPO:-$DEFAULT_REVIEW_REPO}"
UPSTREAM_NAME="${UPSTREAM_NAME:-$DEFAULT_UPSTREAM_NAME}"
REPO_PATH="${REPO_PATH:-$DEFAULT_REPO_PATH}"
API_BASE="${API_BASE:-$DEFAULT_API_BASE}"

# 分析配置
DEEP_ANALYSIS_FILE_COUNT=10
DEEP_ANALYSIS_LINE_COUNT=500
PARALLEL_FILE_READS=5

# 质量配置
ENFORCE_HUAWEI_STANDARDS=true
BLOCK_ON_VIOLATIONS=true
MAX_FUNCTION_LENGTH=50
MAX_NESTING_LEVEL=3
MAX_LINE_LENGTH=120

# 执行配置
MAX_RETRY_ATTEMPTS=3
RETRY_DELAY=2
PARALLEL_STAGES=true

# 加载配置文件
load_config() {
    local script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    local config_file="$script_dir/../../config.yaml"
    
    # 检查配置文件是否存在
    if [ ! -f "$config_file" ]; then
        return 0
    fi
    
    # 检查是否安装了 yq 或其他 YAML 解析工具
    if command -v yq &> /dev/null; then
        # 使用 yq 解析 YAML
        _load_config_with_yq "$config_file"
    elif command -v python3 &> /dev/null; then
        # 使用 Python 解析 YAML
        _load_config_with_python "$config_file"
    else
        # 使用简单的 grep 解析（有限支持）
        _load_config_with_grep "$config_file"
    fi
}

# 使用 yq 加载配置
_load_config_with_yq() {
    local config_file=$1
    
    # 加载工作目录配置
    local work_dir=$(yq '.work.local_repo' "$config_file" 2>/dev/null)
    [ -n "$work_dir" ] && [ "$work_dir" != "null" ] && WORK_DIR="$work_dir"
    
    # 加载 upstream 名称
    local upstream=$(yq '.work.upstream_name' "$config_file" 2>/dev/null)
    [ -n "$upstream" ] && [ "$upstream" != "null" ] && UPSTREAM_NAME="$upstream"
    
    # 加载检视报告配置
    local review_repo=$(yq '.review.local_repo' "$config_file" 2>/dev/null)
    [ -n "$review_repo" ] && [ "$review_repo" != "null" ] && REVIEW_REPO="$review_repo"
    
    # 加载 GitCode 配置
    local repo=$(yq '.gitcode.repo' "$config_file" 2>/dev/null)
    [ -n "$repo" ] && [ "$repo" != "null" ] && REPO_PATH="$repo"
    
    local api=$(yq '.gitcode.api_base' "$config_file" 2>/dev/null)
    [ -n "$api" ] && [ "$api" != "null" ] && API_BASE="$api"
    
    # 加载分析配置
    local file_count=$(yq '.analysis.deep_analysis_threshold.file_count' "$config_file" 2>/dev/null)
    [ -n "$file_count" ] && [ "$file_count" != "null" ] && DEEP_ANALYSIS_FILE_COUNT=$file_count
    
    local line_count=$(yq '.analysis.deep_analysis_threshold.line_count' "$config_file" 2>/dev/null)
    [ -n "$line_count" ] && [ "$line_count" != "null" ] && DEEP_ANALYSIS_LINE_COUNT=$line_count
    
    local parallel_reads=$(yq '.analysis.parallel_file_reads' "$config_file" 2>/dev/null)
    [ -n "$parallel_reads" ] &&[ "$parallel_reads" != "null" ] && PARALLEL_FILE_READS=$parallel_reads
    
    # 加载质量配置
    local enforce=$(yq '.quality.enforce_huawei_standards' "$config_file" 2>/dev/null)
    [ -n "$enforce" ] && [ "$enforce" != "null" ] && ENFORCE_HUAWEI_STANDARDS=$enforce
    
    local block=$(yq '.quality.block_on_violations' "$config_file" 2>/dev/null)
    [ -n "$block" ] && [ "$block" != "null" ] && BLOCK_ON_VIOLATIONS=$block
    
    local max_func=$(yq '.quality.max_function_length' "$config_file" 2>/dev/null)
    [ -n "$max_func" ] && [ "$max_func" != "null" ] && MAX_FUNCTION_LENGTH=$max_func
    
    local max_nest=$(yq '.quality.max_nesting_level' "$config_file" 2>/dev/null)
    [ -n "$max_nest" ] && [ "$max_nest" != "null" ] && MAX_NESTING_LEVEL=$max_nest
    
    local max_line=$(yq '.quality.max_line_length' "$config_file" 2>/dev/null)
    [ -n "$max_line" ] && [ "$max_line" != "null" ] && MAX_LINE_LENGTH=$max_line
    
    # 加载执行配置
    local max_retry=$(yq '.execution.max_retry_attempts' "$config_file" 2>/dev/null)
    [ -n "$max_retry" ] && [ "$max_retry" != "null" ] && MAX_RETRY_ATTEMPTS=$max_retry
    
    local retry_delay=$(yq '.execution.retry_delay' "$config_file" 2>/dev/null)
    [ -n "$retry_delay" ] && [ "$retry_delay" != "null" ] && RETRY_DELAY=$retry_delay
    
    local parallel=$(yq '.execution.parallel_stages' "$config_file" 2>/dev/null)
    [ -n "$parallel" ] && [ "$parallel" != "null" ] && PARALLEL_STAGES=$parallel
}

# 使用 Python 加载配置
_load_config_with_python() {
    local config_file=$1
    
    # 使用 Python 解析 YAML 并导出环境变量
    eval $(python3 -c "
import yaml
import os

try:
    with open('$config_file', 'r') as f:
        config = yaml.safe_load(f)
    
    if not config:
        exit(0)
    
    # 工作目录配置
    work = config.get('work', {})
    if work.get('local_repo'):
        print(f'WORK_DIR=\"{work[\"local_repo\"]}\"')
    if work.get('upstream_name'):
        print(f'UPSTREAM_NAME=\"{work[\"upstream_name\"]}\"')
    
    # 检视报告配置
    review = config.get('review', {})
    if review.get('local_repo'):
        print(f'REVIEW_REPO=\"{review[\"local_repo\"]}\"')
    
    # GitCode 配置
    gitcode = config.get('gitcode', {})
    if gitcode.get('repo'):
        print(f'REPO_PATH=\"{gitcode[\"repo\"]}\"')
    if gitcode.get('api_base'):
        print(f'API_BASE=\"{gitcode[\"api_base\"]}\"')
    
    # 分析配置
    analysis = config.get('analysis', {})
    thresholds = analysis.get('deep_analysis_threshold', {})
    if thresholds.get('file_count'):
        print(f'DEEP_ANALYSIS_FILE_COUNT={thresholds[\"file_count\"]}')
    if thresholds.get('line_count'):
        print(f'DEEP_ANALYSIS_LINE_COUNT={thresholds[\"line_count\"]}')
    if analysis.get('parallel_file_reads'):
        print(f'PARALLEL_FILE_READS={analysis[\"parallel_file_reads\"]}')
    
    # 质量配置
    quality = config.get('quality', {})
    if quality.get('enforce_huawei_standards') is not None:
        print(f'ENFORCE_HUAWEI_STANDARDS={str(quality[\"enforce_huawei_standards\"]).lower()}')
    if quality.get('block_on_violations') is not None:
        print(f'BLOCK_ON_VIOLATIONS={str(quality[\"block_on_violations\"]).lower()}')
    if quality.get('max_function_length'):
        print(f'MAX_FUNCTION_LENGTH={quality[\"max_function_length\"]}')
    if quality.get('max_nesting_level'):
        print(f'MAX_NESTING_LEVEL={quality[\"max_nesting_level\"]}')
    if quality.get('max_line_length'):
        print(f'MAX_LINE_LENGTH={quality[\"max_line_length\"]}')
    
    # 执行配置
    execution = config.get('execution', {})
    if execution.get('max_retry_attempts'):
        print(f'MAX_RETRY_ATTEMPTS={execution[\"max_retry_attempts\"]}')
    if execution.get('retry_delay'):
        print(f'RETRY_DELAY={execution[\"retry_delay\"]}')
    if execution.get('parallel_stages') is not None:
        print(f'PARALLEL_STAGES={str(execution[\"parallel_stages\"]).lower()}')
        
except Exception as e:
    pass
" 2>/dev/null)
}

# 使用 grep 加载配置（有限支持）
_load_config_with_grep() {
    local config_file=$1
    
    # 简单的 grep 解析，只支持简单的键值对
    # 注意：这种方法不支持嵌套配置
    
    local work_dir=$(grep "^  local_repo:" "$config_file" | head -1 | sed 's/.*local_repo: //')
    [ -n "$work_dir" ] && WORK_DIR="$work_dir"
    
    local review_repo=$(grep "^  local_repo:" "$config_file" | tail -1 | sed 's/.*local_repo: //')
    [ -n "$review_repo" ] && REVIEW_REPO="$review_repo"
}

# 获取配置值
get_config() {
    local key=$1
    
    case $key in
        work_dir)
            echo "$WORK_DIR"
            ;;
        review_repo)
            echo "$REVIEW_REPO"
            ;;
        upstream_name)
            echo "$UPSTREAM_NAME"
            ;;
        repo_path)
            echo "$REPO_PATH"
            ;;
        api_base)
            echo "$API_BASE"
            ;;
        deep_analysis_file_count)
            echo "$DEEP_ANALYSIS_FILE_COUNT"
            ;;
        deep_analysis_line_count)
            echo "$DEEP_ANALYSIS_LINE_COUNT"
            ;;
        parallel_file_reads)
            echo "$PARALLEL_FILE_READS"
            ;;
        enforce_huawei_standards)
            echo "$ENFORCE_HUAWEI_STANDARDS"
            ;;
        block_on_violations)
            echo "$BLOCK_ON_VIOLATIONS"
            ;;
        max_function_length)
            echo "$MAX_FUNCTION_LENGTH"
            ;;
        max_nesting_level)
            echo "$MAX_NESTING_LEVEL"
            ;;
        max_line_length)
            echo "$MAX_LINE_LENGTH"
            ;;
        max_retry_attempts)
            echo "$MAX_RETRY_ATTEMPTS"
            ;;
        retry_delay)
            echo "$RETRY_DELAY"
            ;;
        parallel_stages)
            echo "$PARALLEL_STAGES"
            ;;
        *)
            echo ""
            ;;
    esac
}

# 显示配置信息
show_config() {
    echo "配置信息:"
    echo "  工作目录: $WORK_DIR"
    echo "  检视报告仓库: $REVIEW_REPO"
    echo "  upstream 名称: $UPSTREAM_NAME"
    echo "  仓库路径: $REPO_PATH"
    echo "  API 基础 URL: $API_BASE"
    echo ""
    echo "分析配置:"
    echo "  深入分析文件数阈值: $DEEP_ANALYSIS_FILE_COUNT"
    echo "  深入分析行数阈值: $DEEP_ANALYSIS_LINE_COUNT"
    echo "  并行文件读取数: $PARALLEL_FILE_READS"
    echo ""
    echo "质量配置:"
    echo "  强制华为编码规范: $ENFORCE_HUAWEI_STANDARDS"
    echo "  违规时阻止合入: $BLOCK_ON_VIOLATIONS"
    echo "  最大函数长度: $MAX_FUNCTION_LENGTH"
    echo "  最大嵌套层级: $MAX_NESTING_LEVEL"
    echo "  最大行长度: $MAX_LINE_LENGTH"
    echo ""
    echo "执行配置:"
    echo "  最大重试次数: $MAX_RETRY_ATTEMPTS"
    echo "  重试延迟: $RETRY_DELAY"
    echo "  并行执行: $PARALLEL_STAGES"
}
