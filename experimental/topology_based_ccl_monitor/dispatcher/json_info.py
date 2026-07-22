# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

import json
import sys, os
import re

info_json = "./control_json/910b2_info.json"
try:
    with open(info_json, "r") as f:
        all_info = json.load(f)
    # deploye 兼容入口已关闭；部署配置只从 deploy 读取。
    # deploy_info = all_info.get("deploy", all_info.get("deploye", {}))
    deploy_info = all_info.get("deploy", {})

    def config_get(key, default=None, required=False):
        if key in deploy_info:
            return deploy_info[key]
        if required:
            raise KeyError(f"deploy.{key}")
        return default

    default_ssh_port = config_get("default_ssh_port", 22)
    default_timeout = config_get("default_timeout", 5)
    if sys.version_info >= (3, 9):  # python3.9以上
        host_to_user_pair: dict[str, dict[str, str]] = config_get("host_to_user_pair", required=True)
    else:  # python3.8及以下,类型注解只能导入Dict
        from typing import Dict

        host_to_user_pair: Dict[str, Dict[str, str]] = config_get("host_to_user_pair", required=True)

    if "hosts_to_user_pair" in deploy_info:
        hosts_to_user_pair = config_get("hosts_to_user_pair")
        for item in hosts_to_user_pair:
            keys = item["hosts"]
            value = item["user_pair"]
            for key in keys:
                host_to_user_pair[key] = value

    # 如果不填control_topo,则从host_to_user_pair获得平铺的topo
    control_topo = config_get("control_topo", required=True)
    control_topo = (
        list(host_to_user_pair.keys())
        if control_topo is None or len(control_topo) == 0
        else control_topo
    )
    # 当controller默认为host_to_user_pair中第一个ip的第一个用户
    if sys.version_info > (3, 9):
        controller: dict[str, str] = config_get("controller", {})
    else:
        controller: Dict[str, str] = config_get("controller", {})
    controller_ip = None if not controller else next(iter(controller))
    controller_ip = (
        next(iter(host_to_user_pair))
        if controller_ip is None or len(controller_ip) == 0
        else controller_ip
    )
    controller_user = (
        next(iter(host_to_user_pair[controller_ip]))
        if controller_ip not in controller or len(controller[controller_ip]) == 0
        else controller[controller_ip]
    )
    controller_pswd = host_to_user_pair[controller_ip][controller_user]
    controller = {controller_ip: controller_user}
    # su_pswd默认使用host_to_user_pair第一个user的pswd
    host_to_su_pswd = config_get("host_to_su_pswd", {})
    host_to_key_filename = (
        config_get("host_to_key_filename", {})
    )
    for _host, _pairs in host_to_user_pair.items():
        if _host not in host_to_su_pswd or len(host_to_su_pswd[_host]) == 0:
            host_to_su_pswd[_host] = next(iter(_pairs.values()))

    to_path: str = config_get("to_path", required=True)
    from_path: str = config_get("from_path", required=True)
    abs_to_path: str = to_path.replace(
        "~", f"/home/{controller_user}" if controller_user != "root" else "/root"
    )
    local_user = os.popen("whoami").read().strip()
    abs_from_path: str = to_path.replace(
        "~", f"/home/{local_user}" if local_user != "root" else "/root"
    )
except Exception as e:
    print("解析json文件错误")
    print(e)


def ssh_cmd(user, host, cmd, pswd=None):
    # 现在无法合理地使用sshpass,因此pswd传入也没有意义,现在已经转向paramiko
    return f'ssh {user}@{host} "{cmd}"'


# 由于正则表达式难以理解,只需要知道上面的替代关系即可
def split_ignoring_quotes(cmd):
    """分割命令，但忽略引号内的分隔符"""
    tokens = []
    current = []
    in_single_quote = False
    in_double_quote = False
    escape_next = False

    i = 0
    n = len(cmd)
    while i < n:
        char = cmd[i]
        # 处理转义字符
        if char == "\\" and not escape_next:
            escape_next = True
            current.append(char)
            i += 1
            continue
        # 如果在引号内，大部分字符都直接添加
        if (in_single_quote or in_double_quote) and not escape_next:
            if char == "'" and in_single_quote:
                in_single_quote = False
            elif char == '"' and in_double_quote:
                in_double_quote = False
            current.append(char)
            escape_next = False
            i += 1
            continue
        # 不在引号内，检查分隔符
        if not escape_next:
            # 检查单引号
            if char == "'":
                in_single_quote = True
                current.append(char)
            # 检查双引号
            elif char == '"':
                in_double_quote = True
                current.append(char)
            # 检查分隔符（但不在引号内）
            else:
                # 检查各种分隔符
                separators = ["||", "&&", "|", "&", ";"]
                found_separator = None
                for sep in separators:
                    if cmd[i : i + len(sep)] == sep:
                        if sep == "&":
                            prev_char = cmd[i - 1] if i > 0 else ""
                            next_char = cmd[i + 1] if i + 1 < n else ""
                            if prev_char in [">", "<"] or next_char == ">":
                                continue
                        found_separator = sep
                        break
                if found_separator and not in_single_quote and not in_double_quote:
                    # 保存当前token
                    if current:
                        tokens.append("".join(current).strip())
                        current = []
                    # 添加分隔符作为单独的token
                    tokens.append(found_separator)
                    i += len(found_separator)
                    continue
                else:
                    current.append(char)
        else:
            current.append(char)
        escape_next = False
        i += 1
    # 添加最后一个token
    if current:
        tokens.append("".join(current).strip())
    return tokens


def sudo_cmd(cmd, pswd):
    tokens = split_ignoring_quotes(cmd)
    processed_tokens = []
    for i in range(len(tokens)):
        token = tokens[i]
        # 检查是否为分隔符
        if token in ["||", "&&", "|", "&", ";"]:
            processed_tokens.append(token)
        else:
            # 分割命令中的参数（但保持引号内的内容完整）
            parts = []
            current_part = []
            in_quote = False
            quote_char = None
            for char in token:
                if char in ['"', "'"] and not in_quote:
                    in_quote = True
                    quote_char = char
                    current_part.append(char)
                elif char == quote_char and in_quote:
                    in_quote = False
                    current_part.append(char)
                elif char == " " and not in_quote:
                    if current_part:
                        parts.append("".join(current_part))
                        current_part = []
                else:
                    current_part.append(char)
            if current_part:
                parts.append("".join(current_part))
            if parts and parts[0] == "sudo" and len(parts) > 1:
                # 拼接 sudo -S cmd <<< {pswd}
                new_cmd = f"sudo -S {' '.join(parts[1:])} <<< {pswd}"
                processed_tokens.append(new_cmd)
            else:
                processed_tokens.append(token)
    # 拼接最终命令
    return " ".join(processed_tokens)


def su_cmd(cmd, pswd):
    tokens = split_ignoring_quotes(cmd)
    processed_tokens = []
    for i in range(len(tokens)):
        token = tokens[i]
        # 检查是否为分隔符
        if token in ["||", "&&", "|", "&", ";"]:
            processed_tokens.append(token)
        else:
            # 分割命令中的参数（但保持引号内的内容完整）
            parts = []
            current_part = []
            in_quote = False
            quote_char = None
            for char in token:
                if char in ['"', "'"] and not in_quote:
                    in_quote = True
                    quote_char = char
                    current_part.append(char)
                elif char == quote_char and in_quote:
                    in_quote = False
                    current_part.append(char)
                elif char == " " and not in_quote:
                    if current_part:
                        parts.append("".join(current_part))
                        current_part = []
                else:
                    current_part.append(char)
            if current_part:
                parts.append("".join(current_part))
            if parts and parts[0] == "su" and len(parts) > 1:
                # 获取su后面的命令部分
                su_command = " ".join(parts[1:])
                # 拼接 su - root -c 'cmd' <<< pswd
                new_cmd = f"su - root -c {su_command} <<< {pswd}"
                processed_tokens.append(new_cmd)
            else:
                processed_tokens.append(token)
    # 拼接最终命令
    return " ".join(processed_tokens)


def clean_ip(ip):
    if ip == "localhost":
        return ip
    # 匹配 IPv4 地址（允许后面紧跟非数字字符）
    pattern = r"(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)\.(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)\.(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)\.(25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)(?!\d)"

    match = re.search(pattern, ip)
    if match:
        return match.group(0)
    return ""

def get_key_filename(host, user):
    key_filename = ""
    if host in host_to_key_filename:
        key_config = host_to_key_filename[host]
    else:
        key_config = host_to_key_filename.get(clean_ip(host), "")

    if isinstance(key_config, dict):
        key_filename = key_config.get(user, "")
    else:
        key_filename = key_config

    if not key_filename:
        return None

    return key_filename.replace(
        "~", f"/home/{user}" if user != "root" else "/root"
    )

def connect_ssh_client(client, host_ip, host_name, user, pswd, sock=None):
    key_filename = get_key_filename(host_name, user)
    kwargs = {
        "hostname": host_ip,
        "username": user,
        "timeout": default_timeout,
        "allow_agent": True,
        "look_for_keys": True,
    }
    if pswd:
        kwargs["password"] = pswd
    if key_filename:
        kwargs["key_filename"] = key_filename
    if sock is not None:
        kwargs["sock"] = sock
    client.connect(**kwargs)

def make_cmd_abs(cmd, user):
    project_abs_path = to_path.replace('~/', ('/root' if user == "root" else '/home/' + user) + '/') + '/'
    return cmd.replace('./', project_abs_path)


if __name__ == "__main__":
    print(sudo_cmd("whoami && sudo whoami && whoami", controller_pswd))
    print(su_cmd("whoami && su 'whoami && whoami' && su whoami", controller_pswd))
