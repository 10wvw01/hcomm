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
from scp import SCPClient  # 需要额外安装 scp 模块
from json_info import *


def disp_file_scp(
    from_path,
    to_path,
    child_dict=control_topo,
    transport: paramiko.Transport = None,  # 这行以及之后的参数仅用于递归
    path: list = [],
):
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
        if this_host_name not in host_to_user_pair:
            continue
        this_host_ip = clean_ip(this_host_name)
        first_user = True
        for user, pswd in host_to_user_pair[this_host_name].items():
            client = paramiko.SSHClient()
            client.set_missing_host_key_policy(paramiko.AutoAddPolicy())
            if transport is None:
                connect_ssh_client(client, this_host_ip, this_host_name, user, pswd)
            else:
                channel = transport.open_channel(
                    "direct-tcpip",
                    (this_host_ip, default_ssh_port),
                    ("", 0),
                    timeout=default_timeout,
                )
                connect_ssh_client(client, this_host_ip, this_host_name, user, pswd, sock=channel)
            print(f"\033[33m[{','.join(path)}]->{this_host_name}\033[0m")

            print(f"{from_path} -> {to_path}")
            to_folder = to_path[: to_path.rfind("/")]
            stdin, stdout, stderr = client.exec_command(f"mkdir -p {to_folder}")
            stdout.channel.recv_exit_status()  # 等待命令完成
            with SCPClient(client.get_transport()) as scp:
                scp.put(from_path, to_path)
            if this_child_dict:
                if first_user:
                    with client.get_transport() as next_transport:
                        first_user = False
                        path.append(this_host_name)
                        disp_file_scp(
                            from_path,
                            to_path,
                            this_child_dict,
                            next_transport,
                            path=path,
                        )
                        path.pop()
            client.close()


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser("python disp_file_scp.py")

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

    args = parser.parse_args()

    from_fpath = args.from_path
    to_fpath = args.to_path

    if to_fpath[-1] == "/":
        to_fpath += from_fpath.split("/")[-1]

    # if from_fpath.startswith('.'):
    #     from_fpath = os.path.join(os.getcwd(), from_fpath[1:])
    if to_fpath.startswith("."):
        to_fpath = to_path + to_fpath[1:]

    disp_file_scp(from_fpath, to_fpath)
