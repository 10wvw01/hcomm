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
import time
import os
import logging
from datetime import datetime

from json_info import *

log_dir = f"./logs/{datetime.now().strftime('%Y-%m-%d %H:%M:%S')}"
enable_logger = False
def setup_logger(host_path, host_name):
    """为每个主机设置独立的logger"""
    if not enable_logger:
        return
    # 创建logger
    logger = logging.getLogger(host_path)
    logger.setLevel(logging.INFO)
    
    # 避免重复添加handler
    if not logger.handlers:
        # 创建文件handler
        log_file = os.path.join(log_dir, f"{host_path}.log")
        file_handler = logging.FileHandler(log_file, encoding='utf-8')
        file_handler.setLevel(logging.INFO)
        
        # # 创建控制台handler（保留原有控制台输出）
        # console_handler = logging.StreamHandler()
        # console_handler.setLevel(logging.INFO)
        
        # 创建formatter
        formatter = logging.Formatter(
            '%(asctime)s - %(name)s - %(levelname)s - %(message)s',
            datefmt='%Y-%m-%d %H:%M:%S'
        )
        file_handler.setFormatter(formatter)
        # console_handler.setFormatter(formatter)
        
        # 添加handler到logger
        logger.addHandler(file_handler)
        # logger.addHandler(console_handler)
    
    return logger


def exec_commands(
    commands, client, logger=None, print_cmd=True, host=None, user=None, pswd=None, su_pswd=None
):
    if isinstance(commands, str):
        commands = [commands]

    for i, cmd in enumerate(commands):
        original_cmd = cmd.replace("\n", "")[:1000]
        if print_cmd:
            if len(commands) > 1:
                cmd_display = f"[{i}][{original_cmd}]"
            else:
                cmd_display = f"[{original_cmd}]"
            
            print(f"\033[34m{cmd_display}\033[0m")
        
        # 打印后替换sudo为密码,保证安全
        cmd = sudo_cmd(cmd, pswd)
        cmd = su_cmd(cmd, su_pswd) 

        stdin, stdout, stderr = client.exec_command(cmd)
        output_lines = []
        
        # 使用非阻塞方式输出
        while not stdout.channel.exit_status_ready():
            if stdout.channel.recv_ready():
                data = stdout.channel.recv(1024).decode()
                print(data, end="")
                output_lines.append(data)
            time.sleep(0.1)  # 避免CPU占用过高

        # 检查是否有剩余输出
        remaining_output = stdout.channel.recv(4096).decode()
        if remaining_output:
            print(remaining_output, end="")
            output_lines.append(remaining_output)

        # 记录命令输出到日志
        if logger and output_lines:
            full_output = ''.join(output_lines)
            if full_output.strip():  # 只记录非空输出
                logger.info(f"output:\n{full_output}")

        err = stderr.read()
        if err:
            error_msg = err.decode()
            print(f"\033[31m[Error] {error_msg}\033[0m", end="")
            if logger:
                logger.error(f"Error:\n{error_msg}")


def re_exec(
    before_cmd=None,
    after_cmd=None,
    host_cmd=None,
    child_dict=control_topo,
    transport: paramiko.Transport = None,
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
        this_host_ip = clean_ip(this_host_name)
        first_user = True
        
        # 创建主机路径字符串用于日志
        host_path = ('[' + ','.join(path) + ']->' if path else '') + this_host_name
        logger = setup_logger(host_path, this_host_name)
        
        for user, pswd in host_to_user_pair[this_host_name].items():
            client = paramiko.SSHClient()
            client.set_missing_host_key_policy(paramiko.AutoAddPolicy())
            
            try:
                if transport is None:
                    client.connect(
                        this_host_ip, username=user, password=pswd, timeout=default_timeout
                    )
                else:
                    channel = transport.open_channel(
                        "direct-tcpip",
                        (this_host_ip, default_ssh_port),
                        ("", 0),
                        timeout=default_timeout,
                    )
                    client.connect(
                        this_host_ip,
                        username=user,
                        password=pswd,
                        sock=channel,
                        timeout=default_timeout,
                    )
                print(f"\033[33m{host_path}\033[0m")
                
                if before_cmd:
                    abs_before_cmd = [make_cmd_abs(cmd, user) for cmd in before_cmd]
                    exec_commands(
                        abs_before_cmd,
                        client,
                        logger=logger,
                        pswd=pswd,
                        su_pswd=host_to_su_pswd[this_host_name],
                    )
                
                if this_child_dict:
                    if host_cmd:
                        abs_host_cmd = [make_cmd_abs(cmd, user) for cmd in host_cmd]
                        exec_commands(
                            abs_host_cmd,
                            client,
                            logger=logger,
                            pswd=pswd,
                            su_pswd=host_to_su_pswd[this_host_name],
                        )
                    if first_user:
                        first_user = False
                        next_transport = client.get_transport()
                        path.append(this_host_name)
                        re_exec(
                            before_cmd,
                            after_cmd,
                            host_cmd,
                            this_child_dict,
                            next_transport,
                            path=path,
                        )
                        path.pop()
                        next_transport.close()
                
                if after_cmd:
                    abs_after_cmd = [make_cmd_abs(cmd, user) for cmd in after_cmd]
                    exec_commands(
                        abs_after_cmd,
                        client,
                        logger=logger,
                        pswd=pswd,
                        su_pswd=host_to_su_pswd[this_host_name],
                    )
                
                    
            except Exception as e:
                print(f"\033[31m[Error] {str(e)}\033[0m")
            finally:
                client.close()
        
        # 清理logger的handler，避免重复记录
        if logger:
            for handler in logger.handlers[:]:
                handler.close()
                logger.removeHandler(handler)


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser("python exec_cmd.py")

    parser.add_argument(
        "commands",
        nargs="*",
        default=["whoami", "ls ./"],
        help="commands to execuate for all topo",
    )
    
    parser.add_argument(
        "--enable_logger",
        "-l",
        required=False,
        default=False,
        action="store_true",
        help="enable logger",
    )

    args = parser.parse_args()

    commands = args.commands
    enable_logger = args.enable_logger

    # 创建基础日志目录
    if enable_logger:
        os.makedirs(log_dir, exist_ok=True)
        print(f"log will saved in: {log_dir}")
    
    re_exec(commands)