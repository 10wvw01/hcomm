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

"""从system_deps.yaml生成build.md中的前置依赖列表。"""

import argparse
import os
import sys

import yaml


MARKER_START = '<!-- SYSTEM_DEPS_START -->'
MARKER_END = '<!-- SYSTEM_DEPS_END -->'


def load_system_deps(config_path: str) -> dict:
    """从YAML配置文件加载系统依赖。"""
    with open(config_path, encoding='utf-8') as f:
        config = yaml.safe_load(f)
    return config['system_dependencies']


def generate_dep_line(name: str, info: dict) -> str:
    """根据YAML信息生成单行依赖描述。"""
    display_name = info.get('display_name', name)
    min_version = info.get('min_version')
    max_version = info.get('max_version')
    optional = info.get('optional', False)
    note = info.get('note')

    if min_version and max_version:
        line = f'- {display_name} : {min_version} ~ {max_version}'
    elif min_version:
        line = f'- {display_name} >= {min_version}'
    elif optional:
        line = f'- {display_name}'
    else:
        line = f'- {display_name}'

    annotations = []
    if note:
        annotations.append(note)
    elif optional:
        annotations.append('可选')

    if annotations:
        line += '（' + '，'.join(annotations) + '）'

    return line


def generate_deps_lines(deps: dict) -> list:
    """生成所有依赖行。"""
    lines = []
    for name, info in deps.items():
        lines.append(generate_dep_line(name, info))
    return lines


def update_build_md(md_path: str, deps_lines: list):
    """更新build.md中标记区域的内容。"""
    with open(md_path, encoding='utf-8') as f:
        content = f.read()

    start_idx = content.find(MARKER_START)
    end_idx = content.find(MARKER_END)

    if start_idx == -1 or end_idx == -1:
        print(f'Error: Markers not found in {md_path}. '
              f'Please add {MARKER_START} and {MARKER_END} to the file.')
        sys.exit(1)

    new_content = MARKER_START + '\n'
    new_content += '\n'.join(deps_lines) + '\n'
    new_content += MARKER_END

    updated = content[:start_idx] + new_content + content[end_idx + len(MARKER_END):]

    with open(md_path, encoding='utf-8', mode='w') as f:
        f.write(updated)

    print(f'Updated {md_path} with {len(deps_lines)} dependency items.')


def main():
    """主流程。"""
    parser = argparse.ArgumentParser()
    parser.add_argument('--config', default=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                         '..', 'externel_depends', 'system_deps.yaml'),
                        help='Path to system_deps.yaml config file.')
    parser.add_argument('--md', default=os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                      '..', 'docs', 'zh', 'build', 'build.md'),
                        help='Path to build.md file to update.')
    args = parser.parse_args()

    deps = load_system_deps(args.config)
    deps_lines = generate_deps_lines(deps)
    update_build_md(args.md, deps_lines)


if __name__ == '__main__':
    main()