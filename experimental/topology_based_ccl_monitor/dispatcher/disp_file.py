# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

import paramiko
import os

import json_info as cfg


def disp_file(
    from_path,
    to_path,
    child_dict=None,
    transport: paramiko.Transport = None,  # 这行以及之后的参数仅用于递归
    path: list = None,
):
    cfg.ensure_config_loaded()
    if path is None:
        path = []
    if child_dict is None:
        child_dict = cfg.control_topo
    if child_dict is None:
        return
    if isinstance(child_dict, str):
        if len(child_dict) == 0:
            return
        child_dict = [child_dict]
    if isinstance(child_dict, list):
        if len(child_dict) == 0:
            return
        child_dict = {host: None for host in child_dict}  # child_dict should be a dict
    for this_host_name, this_child_dict in child_dict.items():
        this_host_ip = cfg.clean_ip(this_host_name)
        first_user = True
        for user, pswd in cfg.host_to_user_pair[this_host_name].items():
            client = paramiko.SSHClient()
            cfg.setup_ssh_host_key_policy(client)
            if transport is None:
                client.connect(
                    this_host_ip, username=user, password=pswd, timeout=cfg.default_timeout
                )
            else:
                channel = transport.open_channel(
                    "direct-tcpip",
                    (this_host_ip, cfg.default_ssh_port),
                    ("", 0),
                    timeout=cfg.default_timeout,
                )
                client.connect(
                    this_host_ip,
                    username=user,
                    password=pswd,
                    sock=channel,
                    timeout=cfg.default_timeout,
                )
            print(f"\033[33m[{','.join(path)}]->{this_host_name}\033[0m")

            if from_path.startswith("~"):
                local_user = os.popen("whoami").read().strip()
                from_path = from_path.replace(
                    "~", f"/home/{local_user}" if local_user != "root" else "/root"
                )
            this_to_path = to_path
            if this_to_path.startswith("~"):
                this_to_path = this_to_path.replace(
                    "~", f"/home/{user}" if user != "root" else "/root"
                )
            print(f"{from_path} -> {this_to_path}")
            to_folder = this_to_path[: this_to_path.rfind("/")]
            stdin, stdout, stderr = client.exec_command(f"mkdir -p {to_folder}")
            stdout.channel.recv_exit_status()  # 等待命令完成
            with client.open_sftp() as sftp:
                sftp.put(from_path, this_to_path)
                sftp.chmod(this_to_path, os.stat(from_path).st_mode)
            if this_child_dict:
                if first_user:
                    first_user = False
                    next_transport = client.get_transport()
                    path.append(this_host_name)
                    try:
                        disp_file(
                            from_path, to_path, this_child_dict, next_transport, path=path
                        )
                    finally:
                        path.pop()
                        next_transport.close()
            client.close()


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser("python disp_file.py")

    parser.add_argument(
        "from_path",
        nargs="?",
        default="./README.md",
        help="from_path",
    )

    parser.add_argument(
        "to_path",
        nargs="?",
        default="./bin/",
        help="from_path",
    )
    parser.add_argument(
        "--file",
        "-f",
        default=None,
        help="control json file",
    )

    args = parser.parse_args()
    cfg.load_config(args.file)

    from_fpath = args.from_path
    to_fpath = args.to_path

    if to_fpath[-1] == "/":
        to_fpath += from_fpath.split("/")[-1]

    # if from_fpath.startswith('.'):
    #     from_fpath = os.path.join(os.getcwd(), from_fpath[1:])
    if to_fpath.startswith("."):
        cfg.ensure_config_loaded()
        to_fpath = cfg.to_path + to_fpath[1:]

    disp_file(from_fpath, to_fpath)
