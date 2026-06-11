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

"""检查系统依赖。"""

import argparse
import logging
import os
import re
import subprocess
import sys
from typing import Dict, List, NamedTuple, Optional

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from check_build_dependencies import Receiver, check_build_dep


class VersionResult(NamedTuple):
    """版本检测结果。"""
    version: Optional[str]
    is_error: bool
    message: Optional[str]


def load_system_deps(config_path: str) -> Dict:
    """从YAML配置文件加载系统依赖。"""
    import yaml
    with open(config_path, encoding='utf-8') as f:
        config = yaml.safe_load(f)
    return config['system_dependencies']


def get_system_version(display_name: str, version_cmd: str, version_pattern: str,
                       version_line_hint: Optional[str] = None) -> VersionResult:
    """获取系统包版本。"""
    try:
        result = subprocess.run(version_cmd, shell=True, capture_output=True, text=True, timeout=10)
    except (subprocess.TimeoutExpired, OSError) as e:
        return VersionResult(None, True, f'Failed to execute "{version_cmd}": {e}')

    if result.returncode != 0:
        return VersionResult(None, False, None)

    output = result.stdout.strip() or result.stderr.strip()
    if not output:
        return VersionResult(None, False, None)

    search_text = output
    if version_line_hint:
        hint_lines = [line for line in output.splitlines() if version_line_hint in line]
        if hint_lines:
            search_text = hint_lines[0]
        else:
            search_text = output

    match = re.search(version_pattern, search_text)
    if match:
        return VersionResult(match.group(1), False, None)

    return VersionResult(None, True,
                         f'{display_name} version output "{output}" '
                         f'does not match pattern "{version_pattern}".')


def build_dep_spec(min_version: Optional[str], max_version: Optional[str]) -> str:
    """构建依赖规格字符串，用于check_build_dep。"""
    def resolve_x(version: str) -> str:
        if version.endswith('.x'):
            return version.replace('.x', '.999')
        return version

    parts = []
    if min_version:
        parts.append(f'>={resolve_x(min_version)}')
    if max_version:
        parts.append(f'<={resolve_x(max_version)}')
    return ','.join(parts)


def format_dep_display(min_version: Optional[str], max_version: Optional[str]) -> str:
    """格式化依赖显示字符串。"""
    if min_version and max_version:
        return f'{min_version} 至 {max_version}'
    if min_version:
        return f'>= {min_version}'
    if max_version:
        return f'>= {max_version}'
    return ''


def check_system_deps(recv: Receiver, config_path: str):
    """检查系统依赖。"""
    deps = load_system_deps(config_path)

    for name, info in deps.items():
        display_name = info.get('display_name', name)
        optional = info.get('optional', False)
        min_version = info.get('min_version')
        max_version = info.get('max_version')
        version_cmd = info['version_cmd']
        version_pattern = info['version_pattern']
        version_line_hint = info.get('version_line_hint')

        vr = get_system_version(display_name, version_cmd, version_pattern, version_line_hint)

        if vr.is_error:
            recv.err_msgs.append(
                f'Check system dependency error! {vr.message}'
            )
            continue

        if vr.version is None:
            if optional:
                logging.info(f'{display_name} is not installed (optional, skipped).')
                continue
            recv.err_msgs.append(
                f'Check system dependency failed! '
                f'Required package \'{display_name}\' is not installed.'
            )
            continue

        dep_spec = build_dep_spec(min_version, max_version)
        if not dep_spec:
            continue

        try:
            if not check_build_dep(vr.version, dep_spec):
                recv.err_msgs.append(
                    f'Check system dependency failed! '
                    f'Required {display_name} version is {format_dep_display(min_version, max_version)}, '
                    f'but {display_name} version is {vr.version}.'
                )
        except ValueError:
            recv.err_msgs.append(
                f'Check system dependency error! version is {vr.version}, dep_spec is {dep_spec}.'
            )


def main():
    """主流程。"""
    parser = argparse.ArgumentParser()
    parser.add_argument('config_path', help='Path to system_deps.yaml config file.')
    args = parser.parse_args()

    logging.basicConfig(format=f'{os.path.basename(__file__)}: %(levelname)s: %(message)s')

    if not os.path.isfile(args.config_path):
        logging.error(f'Config file {args.config_path} does not exist!')
        return False

    recv = Receiver([], [])
    check_system_deps(recv, args.config_path)

    if recv.warn_msgs:
        for warn_msg in recv.warn_msgs:
            logging.warning(warn_msg)

    if recv.err_msgs:
        for err_msg in recv.err_msgs:
            logging.error(err_msg)
        return False

    return True


if __name__ == '__main__':
    if not main():
        sys.exit(1)