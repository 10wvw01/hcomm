#!/usr/bin/env python3
# -*- coding: UTF-8 -*-
# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

"""检查构建依赖（apt / python 包版本）。

依据同目录下 build_deps.json 声明的版本要求，检测本机已安装的 apt 包
（dpkg-query）与 python 包（解释器版本 / importlib.metadata）是否满足。

退出码：存在任何错误返回 1，否则返回 0。
"""

import argparse
import importlib.metadata
import json
import logging
import os
import re
import subprocess
import sys
from typing import List, NamedTuple, Optional


class Receiver(NamedTuple):
    """消息接收器。"""
    warn_msgs: List[str]
    err_msgs: List[str]


# ============================================================================
# 版本比较
#   - 支持运算符：>= > <= < =
#   - 支持逗号分隔的多约束（AND 语义），如 ">=7.3.0,<=13.3.x"
#   - 约束的某一段为 x / X / * 时视为通配符，匹配任意实际值（仅作为最后一段使用）
# ============================================================================

def split_version(version: str) -> List[Optional[int]]:
    """拆分版本号，通配符段记为 None。"""
    parts = []
    for seg in version.split('.'):
        seg = seg.strip()
        if seg in ('x', 'X', '*'):
            parts.append(None)
        else:
            parts.append(int(seg))
    return parts


def _pad(parts: List[Optional[int]], n: int) -> List[Optional[int]]:
    return parts + [0] * (n - len(parts))


def check_build_dep_item(version: str, dep: str) -> bool:
    """检查单个版本约束。"""
    op = 'eq'
    if dep.startswith('>='):
        dep, op = dep[2:], 'ge'
    elif dep.startswith('<='):
        dep, op = dep[2:], 'le'
    elif dep.startswith('>'):
        dep, op = dep[1:], 'gt'
    elif dep.startswith('<'):
        dep, op = dep[1:], 'lt'
    elif dep.startswith('='):
        dep, op = dep[1:], 'eq'

    dep_parts = split_version(dep)
    ver_parts = split_version(version)
    n = max(len(dep_parts), len(ver_parts))
    dep_parts = _pad(dep_parts, n)
    ver_parts = _pad(ver_parts, n)

    for req, rel in zip(dep_parts, ver_parts):
        if req is None:  # 通配符：匹配任意实际值，继续比较下一段
            continue
        if rel > req:
            return op in ('ge', 'gt')
        if rel < req:
            return op in ('le', 'lt')
    return op in ('ge', 'le', 'eq')


def check_build_dep(version: str, dep_info: str) -> bool:
    """检查逗号分隔的复合约束（AND 语义）。"""
    deps = [d.strip() for d in dep_info.split(',') if d.strip()]
    return all(check_build_dep_item(version, d) for d in deps)


# ============================================================================
# 版本探测
# ============================================================================

def dpkg_available() -> bool:
    """dpkg-query 是否可用。"""
    try:
        subprocess.run(['dpkg-query', '--version'],
                       capture_output=True, timeout=10)
        return True
    except (FileNotFoundError, subprocess.TimeoutExpired):
        return False


def get_apt_version(pkg: str) -> Optional[str]:
    """通过 dpkg-query 获取 apt 包版本，归一化为纯数字段。"""
    try:
        out = subprocess.run(
            ['dpkg-query', '-W', '-f=${Version}', pkg],
            capture_output=True, text=True, timeout=10)
    except (FileNotFoundError, subprocess.TimeoutExpired):
        return None
    if out.returncode != 0:
        return None
    ver = out.stdout.strip()
    if not ver:
        return None
    # 去除 epoch（前导 digits:）
    if ':' in ver and ver.split(':', 1)[0].isdigit():
        ver = ver.split(':', 1)[1]
    # 去除修订号（首个 - 之后）
    ver = ver.split('-', 1)[0]
    # 仅保留前导数字段
    m = re.match(r'^[0-9]+(?:\.[0-9]+)*', ver)
    return m.group(0) if m else ver


def get_python_interpreter_version() -> str:
    return '%d.%d.%d' % sys.version_info[:3]


def get_pip_version() -> Optional[str]:
    try:
        out = subprocess.run(
            [sys.executable, '-m', 'pip', '--version'],
            capture_output=True, text=True, timeout=10)
    except (FileNotFoundError, subprocess.TimeoutExpired):
        return None
    if out.returncode != 0:
        return None
    parts = out.stdout.split()
    if len(parts) >= 2 and parts[0].lower() == 'pip':
        return parts[1]
    return None


def get_python_pkg_version(pkg: str) -> Optional[str]:
    try:
        return importlib.metadata.version(pkg)
    except importlib.metadata.PackageNotFoundError:
        return None


# ============================================================================
# 检查逻辑
# ============================================================================

def severity(entry: dict, is_optional: bool) -> str:
    """返回该条目失败时的严重级别：err / warn。

    - 必需依赖：err
    - 可选依赖且 when=cov（lcov）：err（--cov 路径必须依赖它）
    - 其它可选依赖（ccache 等）：warn
    """
    if not is_optional:
        return 'err'
    if entry.get('when') == 'cov':
        return 'err'
    return 'warn'


def evaluate(recv: Receiver, entry: dict, kind: str, is_optional: bool) -> None:
    """检查单个依赖条目。"""
    pkg = entry['pkg']
    constraint = entry.get('version', '')
    name = entry.get('display', pkg)

    if kind == 'apt':
        installed = get_apt_version(pkg)
    else:
        detect = entry.get('detect', '')
        if detect == 'interpreter' or pkg == 'python3':
            installed = get_python_interpreter_version()
        elif pkg == 'pip':
            installed = get_pip_version()
        else:
            installed = get_python_pkg_version(pkg)

    if installed is None:
        msg = f'{kind} 依赖 {name} 未安装'
    elif constraint and not check_build_dep(installed, constraint):
        msg = f'{kind} 依赖 {name} 版本不满足：要求 {constraint}，实际 {installed}'
    else:
        return

    install = entry.get('install')
    if install:
        msg = f'{msg}，请执行：{install}'

    if severity(entry, is_optional) == 'err':
        recv.err_msgs.append(msg)
    else:
        recv.warn_msgs.append(msg)


def main() -> bool:
    parser = argparse.ArgumentParser(description='检查构建依赖（apt/python 包版本）')
    parser.add_argument('--cov', action='store_true', help='开启 lcov 检查（--cov 路径）')
    parser.add_argument('--ccache', action='store_true', help='开启 ccache 检查（--ccache 路径）')
    args = parser.parse_args()
    flags = {'cov': args.cov, 'ccache': args.ccache}

    logging.basicConfig(format='%(levelname)s: %(message)s')

    deps_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'build_deps.json')
    try:
        with open(deps_path, encoding='utf-8') as f:
            deps = json.load(f)
    except (OSError, json.JSONDecodeError) as e:
        logging.error(f'无法加载依赖声明文件 {deps_path}: {e}')
        return False

    recv = Receiver([], [])

    # apt 包检查（无 dpkg-query 时整体跳过并告警，避免在非 Debian/Ubuntu 系统误报）
    if not dpkg_available():
        recv.warn_msgs.append('未找到 dpkg-query，跳过 apt 包版本检查（当前系统可能非 Debian/Ubuntu）')
    else:
        for e in deps.get('required', {}).get('apt', []):
            evaluate(recv, e, 'apt', is_optional=False)
        for e in deps.get('optional', {}).get('apt', []):
            when = e.get('when')
            if when is None or not flags.get(when, False):
                continue
            evaluate(recv, e, 'apt', is_optional=True)

    # python 包检查
    for e in deps.get('required', {}).get('python', []):
        evaluate(recv, e, 'python', is_optional=False)
    for e in deps.get('optional', {}).get('python', []):
        when = e.get('when')
        if when is None or not flags.get(when, False):
            continue
        evaluate(recv, e, 'python', is_optional=True)

    for msg in recv.warn_msgs:
        logging.warning(msg)
    for msg in recv.err_msgs:
        logging.error(msg)

    return len(recv.err_msgs) == 0


if __name__ == '__main__':
    sys.exit(0 if main() else 1)
