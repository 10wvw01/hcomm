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

"""依据 scripts/build_deps.json 自动填充 docs/zh/build/build.md 中
BUILD_DEPS_BEGIN / BUILD_DEPS_END 标记之间的依赖表格。

修改 build_deps.json 后执行：
    python3 scripts/gen_build_deps_doc.py
"""

import json
import os
import sys

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEPS_JSON = os.path.join(REPO_ROOT, 'scripts', 'build_deps.json')
BUILD_MD = os.path.join(REPO_ROOT, 'docs', 'zh', 'build', 'build.md')
BEGIN = '<!-- BUILD_DEPS_BEGIN -->'
END = '<!-- BUILD_DEPS_END -->'


def fmt_constraint(ver: str) -> str:
    """将约束字符串渲染为人类可读形式。"""
    if not ver:
        return ''
    parts = [p.strip() for p in ver.split(',') if p.strip()]
    if len(parts) == 2 and parts[0].startswith('>=') and parts[1].startswith('<='):
        return f'{parts[0][2:]}~{parts[1][2:]}'
    if len(parts) == 2 and parts[0].startswith('>=') and parts[1].startswith('<'):
        return f'{parts[0][2:]}~{parts[1][1:]}（不含）'
    p = parts[0]
    if p.startswith('>='):
        return f'>= {p[2:]}'
    if p.startswith('<='):
        return f'<= {p[2:]}'
    if p.startswith('>'):
        return f'> {p[1:]}'
    if p.startswith('<'):
        return f'< {p[1:]}'
    if p.startswith('='):
        return p[1:]
    return p


def build_table(deps: dict) -> str:
    rows = []
    seen = set()

    def add(entries, optional):
        for e in entries:
            name = e.get('display', e['pkg'])
            note = e.get('note', '')
            ver_col = '（可选）' if optional else fmt_constraint(e.get('version', ''))
            key = (name, ver_col, note)
            if key in seen:
                continue
            seen.add(key)
            rows.append((name, ver_col, note))

    # 顺序与原 build.md 保持一致：python 工具 -> apt 工具 -> 可选
    add(deps.get('required', {}).get('python', []), optional=False)
    add(deps.get('required', {}).get('apt', []), optional=False)
    add(deps.get('optional', {}).get('python', []), optional=True)
    add(deps.get('optional', {}).get('apt', []), optional=True)

    lines = [
        '| 依赖 | 版本要求 | 说明 |',
        '| --- | --- | --- |',
    ]
    for name, ver, note in rows:
        lines.append(f'| {name} | {ver} | {note} |')
    return '\n'.join(lines)


def main() -> bool:
    try:
        with open(DEPS_JSON, encoding='utf-8') as f:
            deps = json.load(f)
    except (OSError, json.JSONDecodeError) as e:
        print(f'错误：无法加载 {DEPS_JSON}: {e}', file=sys.stderr)
        return False

    table = build_table(deps)

    try:
        with open(BUILD_MD, encoding='utf-8') as f:
            content = f.read()
    except OSError as e:
        print(f'错误：无法读取 {BUILD_MD}: {e}', file=sys.stderr)
        return False

    begin_idx = content.find(BEGIN)
    end_idx = content.find(END)
    if begin_idx == -1 or end_idx == -1 or end_idx < begin_idx:
        print(f'错误：在 {BUILD_MD} 中未找到 {BEGIN} / {END} 标记', file=sys.stderr)
        return False

    new_block = (
        f'{BEGIN}\n'
        f'<!-- 由 scripts/gen_build_deps_doc.py 基于 scripts/build_deps.json 自动生成，请勿手动修改 -->\n'
        f'{table}\n'
        f'{END}'
    )
    new_content = content[:begin_idx] + new_block + content[end_idx + len(END):]

    with open(BUILD_MD, 'w', encoding='utf-8') as f:
        f.write(new_content)
    print(f'已更新 {BUILD_MD}')
    return True


if __name__ == '__main__':
    sys.exit(0 if main() else 1)
