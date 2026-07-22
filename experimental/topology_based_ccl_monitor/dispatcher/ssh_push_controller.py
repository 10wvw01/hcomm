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
import paramiko.ssh_exception
import os
import tarfile
from datetime import datetime
import time
import shutil


class GitSync:
    def __init__(self, host, username, password=None, key_filename=None, port=22):
        self.host = host
        self.username = username
        self.password = password
        self.key_filename = key_filename
        self.port = port
        self.ssh = None
        self.sftp = None

    def connect(self):
        """建立SSH和SFTP连接"""
        self.ssh = paramiko.SSHClient()
        self.ssh.set_missing_host_key_policy(paramiko.AutoAddPolicy())

        if self.key_filename:
            self.ssh.connect(
                self.host,
                port=self.port,
                username=self.username,
                key_filename=self.key_filename,
                timeout=default_timeout,
            )
        else:
            self.ssh.connect(
                self.host,
                port=self.port,
                username=self.username,
                password=self.password,
                timeout=default_timeout,
            )

        self.sftp = self.ssh.open_sftp()

    def disconnect(self):
        """关闭连接"""
        if self.sftp:
            self.sftp.close()
        if self.ssh:
            self.ssh.close()

    def execute_command(self, command):
        """执行远程命令"""
        stdin, stdout, stderr = self.ssh.exec_command(command)
        output = stdout.read().decode()
        error = stderr.read().decode()

        if error and len(error):
            print(f"\033[31m[error][{command}]\033[0m\n{error}", end="")
        elif output and len(output):
            print(f"\033[34m[output][{command}]\033[0m\n{output}", end="")
        return output, error

    def remote_path_join(self, *args):
        """Linux远程路径拼接"""
        path = "/".join(args)
        # 处理可能的双斜杠
        path = path.replace("//", "/")
        return path

    def ensure_remote_dir(self, remote_dir):
        """确保远程目录存在"""
        self.execute_command(f"mkdir -p {remote_dir}")

    def full_sync(self, local_repo, remote_repo):
        """
        全量同步整个仓库
        :param local_repo: 本地仓库路径
        :param remote_repo: 远程仓库路径
        """
        print("[---full_sync---]")

        # 本地临时目录
        local_temp_dir = os.path.join(local_repo, "temp")
        os.makedirs(local_temp_dir, exist_ok=True, mode=0o777)

        # 远程临时目录
        self.execute_command(f"rm -rf {remote_repo}/*")  # 清空远程目录（保留.git目录）)
        remote_temp_dir = self.remote_path_join(remote_repo, "temp")
        self.ensure_remote_dir(remote_temp_dir)

        # 创建临时tar包
        timestamp = datetime.now().strftime("%Y%m%d%H%M%S")
        tar_filename = f"repo_full_{timestamp}.tar.gz"
        local_tar_path = os.path.join(local_temp_dir, tar_filename)

        # 打包本地仓库（排除temp目录）
        with tarfile.open(local_tar_path, "w:gz") as tar:
            for item in os.listdir(local_repo):
                # 排除temp目录和pycache目录
                if item != "temp" and not item.startswith("__pycache__"):
                    item_path = os.path.join(local_repo, item)
                    tar.add(item_path, arcname=item)
                else:
                    print(f"[ignore] {item}")
        # 传输到远程临时目录
        remote_tar_path = self.remote_path_join(remote_temp_dir, tar_filename)
        self.sftp.put(local_tar_path, remote_tar_path)

        # 在远程解压到目标目录
        commands = [
            f"tar xzf {remote_tar_path} -C {remote_repo}",
            f"rm {remote_tar_path}",
        ]
        for cmd in commands:
            self.execute_command(cmd)

        # 删除本地临时文件
        os.remove(local_tar_path)
        print("[---full_sync_done---]")

    def incremental_sync(self, local_repo, remote_repo):
        """
        增量同步,基于git diff,支持文件删除
        :param local_repo: 本地仓库路径
        :param remote_repo: 远程仓库路径
        """
        print("[---incremental_sync---]")

        # 本地临时目录
        local_temp_dir = os.path.join(local_repo, "temp")
        os.makedirs(local_temp_dir, exist_ok=True, mode=0o777)

        # 远程临时目录
        remote_temp_dir = self.remote_path_join(remote_repo, "temp")
        self.ensure_remote_dir(remote_temp_dir)

        # 获取远程仓库当前commit
        cmd = f"cd {remote_repo} && git rev-parse HEAD 2>/dev/null || echo ''"
        remote_commit, _ = self.execute_command(cmd)
        remote_commit = remote_commit.strip()

        if not remote_commit:
            print("[warning] remote repo is empty, doing full sync")
            self.full_sync(local_repo, remote_repo)
            return

        # 获取本地变更文件列表（包括新增、修改、删除）
        os.chdir(local_repo)
        changed_files = (
            os.popen(f"git diff --name-only {remote_commit} HEAD").read().splitlines()
        )
        deleted_files = (
            os.popen(f"git diff --name-only --diff-filter=D {remote_commit} HEAD")
            .read()
            .splitlines()
        )

        if not changed_files and not deleted_files:
            print("[warning] no change detected, doing nothing")
            return

        print(
            f"[info] detect {len(changed_files)} changes and {len(deleted_files)} deleted files"
        )
        for f in changed_files:
            print(f"[info] add {f}")
        for f in deleted_files:
            print(f"[info] delete {f}")

        # 创建增量更新包
        timestamp = datetime.now().strftime("%Y%m%d%H%M%S")
        tar_filename = f"repo_update_{timestamp}.tar.gz"
        local_tar_path = os.path.join(local_temp_dir, tar_filename)

        with tarfile.open(local_tar_path, "w:gz") as tar:
            for file in changed_files:
                try:
                    # 确保文件路径正确
                    file_path = os.path.join(local_repo, file)
                    if os.path.exists(file_path):
                        tar.add(file_path, arcname=file)
                except Exception as e:
                    print(f"[error][file:{file}] {str(e)}")

        # 传输到远程临时目录
        remote_tar_path = self.remote_path_join(remote_temp_dir, tar_filename)
        self.sftp.put(local_tar_path, remote_tar_path)

        # 在远程应用变更
        commands = [
            f"cd {remote_repo} && tar xzf {remote_tar_path}",  # 解压新增/修改的文件
            f"rm {remote_tar_path}",
        ]

        # 添加删除文件的命令
        for file in deleted_files:
            remote_file = self.remote_path_join(remote_repo, file)
            commands.append(f"rm -f {remote_file}")

        for cmd in commands:
            self.execute_command(cmd)

        # 删除本地临时文件
        os.remove(local_tar_path)
        print("[---incremental_sync_done---]")

    def sync_with_bundle(self, local_repo, remote_repo):
        """
        使用git bundle进行高效同步
        :param local_repo: 本地仓库路径
        :param remote_repo: 远程仓库路径
        """
        print("[---sync_with_bundle---]")

        # 本地临时目录
        local_temp_dir = os.path.join(local_repo, "temp")
        os.makedirs(local_temp_dir, exist_ok=True, mode=0o777)

        # 远程临时目录
        remote_temp_dir = self.remote_path_join(remote_repo, "temp")
        self.ensure_remote_dir(remote_temp_dir)

        # 获取远程仓库当前commit
        cmd = f"cd {remote_repo} && git rev-parse HEAD 2>/dev/null || echo ''"
        remote_commit, _ = self.execute_command(cmd)
        remote_commit = remote_commit.strip()

        if not remote_commit:
            print("remote repo is empty, doing full sync")
            self.full_sync(local_repo, remote_repo)
            return

        self_commit = os.popen("git rev-parse HEAD").read().strip()
        if self_commit == remote_commit:
            print(
                f"local version [{self_commit[:5]}] same as remote [{remote_commit[:5]}], no need to sync"
            )
            return

        # 创建bundle文件
        os.chdir(local_repo)
        bundle_name = f"update_{datetime.now().strftime('%Y%m%d%H%M%S')}.bundle"
        local_bundle_path = os.path.join(local_temp_dir, bundle_name)

        # 确保远程仓库有.git目录
        self.execute_command(f"mkdir -p {remote_repo}/.git")

        # 创建包含所有新提交的bundle
        os.system(f"git bundle create {local_bundle_path} {remote_commit}..HEAD")

        # 检查bundle是否包含数据
        bundle_info = os.popen(f"git bundle list-heads {local_bundle_path}").read()
        if not bundle_info:
            print("[warning] bundle is empty, doing nothing")
            os.remove(local_bundle_path)
            return

        # 传输bundle到远程临时目录
        remote_bundle_path = self.remote_path_join(remote_temp_dir, bundle_name)
        self.sftp.put(local_bundle_path, remote_bundle_path)

        # 在远程应用bundle
        commands = [
            f"cd {remote_repo} && git fetch {remote_bundle_path} HEAD",  # 获取变更
            f"cd {remote_repo} && git reset --hard FETCH_HEAD",  # 更新工作目录
            f"rm {remote_bundle_path}",
        ]
        for cmd in commands:
            self.execute_command(cmd)

        # 删除本地临时文件
        os.remove(local_bundle_path)
        print("[---sync_with_bundle_done---]")


# 使用示例
if __name__ == "__main__":
    import argparse
    from json_info import *

    parser = argparse.ArgumentParser("python ssh_controller.py")
    parser.add_argument(
        "mode",
        choices=["full", "incremental", "bundle"],
        default="bundle",
        help="sync mode",
        nargs="?",
    )
    parser.add_argument(
        "--controller", "-c", type=str, default=controller_ip, help="controller ip"
    )
    parser.add_argument(
        "--local_repo", "-l", type=str, default=abs_from_path, help="local repo path"
    )
    parser.add_argument(
        "--remote_repo", "-r", type=str, default=abs_to_path, help="remote repo path"
    )

    args = parser.parse_args()

    mode = args.mode
    host = args.controller
    user = next(iter(host_to_user_pair[host]))
    # 使用密码或密钥认证（二选一）
    pswd = host_to_user_pair[host][user]
    key_filename = None

    # 仓库路径
    local_repo = args.local_repo
    remote_repo = args.remote_repo

    # 创建同步器实例
    sync = GitSync(host, user, password=pswd, key_filename=key_filename)

    try:
        # 建立连接
        sync.connect()

        if mode == "full":
            # 尝试删除远程仓库
            sync.execute_command(f"rm -rf {remote_repo}")

        # 确保远程仓库目录存在
        sync.ensure_remote_dir(remote_repo)

        if mode == "full":
            # 执行全量同步
            sync.full_sync(local_repo, remote_repo)
        elif mode == "incremental":
            # 执行增量同步
            sync.incremental_sync(local_repo, remote_repo)
        else:
            # 使用git bundle进行高效同步
            sync.sync_with_bundle(local_repo, remote_repo)
        try:
            shutil.rmtree(os.path.join(local_repo, "temp"))
        except Exception:
            pass
    except KeyboardInterrupt:
        print("[warning] interrupted by user")
    except paramiko.ssh_exception.NoValidConnectionsError:
        print("[error] no valid connections")
    except Exception as e:
        print(f"[error] {str(e)}")
        raise e
    finally:
        # 关闭连接
        try:
            shutil.rmtree(os.path.join(local_repo, "temp"))
        except Exception:
            pass
        sync.disconnect()
