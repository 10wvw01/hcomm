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
import shlex
import paramiko
from types import SimpleNamespace

DEFAULT_INFO_JSON = "./control_json/910b2_info.json"
CONFIG_ENV = "DISP_PROBE_CONFIG"

info_json = None
all_info = {}
deploy_info = {}
default_ssh_port = 22
default_timeout = 5
host_to_user_pair = {}
host_to_su_pswd = {}
host_to_key_filename = {}
control_topo = []
controller_ip = None
controller_user = None
controller_pswd = ""
controller = {}
to_path = ""
from_path = ""
abs_to_path = ""
abs_from_path = ""
_loaded_config_path = None


def normalize_host_entries(raw_hosts):
    normalized_user_pair = {}
    normalized_su_pswd = {}
    normalized_key_filename = {}
    for host, entry in raw_hosts.items():
        if not isinstance(entry, dict):
            raise ValueError(f"deploy.host_to_user_pair.{host} must be object")

        if "User" in entry or "Password" in entry or "key_filename" in entry:
            user = entry.get("User", "root")
            password = entry.get("Password", "")
            normalized_user_pair[host] = {user: password}
            normalized_su_pswd[host] = entry.get("su_password", password)
            key_filename = entry.get("key_filename", "")
            if key_filename:
                normalized_key_filename[host] = {user: key_filename}
        else:
            normalized_user_pair[host] = entry
    return normalized_user_pair, normalized_su_pswd, normalized_key_filename


def load_config(path=None):
    global info_json, all_info, deploy_info
    global default_ssh_port, default_timeout
    global host_to_user_pair, host_to_su_pswd, host_to_key_filename, control_topo
    global controller_ip, controller_user, controller_pswd, controller
    global to_path, from_path, abs_to_path, abs_from_path, _loaded_config_path

    path = path or os.environ.get(CONFIG_ENV, DEFAULT_INFO_JSON)
    try:
        info_stat = os.stat(path)
        if info_stat.st_mode & 0o077:
            print(
                f"[security][warning] {path} is readable or writable by group/others; "
                f"run: chmod 600 {path}",
                file=sys.stderr,
            )
        with open(path, "r") as f:
            loaded_all_info = json.load(f)
        loaded_deploy_info = loaded_all_info.get("deploy", {})

        def config_get(key, default=None, required=False):
            if key in loaded_deploy_info:
                return loaded_deploy_info[key]
            if required:
                raise KeyError(f"deploy.{key}")
            return default

        loaded_default_ssh_port = config_get("default_ssh_port", 22)
        loaded_default_timeout = config_get("default_timeout", 5)
        raw_host_to_user_pair = config_get("host_to_user_pair", required=True)
        (
            loaded_host_to_user_pair,
            loaded_host_to_su_pswd,
            loaded_host_to_key_filename,
        ) = normalize_host_entries(raw_host_to_user_pair)

        if "hosts_to_user_pair" in loaded_deploy_info:
            hosts_to_user_pair = config_get("hosts_to_user_pair")
            for item in hosts_to_user_pair:
                keys = item["hosts"]
                value = item["user_pair"]
                for key in keys:
                    extra_user_pair, extra_su_pswd, extra_key_filename = normalize_host_entries({key: value})
                    loaded_host_to_user_pair.update(extra_user_pair)
                    loaded_host_to_su_pswd.update(extra_su_pswd)
                    loaded_host_to_key_filename.update(extra_key_filename)

        loaded_control_topo = config_get("control_topo", [])
        loaded_control_topo = (
            list(loaded_host_to_user_pair.keys())
            if loaded_control_topo is None or len(loaded_control_topo) == 0
            else loaded_control_topo
        )

        loaded_controller = config_get("controller", {})
        loaded_controller_ip = None if not loaded_controller else next(iter(loaded_controller))
        loaded_controller_ip = (
            next(iter(loaded_host_to_user_pair))
            if loaded_controller_ip is None or len(loaded_controller_ip) == 0
            else loaded_controller_ip
        )
        loaded_controller_user = (
            next(iter(loaded_host_to_user_pair[loaded_controller_ip]))
            if loaded_controller_ip not in loaded_controller or len(loaded_controller[loaded_controller_ip]) == 0
            else loaded_controller[loaded_controller_ip]
        )
        loaded_controller_pswd = loaded_host_to_user_pair[loaded_controller_ip][loaded_controller_user]
        loaded_controller = {loaded_controller_ip: loaded_controller_user}

        loaded_host_to_su_pswd.update(config_get("host_to_su_pswd", {}))
        loaded_host_to_key_filename.update(config_get("host_to_key_filename", {}))
        for _host, _pairs in loaded_host_to_user_pair.items():
            if _host not in loaded_host_to_su_pswd or len(loaded_host_to_su_pswd[_host]) == 0:
                loaded_host_to_su_pswd[_host] = next(iter(_pairs.values()))

        loaded_to_path = config_get("to_path", required=True)
        loaded_from_path = config_get("from_path", required=True)
        loaded_abs_to_path = loaded_to_path.replace(
            "~", f"/home/{loaded_controller_user}" if loaded_controller_user != "root" else "/root"
        )
        local_user = os.popen("whoami").read().strip()
        loaded_abs_from_path = loaded_from_path.replace(
            "~", f"/home/{local_user}" if local_user != "root" else "/root"
        )
    except Exception as e:
        raise RuntimeError(f"解析json文件错误: {e}") from e

    info_json = path
    all_info = loaded_all_info
    deploy_info = loaded_deploy_info
    default_ssh_port = loaded_default_ssh_port
    default_timeout = loaded_default_timeout
    host_to_user_pair = loaded_host_to_user_pair
    host_to_su_pswd = loaded_host_to_su_pswd
    host_to_key_filename = loaded_host_to_key_filename
    control_topo = loaded_control_topo
    controller_ip = loaded_controller_ip
    controller_user = loaded_controller_user
    controller_pswd = loaded_controller_pswd
    controller = loaded_controller
    to_path = loaded_to_path
    from_path = loaded_from_path
    abs_to_path = loaded_abs_to_path
    abs_from_path = loaded_abs_from_path
    _loaded_config_path = path
    return SimpleNamespace(
        info_json=info_json,
        all_info=all_info,
        deploy_info=deploy_info,
        default_ssh_port=default_ssh_port,
        default_timeout=default_timeout,
        host_to_user_pair=host_to_user_pair,
        host_to_su_pswd=host_to_su_pswd,
        host_to_key_filename=host_to_key_filename,
        control_topo=control_topo,
        controller_ip=controller_ip,
        controller_user=controller_user,
        controller_pswd=controller_pswd,
        controller=controller,
        to_path=to_path,
        from_path=from_path,
        abs_to_path=abs_to_path,
        abs_from_path=abs_from_path,
    )


def ensure_config_loaded(path=None):
    expected_path = path or os.environ.get(CONFIG_ENV, DEFAULT_INFO_JSON)
    if _loaded_config_path != expected_path:
        return load_config(expected_path)
    return SimpleNamespace(**{name: globals()[name] for name in (
        "info_json", "all_info", "deploy_info", "default_ssh_port", "default_timeout",
        "host_to_user_pair", "host_to_su_pswd", "host_to_key_filename", "control_topo",
        "controller_ip", "controller_user", "controller_pswd", "controller",
        "to_path", "from_path", "abs_to_path", "abs_from_path"
    )})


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
                new_cmd = f"sudo -S -p '' {' '.join(parts[1:])}"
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
                new_cmd = f"su - root -c {shlex.quote(su_command)}"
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
    ensure_config_loaded()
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

def setup_ssh_host_key_policy(client):
    client.load_system_host_keys()
    known_hosts = os.path.expanduser("~/.ssh/known_hosts")
    if os.path.exists(known_hosts):
        client.load_host_keys(known_hosts)
    if os.environ.get("DISP_PROBE_SSH_AUTO_ADD_HOST_KEY") == "1":
        client.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    else:
        client.set_missing_host_key_policy(paramiko.RejectPolicy())

def connect_ssh_client(client, host_ip, host_name, user, pswd, sock=None):
    ensure_config_loaded()
    setup_ssh_host_key_policy(client)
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
    ensure_config_loaded()
    project_abs_path = to_path.replace('~/', ('/root' if user == "root" else '/home/' + user) + '/') + '/'
    return cmd.replace('./', project_abs_path)


if __name__ == "__main__":
    load_config()
    print(sudo_cmd("whoami && sudo whoami && whoami", controller_pswd))
    print(su_cmd("whoami && su 'whoami && whoami' && su whoami", controller_pswd))
