# -----------------------------------------------------------------------------------------------------------
# Copyright (c) 2026 Huawei Technologies Co., Ltd.
# This program is free software, you can redistribute it and/or modify it under the terms and conditions of
# CANN Open Software License Agreement Version 2.0 (the "License").
# Please refer to the License for details. You may not use this file except in compliance with the License.
# THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
# INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
# See LICENSE in the root of the software repository for the full text of the License.
# -----------------------------------------------------------------------------------------------------------

# exec_realtime_cmd.py:
import paramiko
import time
import threading
import os
import logging
import signal
import sys
from datetime import datetime

import json_info as cfg

log_dir = f"./logs/{datetime.now().strftime('%Y-%m-%d %H:%M:%S')}"
enable_logger = False

# 添加全局执行器实例引用
_executor_instance = None

def signal_handler(sig, frame):
    """处理Ctrl+C信号的函数"""
    print("\n\033[33m接收到Ctrl+C，正在关闭所有连接...\033[0m")
    if _executor_instance:
        _executor_instance.force_close()
    sys.exit(0)

def setup_signal_handler(executor):
    """设置信号处理器"""
    global _executor_instance
    _executor_instance = executor
    signal.signal(signal.SIGINT, signal_handler)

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
        
        # 创建formatter
        formatter = logging.Formatter(
            '%(asctime)s - %(name)s - %(levelname)s - %(message)s',
            datefmt='%Y-%m-%d %H:%M:%S'
        )
        file_handler.setFormatter(formatter)
        
        # 添加handler到logger
        logger.addHandler(file_handler)
    
    return logger


class ParallelSSHExecutor:

    _ipv4_print_len = 15

    def __init__(self):
        self.clients = []  # 存储所有客户端连接
        self.threads = []  # 存储所有线程
        self.lock = threading.Lock()  # 用于同步访问共享资源
        self.completed = False  # 标记所有命令是否执行完成
        self.loggers = {}  # 存储每个主机的logger
        self.force_closing = False  # 标记是否正在强制关闭

    def force_close(self):
        """强制关闭所有连接"""
        self.force_closing = True
        print("\033[33m正在强制关闭所有SSH连接...\033[0m")
        
        # 首先尝试正常关闭所有客户端
        for client in self.clients[::-1]:
            try:
                # 尝试关闭传输层
                transport = client.get_transport()
                if transport and transport.is_active():
                    transport.close()
                client.close()
            except Exception as e:
                pass  # 忽略关闭过程中的异常
        
        # 设置线程超时并强制结束
        for thread in self.threads:
            if thread.is_alive():
                thread.join(timeout=2)  # 等待2秒
        
        # 如果还有存活线程，强制结束程序
        alive_threads = [t for t in self.threads if t.is_alive()]
        if alive_threads:
            print("\033[31m有些线程无法正常结束，强制退出...\033[0m")
            os._exit(1)

    def exec_realtime_commands(
        self,
        commands,
        client,
        logger=None,
        print_cmd=True,
        host=None,
        user=None,
        pswd=None,
        su_pswd=None,
    ):
        try:
            if isinstance(commands, str):
                commands = [commands]

            for i, cmd in enumerate(commands):
                # 检查是否正在强制关闭
                if self.force_closing:
                    return
                    
                original_cmd = cmd.replace("\n", "")[:1000]
                if print_cmd:
                    if len(commands) > 1:
                        cmd_display = f"[{i}][{original_cmd}]"
                    else:
                        cmd_display = f"[{original_cmd}]"
                    
                    print(f"\033[34m{cmd_display}\033[0m")
                if logger:
                    logger.info(f"command: {original_cmd}")
                
                needs_sudo_password = "sudo " in cmd or cmd.strip().startswith("sudo")
                needs_su_password = "su " in cmd or cmd.strip().startswith("su")
                cmd = cfg.sudo_cmd(cmd, pswd)
                cmd = cfg.su_cmd(cmd, su_pswd)

                stdin, stdout, stderr = client.exec_command(cmd)
                if needs_sudo_password and pswd:
                    stdin.write(pswd + "\n")
                    stdin.flush()
                if needs_su_password and su_pswd:
                    stdin.write(su_pswd + "\n")
                    stdin.flush()
                
                # 使用非阻塞方式输出
                output_buffer = ""
                while not stdout.channel.exit_status_ready():
                    # 检查是否正在强制关闭
                    if self.force_closing:
                        return
                        
                    if stdout.channel.recv_ready():
                        data = stdout.channel.recv(1024).decode()
                        # 处理多行输出，每行添加主机IP前缀
                        lines = (output_buffer + data).splitlines(keepends=True)
                        for line in lines[:-1]:
                            print(f"[{host:<{self._ipv4_print_len}}] {line}", end="")
                            if logger:
                                logger.info(line.strip())
                        output_buffer = lines[-1] if lines else ""
                    time.sleep(0.1)  # 避免CPU占用过高

                # 检查是否有剩余输出
                remaining_output = stdout.channel.recv(4096).decode()
                if remaining_output:
                    # 处理剩余输出的多行情况
                    lines = (output_buffer + remaining_output).splitlines(keepends=True)
                    for line in lines:
                        print(f"[{host:<{self._ipv4_print_len}}] {line}", end="")
                        if logger:
                            logger.info(line.strip())
                elif output_buffer:
                    print(f"[{host:<{self._ipv4_print_len}}] {output_buffer}", end="")
                    if logger:
                        logger.info(output_buffer.strip())

                err = stderr.read()
                if err:
                    # 错误输出也添加主机IP前缀
                    error_msg = err.decode()
                    err_lines = error_msg.splitlines()
                    for line in err_lines:
                        print(f"\033[31m[{host:<{self._ipv4_print_len}}] [Error] {line}\033[0m")
                    
                    # 记录错误到日志
                    if logger and error_msg.strip():
                        logger.error(f"Error:\n{error_msg}")

            # 标记当前线程完成
            with self.lock:
                self.completed = True
                
        except Exception as e:
            if not self.force_closing:  # 只有在非强制关闭时才打印错误
                print(f"\033[31m[{host:<{self._ipv4_print_len}}] 执行命令时发生错误: {str(e)}\033[0m")
            if logger and not self.force_closing:
                logger.error(f"执行命令时发生错误: {str(e)}")

    def re_realtime_exec(
        self,
        target_cmd=None,
        child_dict=None,
        transport: paramiko.Transport = None,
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
            child_dict = {
                host: None for host in child_dict
            }  # child_dict should be a dict

        for this_host_name, this_child_dict in child_dict.items():
            # 检查是否正在强制关闭
            if self.force_closing:
                return
            if this_host_name not in cfg.host_to_user_pair:
                continue
                
            this_host_ip = cfg.clean_ip(this_host_name)
            first_user = True
            
            # 创建主机路径字符串用于日志
            host_path = ('[' + ','.join(path) + ']->' if path else '') + this_host_name
            logger = setup_logger(host_path, this_host_name)
            self.loggers[host_path] = logger
            
            for user, pswd in cfg.host_to_user_pair[this_host_name].items():
                # 检查是否正在强制关闭
                if self.force_closing:
                    return
                    
                client = paramiko.SSHClient()
                cfg.setup_ssh_host_key_policy(client)
                try:
                    if transport is None:
                        cfg.connect_ssh_client(client, this_host_ip, this_host_name, user, pswd)
                    else:
                        channel = transport.open_channel(
                            "direct-tcpip",
                            (this_host_ip, cfg.default_ssh_port),
                            ("", 0),
                            timeout=cfg.default_timeout,
                        )
                        cfg.connect_ssh_client(client, this_host_ip, this_host_name, user, pswd, sock=channel)

                    # 将客户端添加到全局列表
                    with self.lock:
                        self.clients.append(client)

                    print(f"\033[33m{host_path}\033[0m")
                    # 如果有命令要执行，创建新线程
                    if target_cmd:
                        abs_target_cmd = [cfg.make_cmd_abs(cmd, user) for cmd in target_cmd]
                        thread = threading.Thread(
                            target=self.exec_realtime_commands,
                            args=(abs_target_cmd, client),
                            kwargs={
                                "logger": logger,
                                "host": this_host_name,
                                "user": user,
                                "pswd": pswd,
                                "su_pswd": cfg.host_to_su_pswd[this_host_name],
                            },
                        )
                        thread.start()
                        with self.lock:
                            self.threads.append(thread)

                    # 递归处理子节点
                    if this_child_dict:
                        if first_user:
                            first_user = False
                            next_transport = client.get_transport()
                            path.append(this_host_name)
                            try:
                                self.re_realtime_exec(
                                    target_cmd,
                                    this_child_dict,
                                    next_transport,
                                    path=path,
                                )
                            finally:
                                path.pop()
                            
                except Exception as e:
                    if not self.force_closing:  # 只有在非强制关闭时才打印错误
                        print(f"\033[31m连接 {this_host_name} 失败: {str(e)}\033[0m")
                    continue  # 继续处理其他主机

    def wait_and_close(self):
        # 等待所有线程完成
        for thread in self.threads:
            thread.join()

        # 关闭所有客户端连接
        for client in self.clients[::-1]:
            try:
                client.close()
            except:
                pass
        
        # 清理所有logger的handler
        if enable_logger:
            for logger in self.loggers.values():
                for handler in logger.handlers[:]:
                    handler.close()
                    logger.removeHandler(handler)


if __name__ == "__main__":
    import argparse

    parser = argparse.ArgumentParser("python exec_realtime_cmd.py")

    parser.add_argument(
        "commands",
        nargs="*",
        default=["ping -c 4 8.8.8.8", "ls ./"],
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
    parser.add_argument(
        "--file",
        "-f",
        default=None,
        help="control json file",
    )

    args = parser.parse_args()
    cfg.load_config(args.file)

    commands = args.commands
    enable_logger = args.enable_logger

    # 创建基础日志目录
    if enable_logger:
        os.makedirs(log_dir, exist_ok=True)
        print(f"log will saved in: {log_dir}")

    # 使用并行执行器
    executor = ParallelSSHExecutor()
    
    # 设置信号处理器
    setup_signal_handler(executor)
    
    try:
        executor.re_realtime_exec(commands)
        executor.wait_and_close()
    except Exception as e:
        print(f"\033[31m程序执行出错: {str(e)}\033[0m")
        executor.force_close()
