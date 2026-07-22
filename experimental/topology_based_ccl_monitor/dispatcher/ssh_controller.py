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

from exec_cmd import exec_commands


def ssh_controller(commands, host, user, pswd, default_timeout=5):
    client = paramiko.SSHClient()
    client.set_missing_host_key_policy(paramiko.AutoAddPolicy())
    client.connect(host, username=user, password=pswd, timeout=default_timeout)

    exec_commands(commands, client, pswd=pswd, su_pswd=host_to_su_pswd[host])

    client.close()


if __name__ == "__main__":
    import argparse
    from json_info import *

    parser = argparse.ArgumentParser("python ssh_controller.py")
    parser.add_argument(
        "commands",
        nargs="*",
        default=["sudo ls -l", "pwd", 'for i in {1..5}; do echo "test";sleep 1;\ndone'],
        help="command to execute",
    )
    parser.add_argument(
        "--exec_dir",
        "-d",
        type=str,
        default=to_path,
        help="directory to execute commands",
    )
    parser.add_argument(
        "--controller", "-c", type=str, default=controller_ip, help="controller ip"
    )

    args = parser.parse_args()
    commands = args.commands
    exec_dir = args.exec_dir
    host = args.controller
    user = next(iter(host_to_user_pair[host]))
    pswd = host_to_user_pair[host][user]

    if exec_dir and len(exec_dir) > 0:
        commands = [f"cd {exec_dir} && {cmd}" for cmd in commands]

    ssh_controller(commands, host, user, pswd, default_timeout=default_timeout)
