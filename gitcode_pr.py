#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
gitcode_pr.py — GitCode 跨 Fork 自动 PR 工具（单文件，零第三方依赖）

在任意 GitCode fork 仓库下运行，一键完成：
  本地改动 commit → push 到 fork → 自动向上游原仓库创建跨 fork PR

标题/描述在运行时交互输入（带智能默认值），Token 存本地配置文件。

用法：
  python gitcode_pr.py            # 默认流程
  python gitcode_pr.py --dry-run  # 只打印将执行的 API 请求，不实际调用
  python gitcode_pr.py --draft    # 创建草稿 PR
  python gitcode_pr.py --no-commit  # 跳过自动 commit
  python gitcode_pr.py --help     # 帮助

前置条件：
  - 安装 Python 3.8+ 与 Git
  - 在 https://gitcode.com/profile/personal_access_tokens 生成 PAT，勾选 api scope
  - 首次运行会引导写入配置文件 ~/.gitcode-pr/config.json
"""

import argparse
import json
import os
import re
import shlex
import subprocess
import sys
import time
import urllib.parse
import urllib.request
import urllib.error
from pathlib import Path

# ============ 常量 ============

SCRIPT_NAME = "gitcode_pr.py"
CONFIG_DIR = Path.home() / ".gitcode-pr"
CONFIG_FILE = CONFIG_DIR / "config.json"
SESSION_FILE = CONFIG_DIR / ".session.json"
DEFAULT_HOST = "https://api.gitcode.com"
WEB_HOST = "https://gitcode.com"  # 主站（网页/生成 token 用，区别于 API 域名）
_REPO_DIR = None  # 目标 git 工程路径（None=当前目录），由 --repo 参数设置，git() 用它作 cwd
API_PREFIX = "/api/v5"
USER_AGENT = "gitcode-pr-tool/1.0"

# ============ 输出辅助 ============

class Style:
    """ANSI 颜色转义序列。Linux/macOS 原生支持；Windows 经 _enable_ansi 启用。"""
    RESET = "\033[0m"
    BOLD = "\033[1m"
    GREEN = "\033[32m"
    RED = "\033[31m"
    YELLOW = "\033[33m"
    CYAN = "\033[36m"
    GREY = "\033[90m"


def _enable_ansi():
    """启用 ANSI 颜色转义序列。
    Linux/macOS 终端原生支持，无需处理；
    Windows 需调用 SetConsoleMode 启用虚拟终端处理（Win10 1607+）。
    """
    if os.name == "nt":
        try:
            import ctypes
            kernel32 = ctypes.windll.kernel32
            kernel32.SetConsoleMode(kernel32.GetStdHandle(-11), 7)
        except Exception:
            pass


def info(msg):
    print(f"{Style.CYAN}[*]{Style.RESET} {msg}")


def ok(msg):
    print(f"{Style.GREEN}[✓]{Style.RESET} {msg}")


def warn(msg):
    print(f"{Style.YELLOW}[!]{Style.RESET} {msg}")


def err(msg):
    print(f"{Style.RED}[✗]{Style.RESET} {msg}", file=sys.stderr)


def step(n, total, msg):
    print(f"\n{Style.BOLD}[{n}/{total}]{Style.RESET} {msg}")


def die(msg, code=1):
    err(msg)
    sys.exit(code)


def open_browser(url):
    """跨平台用默认浏览器打开 URL。失败静默忽略。"""
    if not url:
        return
    try:
        if os.name == "nt":
            os.startfile(url)  # type: ignore[attr-defined]
        elif sys.platform == "darwin":
            subprocess.run(["open", url], check=False)
        else:
            subprocess.run(["xdg-open", url], check=False)
    except Exception:
        info("（未能自动打开浏览器，请手动复制链接。）")


def setup_git_credentials(api, origin_url):
    """配置 git push 凭证：用 token 当密码，缓存 24h。
    通过 git credential approve 写入 (host, username, token)，
    并设置 credential.helper cache --timeout=86400。
    这样后续 git push 不再弹用户名密码。
    用户名优先从 origin URL 的 owner 解析（如 hccl_zhq），不依赖 API 调用。
    """
    # 从 origin URL 解析 host 和 owner（owner 即 GitCode 用户名）
    parsed = parse_remote_url(origin_url)
    if not parsed:
        warn("无法解析 origin URL，跳过凭证缓存配置。")
        return  # 解析失败不致命
    host = parsed[0]
    username = parsed[1]  # owner 即 GitCode 用户名（如 hccl_zhq）

    # 设置 credential.helper cache 24h（若未配置）
    existing = git(["config", "--global", "credential.helper"], check=False) or ""
    if "cache" not in existing:
        git(["config", "--global", "credential.helper", "cache --timeout=86400"], check=False)
        info("已设置 git 凭证缓存 24h（credential.helper cache）。")

    # 用 git credential approve 写入凭证，让 git 记住该 host 用 (username, token)
    # 凭证输入格式：protocol/host/username/password 各一行，空行结束
    # GitCode HTTPS 认证：用户名填 GitCode 用户名，密码填 token
    cred_input = f"protocol=https\nhost={host}\nusername={username}\npassword={api.token}\n\n"
    try:
        proc = subprocess.run(
            ["git", "credential", "approve"],
            input=cred_input,
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
        if proc.returncode == 0:
            ok(f"已缓存 git push 凭证（用户名: {username}，24h 内免重复输入）。")
        else:
            warn(f"凭证缓存写入返回非 0（{(proc.stderr or '').strip()}），push 时可能仍需手动输入。")
    except Exception as e:
        warn(f"凭证缓存写入失败（{e}），push 时可能仍需手动输入。")

# ============ 运行时依赖自检 ============

def check_runtime():
    """检查 git 是否可用；未装时按平台提示安装命令。"""
    try:
        subprocess.run(
            ["git", "--version"],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            shell=False,
        )
    except (FileNotFoundError, subprocess.CalledProcessError):
        hint = _git_install_hint()
        die(f"未检测到 git。{hint}")


def _git_install_hint():
    """根据当前平台返回 git 安装提示。"""
    if os.name == "nt":
        return (
            "请先安装 Git for Windows：https://git-scm.com/download/win\n"
            "安装后重开终端，确保 git 在 PATH 中。"
        )
    # 类 Unix：尝试识别包管理器
    import shutil
    pm = None
    if shutil.which("apt-get"):
        pm = "sudo apt-get update && sudo apt-get install -y git"
    elif shutil.which("dnf"):
        pm = "sudo dnf install -y git"
    elif shutil.which("yum"):
        pm = "sudo yum install -y git"
    elif shutil.which("pacman"):
        pm = "sudo pacman -S --noconfirm git"
    elif shutil.which("zypper"):
        pm = "sudo zypper install -y git"
    elif shutil.which("apk"):
        pm = "sudo apk add git"
    elif shutil.which("brew"):
        pm = "brew install git"
    if pm:
        return f"请安装 git，例如：\n  {pm}"
    return "请通过系统包管理器安装 git（如 apt/dnf/pacman/brew 等）。"

# ============ 配置文件 ============

def load_config():
    """读取配置；缺失则引导创建。返回 dict。"""
    if CONFIG_FILE.exists():
        try:
            with CONFIG_FILE.open("r", encoding="utf-8") as f:
                cfg = json.load(f)
            # 兼容缺字段
            cfg.setdefault("gitcode_host", DEFAULT_HOST)
            cfg.setdefault("token", "")
            cfg.setdefault("default_target_branch", "master")
            # 兼容旧配置：若 host 指向主站（非 api 域名），自动纠正为 API 域名
            host = cfg.get("gitcode_host", "")
            if host and "api.gitcode.com" not in host and "gitcode.com" in host:
                warn(f"配置中的 API 地址为 {host}（主站，会被 CloudWAF 拦截），已自动纠正为 {DEFAULT_HOST}")
                cfg["gitcode_host"] = DEFAULT_HOST
            return cfg
        except (json.JSONDecodeError, OSError) as e:
            warn(f"配置文件读取失败（{e}），将重新创建。")

    return init_config()


def init_config():
    """引导用户创建配置文件。"""
    print(f"\n{Style.BOLD}首次运行，需要配置 GitCode 凭证。{Style.RESET}")
    print(f"配置将写入：{CONFIG_FILE}")
    print(f"  1. 访问 {WEB_HOST}/profile/personal_access_tokens 生成 PAT")
    print(f"     勾选 scope: {Style.CYAN}api{Style.RESET}（创建 PR 所必需）")
    print(f"  2. 将生成的 token 粘贴到下方（输入时不会回显）\n")

    import getpass
    token = getpass.getpass("Personal Access Token: ").strip()
    if not token:
        die("token 不能为空。")

    host = input(f"GitCode API 地址 [{DEFAULT_HOST}]: ").strip() or DEFAULT_HOST
    host = host.rstrip("/")

    target = input("默认目标分支 [master]: ").strip() or "master"

    cfg = {
        "gitcode_host": host,
        "token": token,
        "default_target_branch": target,
    }

    try:
        CONFIG_DIR.mkdir(parents=True, exist_ok=True)
        with CONFIG_FILE.open("w", encoding="utf-8") as f:
            json.dump(cfg, f, ensure_ascii=False, indent=2)
        _restrict_config_perms()
        ok(f"配置已保存到 {CONFIG_FILE}")
    except OSError as e:
        die(f"配置文件写入失败：{e}")

    return cfg


def _restrict_config_perms():
    """收紧配置文件权限：Windows 用 icacls 限定当前用户；类 Unix 用 chmod 0600。"""
    try:
        if os.name == "nt":
            os.system(f'icacls "{CONFIG_FILE}" /inheritance:r /grant:r "%USERNAME%:(R,W)" >nul 2>&1')
        else:
            os.chmod(CONFIG_FILE, 0o600)
    except Exception:
        pass


# ============ 断点续跑 session ============

def save_session(state):
    """保存断点状态到 session 文件（rebase 冲突等可恢复 die 前调用）。"""
    try:
        CONFIG_DIR.mkdir(parents=True, exist_ok=True)
        with SESSION_FILE.open("w", encoding="utf-8") as f:
            json.dump(state, f, ensure_ascii=False, indent=2)
    except OSError as e:
        warn(f"断点状态保存失败（{e}），无法 --resume。")


def load_session():
    """读取 session。返回 dict 或 None。"""
    if not SESSION_FILE.exists():
        return None
    try:
        with SESSION_FILE.open("r", encoding="utf-8") as f:
            return json.load(f)
    except (json.JSONDecodeError, OSError):
        return None


def clear_session():
    """删除 session（流程成功完成后调用）。"""
    try:
        SESSION_FILE.unlink(missing_ok=True)
    except OSError:
        pass


def build_session_state(checkpoint, **kwargs):
    """构造 session state dict。收集当前流程的关键状态。"""
    state = {"schema_version": 1, "checkpoint": checkpoint}
    state.update(kwargs)
    return state


def edit_config(cfg):
    """交互式修改配置。"""
    print(f"\n当前配置（来源：{CONFIG_FILE}）：")
    print(f"  gitcode_host          = {cfg.get('gitcode_host')}")
    print(f"  token                 = {'<已设置>' if cfg.get('token') else '<空>'}")
    print(f"  default_target_branch = {cfg.get('default_target_branch')}")
    ans = input("\n重新配置？[y/N]: ").strip().lower()
    if ans in ("y", "yes"):
        return init_config()
    return cfg

# ============ git 操作封装 ============

def git(args, capture=True, check=True, allow_fail_msg=None):
    """运行 git 命令，返回 stdout（已 strip）。
    失败时若 check=True 则调用 die（带 allow_fail_msg 覆盖）。
    """
    cmd = ["git"] + args
    try:
        result = subprocess.run(
            cmd,
            capture_output=capture,
            text=True,
            encoding="utf-8",
            errors="replace",
            cwd=_REPO_DIR,
        )
    except FileNotFoundError:
        die("未检测到 git，请先安装 Git。")
    if result.returncode != 0:
        if check:
            stderr = (result.stderr or "").strip()
            msg = allow_fail_msg or f"git {' '.join(args)} 失败"
            if stderr:
                msg += f"\n  {stderr}"
            die(msg)
        return None
    return (result.stdout or "").strip() if capture else ""


# ============ --git 自定义命令路由 ============

# 首词 → 路由类别（决定替换 PR 流程的哪一步）
_GIT_ROUTE_TABLE = {
    "checkout": "checkout",
    "add": "add",
    "commit": "commit",
    "fetch": "fetch",
    "rebase": "rebase",
    "pull": "pull",
    "push": "push",
    "merge": "merge",
}


def parse_git_override(git_cmd_str):
    """解析 --git 传入的命令字符串，返回 (cmd_args_list, route_key)。
    未识别的命令首词报错退出。
    """
    try:
        cmd_args = shlex.split(git_cmd_str)
    except ValueError as e:
        die(f"--git 命令解析失败：{e}")
    if not cmd_args:
        die("--git 后未提供命令。")
    first = cmd_args[0].lower()
    route_key = _GIT_ROUTE_TABLE.get(first)
    if not route_key:
        die(f"不支持的 git 命令：{first}。支持：{'/'.join(_GIT_ROUTE_TABLE.keys())}")
    return cmd_args, route_key


def run_user_git(git_args):
    """执行用户通过 --git 传入的命令，输出直连终端。失败则 die。"""
    info(f"执行自定义命令：git {' '.join(git_args)}")
    proc = subprocess.run(["git"] + git_args, cwd=_REPO_DIR)
    if proc.returncode != 0:
        die(f"自定义 git 命令失败（退出码 {proc.returncode}）：git {' '.join(git_args)}")


def extract_commit_msg(git_args):
    """从 git commit 命令参数里提取 -m / --message 后的 message。提取不到返回 None。"""
    i = 0
    while i < len(git_args):
        a = git_args[i]
        if a == "-m" or a == "--message":
            if i + 1 < len(git_args):
                return git_args[i + 1]
        elif a.startswith("-m"):  # -mxxx 紧凑形式
            return a[2:]
        elif a.startswith("--message="):
            return a[len("--message="):]
        i += 1
    return None


def parse_remote_url(url):
    """从 origin URL 解析出 (host, owner, repo)。
    支持 HTTPS: https://gitcode.com/owner/repo.git
    支持 SSH:   git@gitcode.com:owner/repo.git
    返回 (host, owner, repo) 或 None。
    """
    url = (url or "").strip()
    # SSH: git@host:owner/repo.git
    m = re.match(r"^[\w.-]+@([^:]+):([^/]+)/(.+?)(?:\.git)?$", url)
    if m:
        return m.group(1), m.group(2), m.group(3)
    # HTTPS: https://host/owner/repo.git
    m = re.match(r"^https?://([^/]+)/([^/]+)/(.+?)(?:\.git)?(?:/.*)?$", url)
    if m:
        return m.group(1), m.group(2), m.group(3)
    return None


def parse_parent(parent):
    """从 fork 的 parent 字段解析上游 owner/repo。返回 (owner, repo) 或 (None, None)。"""
    if not parent or not isinstance(parent, dict):
        return None, None
    upstream_path = parent.get("full_name") or parent.get("path_with_namespace") or ""
    if "/" in upstream_path:
        o, r = upstream_path.split("/", 1)
        return o, r
    ns = parent.get("namespace", {}) or {}
    o = ns.get("path") or ns.get("name") or (parent.get("owner", {}) or {}).get("login", "")
    r = parent.get("path") or parent.get("name", "")
    if not o or not r:
        return None, None
    return o, r


def get_pr_template(api, upstream_owner, upstream_repo, fork_owner, fork_repo):
    """三级回退查 PR 模板：上游仓库优先 → fork 仓库兜底 → 返回 None。
    返回 (模板正文, 来源标签) 或 (None, None)。来源标签如 "上游 cann/homm" / "fork hccl_zhq/xxx"。
    """
    # 候选路径（含语言后缀变体，GitCode 支持 PULL_REQUEST_TEMPLATE.<lang>.md）
    candidates = [
        ".gitcode/PULL_REQUEST_TEMPLATE.zh-CN.md",  # 中文模板（常见）
        ".gitcode/PULL_REQUEST_TEMPLATE.md",         # 标准无后缀
        ".gitcode/PULL_REQUEST_TEMPLATE.en.md",      # 英文变体
        "docs/PULL_REQUEST_TEMPLATE.md",             # docs 目录备选
    ]
    # 1. 先从上游读
    for path in candidates:
        try:
            content = api.get_raw_file(upstream_owner, upstream_repo, path)
            if content is not None:
                return content, f"上游 {upstream_owner}/{upstream_repo}"
        except Exception:
            continue
    # 2. 上游失败，从 fork 读
    for path in candidates:
        try:
            content = api.get_raw_file(fork_owner, fork_repo, path)
            if content is not None:
                return content, f"fork {fork_owner}/{fork_repo}"
        except Exception:
            continue
    # 3. 都没有
    return None, None


def get_origin_info():
    """获取 origin remote 的 (host, owner, repo)。校验是否指向 gitcode。"""
    url = git(["remote", "get-url", "origin"], allow_fail_msg="未找到 origin remote。请在 fork 仓库根目录运行本工具。")
    info(f"origin = {url}")
    parsed = parse_remote_url(url)
    if not parsed:
        die(f"无法解析 origin URL：{url}\n请确保 remote 指向 GitCode。")
    host, owner, repo = parsed
    # 主机校验：允许 gitcode.com 及其子域
    if "gitcode.com" not in host:
        die(f"origin 指向 {host}，不是 GitCode。本工具仅支持 gitcode.com。")
    return host, owner, repo

# ============ GitCode API ============

class GitCodeAPI:
    def __init__(self, host, token, dry_run=False):
        self.host = host.rstrip("/")
        self.base = f"{self.host}{API_PREFIX}"
        self.token = token
        self.dry_run = dry_run

    def _request(self, method, path, body=None):
        url = f"{self.base}{path}"
        headers = {
            "User-Agent": USER_AGENT,
            "PRIVATE-TOKEN": self.token,
            "Accept": "application/json",
            "Accept-Language": "zh-CN,zh;q=0.9,en;q=0.8",
            "Connection": "close",
        }
        data = None
        if body is not None:
            data = json.dumps(body).encode("utf-8")
            headers["Content-Type"] = "application/json"

        if self.dry_run:
            print(f"{Style.GREY}[dry-run] {method} {url}{Style.RESET}")
            if body is not None:
                safe = dict(body)
                print(f"{Style.GREY}          body={json.dumps(safe, ensure_ascii=False)}{Style.RESET}")
            return {"_dry_run": True}

        # CloudWAF 拦截（418）可能是瞬时的，自动重试最多 3 次，间隔递增
        max_waf_retries = 3
        for attempt in range(max_waf_retries + 1):
            req = urllib.request.Request(url, data=data, headers=headers, method=method)
            try:
                with urllib.request.urlopen(req, timeout=30) as resp:
                    raw = resp.read().decode("utf-8", errors="replace")
                    try:
                        parsed = json.loads(raw) if raw else {}
                    except json.JSONDecodeError:
                        parsed = {"_raw": raw}
                    return parsed
            except urllib.error.HTTPError as e:
                raw = ""
                try:
                    raw = e.read().decode("utf-8", errors="replace")
                except Exception:
                    pass
                # 418 CloudWAF 拦截：重试
                if e.code == 418 and attempt < max_waf_retries:
                    wait = (attempt + 1) * 3  # 3s, 6s, 9s
                    warn(f"被 CloudWAF 拦截（418），{wait}s 后重试（第 {attempt+1}/{max_waf_retries} 次）...")
                    time.sleep(wait)
                    continue
                self._handle_http_error(e.code, raw, method, path)
            except urllib.error.URLError as e:
                die(f"网络请求失败：{e.reason}\n请检查网络连接。")
            except Exception as e:
                die(f"请求异常：{e}")

    def _handle_http_error(self, code, body, method, path):
        """把 GitCode 自定义错误体翻译成友好提示。"""
        # 尝试解析 GitCode 风格 {error_code, error_message, ...} 或 GitLab 风格 {message}
        detail = body
        try:
            j = json.loads(body)
            if isinstance(j, dict):
                detail = j.get("error_message") or j.get("message") or body
        except Exception:
            pass

        if code == 400:
            # 创建 PR 时若服务端返回"已存在同类 PR"，提取提示
            die(f"请求被拒（400）：{method} {path}\n  详情：{detail}\n  （若提示已存在 PR，说明查重未拦截到，请重试或手动检查上游仓库）")
        if code == 401:
            die(f"认证失败（401）。token 无效或已过期。\n  请到 https://gitcode.com/profile/personal_access_tokens 重新生成（勾选 api scope）。\n  详情：{detail}")
        if code == 403:
            die(f"权限不足（403）。token 可能缺少 api scope，或无权操作该仓库。\n  详情：{detail}")
        if code == 404:
            die(f"资源不存在（404）：{method} {path}\n  请确认仓库路径、fork 关系是否正确。\n  详情：{detail}")
        if code == 409:
            die(f"已存在同类 PR（409）。可能已有来自该分支的 open PR。\n  详情：{detail}")
        if code == 418:
            die(f"被 CloudWAF 拦截（418）。请稍后重试，降低请求频率。\n  详情：{detail}")
        if code == 422:
            die(f"参数校验失败（422）。\n  常见原因：分支不存在、目标分支与源分支相同、或非 fork 关系。\n  详情：{detail}")
        die(f"API 错误（{code}）：{method} {path}\n  详情：{detail}")

    def get_user(self):
        """GET /user —— 返回当前认证用户信息（含 login 用户名）。"""
        return self._request("GET", "/user")

    def get_repo(self, owner, repo):
        """GET /repos/{owner}/{repo} —— 返回仓库信息（含 parent 上游 fork 来源）。"""
        return self._request("GET", f"/repos/{owner}/{repo}")

    def get_raw_file(self, owner, repo, path, ref=None):
        """GET /repos/{owner}/{repo}/raw/{path} —— 返回文件原文（字符串）。
        raw 接口返回 application/octet-stream，非 JSON。
        404 返回 None（文件不存在，正常情况）；其他错误走 _handle_http_error。
        dry-run 返回 None。
        """
        if self.dry_run:
            print(f"{Style.GREY}[dry-run] GET raw {owner}/{repo}/{path}{Style.RESET}")
            return None
        qs = ""
        if ref:
            qs = "?" + urllib.parse.urlencode({"ref": ref})
        url = f"{self.base}/repos/{owner}/{repo}/raw/{path}{qs}"
        headers = {
            "User-Agent": USER_AGENT,
            "PRIVATE-TOKEN": self.token,
            "Accept": "application/octet-stream",
        }
        req = urllib.request.Request(url, headers=headers, method="GET")
        try:
            with urllib.request.urlopen(req, timeout=30) as resp:
                return resp.read().decode("utf-8", errors="replace")
        except urllib.error.HTTPError:
            # 模板是可选的，任何 HTTP 错误（404/400/403/500 等，含 GitCode 各种非标准返回）
            # 都静默返回 None，不阻断主流程
            return None
        except urllib.error.URLError:
            return None  # 网络错误也静默跳过
        except Exception:
            return None  # 其他异常也静默跳过
        return None

    def list_open_pulls(self, owner, repo):
        """查询某仓库下所有 open PR（跨 fork 时在【上游仓库】上查）。
        GET /repos/{owner}/{repo}/pulls?state=open&per_page=100
        返回 PR 列表（list）；dry-run 返回 [{"_dry_run": True}]。
        不在服务端按 head/base 过滤（GitCode 的 head 过滤格式不确定），
        由调用方在本地按 head/base 字段匹配。
        """
        params = urllib.parse.urlencode({
            "state": "open",
            "per_page": 100,
        })
        result = self._request("GET", f"/repos/{owner}/{repo}/pulls?{params}")
        if isinstance(result, list):
            return result
        return [result] if isinstance(result, dict) and result.get("_dry_run") else []

    def update_pull(self, owner, repo, number, title=None, body=None):
        """更新已有 PR 的标题/描述。PATCH /repos/{owner}/{repo}/pulls/{number}。"""
        payload = {}
        if title is not None:
            payload["title"] = title
        if body is not None:
            payload["body"] = body
        if not payload:
            return None
        return self._request("PATCH", f"/repos/{owner}/{repo}/pulls/{number}", body=payload)

    def create_pull(self, upstream_owner, upstream_repo, title, head, base, body, draft=False):
        """创建跨 fork PR：POST /repos/{上游owner}/{上游repo}/pulls
        head 格式（跨 fork）：path_with_namespace:branch（如 myuser/myrepo:feature-x）
        base：上游目标分支名
        body：PR 描述（字段名是 body，不是 description）
        成功返回 201。
        """
        payload = {
            "title": ("Draft: " + title) if draft else title,
            "head": head,
            "base": base,
            "body": body or "",
        }
        if draft:
            payload["draft"] = True
        return self._request("POST", f"/repos/{upstream_owner}/{upstream_repo}/pulls", body=payload)

# ============ 交互输入 ============

def prompt_default(label, default):
    """单行输入，回车采用默认值。"""
    if default:
        s = input(f"{label} [{default}]: ").strip()
        return s or default
    else:
        return input(f"{label}: ").strip()


def prompt_multiline(label, default):
    """多行输入。
    - 有较长默认值（如 PR 模板）时，写入临时文件用系统编辑器打开，用户编辑后读回
    - 无默认值或较短时，用 input() 逐行输入（Ctrl+D/Ctrl+Z 结束）
    """
    # 阈值：默认值超过 5 行或含换行，走编辑器模式
    use_editor = default and (default.count("\n") >= 5 or len(default) > 200)

    if use_editor:
        return _edit_in_editor(label, default)

    # 原 input 逐行模式
    eof_hint = "Ctrl+Z 然后回车" if os.name == "nt" else "Ctrl+D"
    print(f"{label}", end="")
    if default:
        print(f"\n{Style.GREY}（默认值如下，回车采用；要自定义请输入内容，结束时按 {eof_hint}）{Style.RESET}")
        for line in default.splitlines():
            print(f"{Style.GREY}  {line}{Style.RESET}")
    print()
    print(f"请输入（结束时按 {eof_hint}）：")
    lines = []
    try:
        while True:
            line = input()
            lines.append(line)
    except EOFError:
        pass
    text = "\n".join(lines).strip()
    if not text and default:
        return default
    return text


def _edit_in_editor(label, default):
    """把默认值写入临时文件，用系统编辑器打开让用户编辑，读回内容。"""
    import tempfile
    # 临时文件放在配置目录下，避免污染工作区
    CONFIG_DIR.mkdir(parents=True, exist_ok=True)
    tmp_file = CONFIG_DIR / ".pr_description.md"
    try:
        tmp_file.write_text(default, encoding="utf-8")
    except OSError as e:
        warn(f"临时文件写入失败（{e}），回退到逐行输入。")
        return _prompt_multiline_raw(label, default)

    # 选择编辑器：$EDITOR 环境变量 > 平台默认
    editor = os.environ.get("EDITOR") or os.environ.get("VISUAL")
    if not editor:
        if os.name == "nt":
            # Windows：notepad
            editor = "notepad"
        else:
            # Linux/macOS：优先 vi，兜底 nano
            editor = "vi"

    info(f"已获取模板内容，将用编辑器打开供你修改：{tmp_file}")
    print(f"{Style.GREY}  在编辑器中基于模板修改，保存并退出后脚本自动继续。{Style.RESET}")
    print(f"{Style.GREY}  若不想修改，直接保存退出即采用原模板。{Style.RESET}")
    print(f"{Style.GREY}  编辑器：{editor}（可用 EDITOR 环境变量指定其他编辑器）{Style.RESET}")
    print()

    try:
        proc = subprocess.run(
            [editor, str(tmp_file)],
            cwd=_REPO_DIR,
        )
    except FileNotFoundError:
        warn(f"未找到编辑器 {editor}，回退到逐行输入。")
        return _prompt_multiline_raw(label, default)

    # 读取编辑后的内容
    try:
        content = tmp_file.read_text(encoding="utf-8").strip()
    except OSError as e:
        warn(f"读取编辑后的文件失败（{e}），使用原默认值。")
        return default

    if not content:
        # 用户清空了文件，视为采用原默认值
        info("文件为空，采用原模板。")
        return default

    return content


def _prompt_multiline_raw(label, default):
    """原 input 逐行输入模式（编辑器不可用时的回退）。"""
    eof_hint = "Ctrl+Z 然后回车" if os.name == "nt" else "Ctrl+D"
    print(f"{label}", end="")
    if default:
        print(f"\n{Style.GREY}（默认值如下，回车采用；要自定义请输入内容，结束时按 {eof_hint}）{Style.RESET}")
        for line in default.splitlines():
            print(f"{Style.GREY}  {line}{Style.RESET}")
    print()
    print(f"请输入（结束时按 {eof_hint}）：")
    lines = []
    try:
        while True:
            line = input()
            lines.append(line)
    except EOFError:
        pass
    text = "\n".join(lines).strip()
    if not text and default:
        return default
    return text

# ============ 主流程 ============

def resume_flow():
    """从上次断点继续执行（rebase 冲突解决后 --resume）。"""
    session = load_session()
    if not session:
        die("无有效的断点记录。请正常运行（不带 --resume）。")

    checkpoint = session.get("checkpoint", "")
    if checkpoint != "REBASE_PENDING":
        die(f"断点 checkpoint 为 {checkpoint}，目前 --resume 仅支持从 REBASE_PENDING 续跑。")

    # 1. 设置 _REPO_DIR
    global _REPO_DIR
    _REPO_DIR = session.get("_REPO_DIR")
    if not _REPO_DIR or not os.path.isdir(_REPO_DIR):
        die(f"session 记录的工程路径无效：{_REPO_DIR}")
    info(f"目标 git 工程：{_REPO_DIR}")

    # 2. 校验仍在 git 仓库 + origin 一致
    inside = git(["rev-parse", "--is-inside-work-tree"], allow_fail_msg="当前目录不是 git 仓库。")
    if inside != "true":
        die("当前目录不是 git 仓库。")
    host, owner, repo = get_origin_info()
    if owner != session.get("owner") or repo != session.get("repo"):
        die(f"当前仓库 {owner}/{repo} 与 session 记录的 {session.get('owner')}/{session.get('repo')} 不一致，无法续跑。")

    # 3. 校验 rebase 已结束
    rebase_path = git(["rev-parse", "--git-path", "rebase-merge"], check=False) or ""
    rebase_path = rebase_path.strip()
    if rebase_path and os.path.exists(rebase_path):
        die("rebase 仍在进行中。请先解决冲突并 git rebase --continue，再 --resume。")
    ok("rebase 已完成，从 push 步骤继续。")

    # 4. 校验当前分支 == session.source_branch
    source_branch = session.get("source_branch", "")
    target_branch = session.get("target_branch", "")
    title = session.get("title", "")
    description = session.get("description", "")
    cur_branch = git(["rev-parse", "--abbrev-ref", "HEAD"], check=False) or ""
    if cur_branch != source_branch:
        die(f"当前分支 {cur_branch} 与 session 记录的 {source_branch} 不一致。请先 git checkout {source_branch}")

    # 5. 加载配置 + 构造 api
    cfg = load_config()
    if not cfg.get("token"):
        die("未配置 token，请先用 --reconfig 配置。")
    api = GitCodeAPI(cfg["gitcode_host"], cfg["token"], dry_run=session.get("args_dry_run", False))

    # 6. push（rebase 已完成，直接 push）
    step(4, 5, "推送（续跑）...")
    push_out = git(["push", "-u", "origin", source_branch], check=False)
    if push_out is None:
        proc = subprocess.run(
            ["git", "push", "-u", "origin", source_branch],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            cwd=_REPO_DIR,
        )
        stderr = (proc.stderr or "").strip()
        if "non-fast-forward" in stderr or "rejected" in stderr or "fetch first" in stderr:
            die(f"推送被拒绝（非 fast-forward）：\n  {stderr}\n请先 git pull --rebase origin {source_branch} 再 --resume。")
        die(f"推送失败：\n  {stderr}")
    ok(f"已推送到 origin/{source_branch}")

    # 7. 创建跨 fork PR（复用 [5/5] 逻辑）
    step(5, 5, "创建跨 fork PR（续跑）...")
    repo_info = api.get_repo(owner, repo)
    if not repo_info or (isinstance(repo_info, dict) and repo_info.get("_dry_run")):
        die("无法获取仓库信息。")
    parent = repo_info.get("parent")
    if not parent:
        die(f"{owner}/{repo} 不是 fork 仓库（响应中无 parent 字段），无法跨仓提 PR。")
    upstream_path = parent.get("full_name") or parent.get("path_with_namespace") or ""
    if "/" in upstream_path:
        upstream_owner, upstream_repo = upstream_path.split("/", 1)
    else:
        ns = parent.get("namespace", {})
        upstream_owner = ns.get("path") or ns.get("name") or parent.get("owner", {}).get("login", "")
        upstream_repo = parent.get("path") or parent.get("name", "")
    if not upstream_owner or not upstream_repo:
        die(f"无法从 parent 字段解析上游仓库路径：{parent}")
    info(f"fork 仓库：{owner}/{repo}，上游：{upstream_owner}/{upstream_repo}")

    head_create = f"{owner}/{repo}:{source_branch}"

    # 查重
    existing_prs = []
    info("检查是否已存在同类 PR...")
    all_open = api.list_open_pulls(upstream_owner, upstream_repo)
    all_open = [p for p in all_open if not (isinstance(p, dict) and p.get("_dry_run"))]
    def _bn(field):
        if isinstance(field, dict):
            return (field.get("ref") or field.get("label") or "").strip()
        if isinstance(field, str):
            return field.strip()
        return ""
    def _hl(field):
        if isinstance(field, dict):
            return (field.get("label") or field.get("ref") or "").strip()
        if isinstance(field, str):
            return field.strip()
        return ""
    for p in all_open:
        if not isinstance(p, dict):
            continue
        if _bn(p.get("base")) != target_branch:
            continue
        p_head_ref = _bn(p.get("head"))
        p_head_label = _hl(p.get("head"))
        if p_head_ref == source_branch or p_head_label.endswith(f":{source_branch}"):
            existing_prs.append(p)

    if existing_prs:
        existing = existing_prs[0]
        ex_number = existing.get("number", "?")
        ex_url = existing.get("html_url") or ""
        ex_title = existing.get("title", "")
        if not ex_url and ex_number != "?":
            ex_url = f"{WEB_HOST}/{upstream_owner}/{upstream_repo}/pulls/{ex_number}"
        warn(f"已存在同类 open PR（#{ex_number}），不重复创建。")
        if ex_url:
            print(f"  链接：{ex_url}")
        print(f"  标题：{ex_title}")
        update = input("\n是否用本次的标题/描述更新该 PR？[y/N]: ").strip().lower()
        if update in ("y", "yes"):
            api.update_pull(upstream_owner, upstream_repo, ex_number, title=title, body=description)
            ok("已更新已有 PR 的标题与描述。")
        else:
            info("保持原 PR 不变。")
        clear_session()
        return

    # 创建新 PR
    pr = api.create_pull(
        upstream_owner=upstream_owner,
        upstream_repo=upstream_repo,
        title=title,
        head=head_create,
        base=target_branch,
        body=description,
        draft=session.get("args_draft", False),
    )
    if isinstance(pr, dict) and pr.get("_dry_run"):
        print(f"\n{Style.YELLOW}[dry-run] 未实际创建 PR。{Style.RESET}")
        return
    web_url = pr.get("html_url") or ""
    number = pr.get("number", "?")
    state = pr.get("state", "?")
    if not web_url and number != "?":
        web_url = f"{WEB_HOST}/{upstream_owner}/{upstream_repo}/pulls/{number}"
    print()
    ok(f"PR 已创建：{web_url}")
    print(f"  number: {number}    state: {state}")
    clear_session()


def main():
    _enable_ansi()
    parser = argparse.ArgumentParser(
        prog=SCRIPT_NAME,
        description="GitCode 跨 Fork 自动 PR 工具：commit → push 到 fork → 向上游创建跨 fork PR",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=(
            "示例：\n"
            "  python gitcode_pr.py              # 默认一键流程\n"
            "  python gitcode_pr.py --dry-run    # 只打印 API 请求，不实际调用\n"
            "  python gitcode_pr.py --draft      # 创建草稿 PR\n"
            "  python gitcode_pr.py --no-commit  # 跳过自动 commit\n"
            "  python gitcode_pr.py --reconfig   # 重新配置 token 等\n"
            "  python gitcode_pr.py --target develop  # 指定目标分支为 develop（跳过交互）\n"
            "  python gitcode_pr.py --commit-msg 'fix: 修复登录'  # 指定 commit 信息（不传则用 PR 标题）\n"
            "  python gitcode_pr.py --repo ~/code/myrepo  # 指定 git 工程路径（无需 cd 到工程目录）\n"
            "  python gitcode_pr.py --git 'commit -m \"fix: xxx\"'  # 自定义 commit 替换自动 commit，其余流程不变\n"
            "  python gitcode_pr.py --resume  # rebase 冲突解决后续跑，从 push 步骤继续\n"
        ),
    )
    parser.add_argument("--dry-run", action="store_true", help="只打印将执行的 API 请求，不实际创建 PR")
    parser.add_argument("--draft", action="store_true", help="创建草稿 PR（标题加 Draft: 前缀）")
    parser.add_argument("--no-commit", action="store_true", help="跳过自动 git add/commit 步骤")
    parser.add_argument("--reconfig", action="store_true", help="重新进行首次配置（token/分支等）")
    parser.add_argument("--target", metavar="BRANCH", default=None,
                        help="目标分支（上游仓库的分支，如 master/develop）。不传则交互式输入，默认取配置的 default_target_branch")
    parser.add_argument("--commit-msg", metavar="MSG", default=None,
                        help="commit 信息。仅当有未提交改动需要自动 commit 时生效；不传则默认用 PR 标题作为 commit 信息")
    parser.add_argument("--repo", metavar="PATH", default=None,
                        help="目标 git 工程路径。不传则用当前工作目录。可在任意目录运行本脚本")
    parser.add_argument("--git", metavar="CMD", default=None,
                        help="自定义一条 git 命令，根据命令种类替换 PR 流程中对应的步骤后继续。"
                             "支持：checkout/add/commit/fetch/rebase/pull/push/merge。"
                             "例：--git 'commit -m xxx' 替换自动 commit")
    parser.add_argument("--resume", action="store_true", help="从上次断点继续执行（如 rebase 冲突解决后）")
    args = parser.parse_args()

    # 0. 运行时自检
    check_runtime()

    # --resume 续跑分支：读取 session，从断点继续
    if args.resume:
        return resume_flow()

    # 0.1 设置目标 git 工程路径（--repo 参数）
    global _REPO_DIR
    if args.repo:
        _REPO_DIR = os.path.abspath(os.path.expanduser(args.repo))
        if not os.path.isdir(_REPO_DIR):
            die(f"--repo 指定的路径不存在或不是目录：{_REPO_DIR}")
        info(f"目标 git 工程：{_REPO_DIR}")

    # 0.2 解析 --git 自定义命令 + 冲突检测
    git_args = None
    route_key = None
    if args.git:
        # 冲突检测：--git 与 --no-commit 互斥
        if args.no_commit:
            die("--git 与 --no-commit 冲突，请二选一。")
        # 冲突检测：--git 'commit ...' 与 --commit-msg 互斥（都指定 commit message）
        git_args, route_key = parse_git_override(args.git)
        if route_key == "commit" and args.commit_msg:
            die("--git 'commit ...' 与 --commit-msg 冲突，请二选一。")
        info(f"--git 路由：命令首词 '{git_args[0]}' → 替换 [{route_key}] 步骤")

    # 1. 加载配置
    cfg = load_config()
    if args.reconfig or not cfg.get("token"):
        cfg = edit_config(cfg)
    if not cfg.get("token"):
        die("未配置 token，请用 --reconfig 重新配置。")

    api = GitCodeAPI(cfg["gitcode_host"], cfg["token"], dry_run=args.dry_run)

    TOTAL = 5
    # [1/5] 环境校验
    step(1, TOTAL, "校验环境...")
    # 确认在 git 仓库内
    inside = git(["rev-parse", "--is-inside-work-tree"], allow_fail_msg="当前目录不是 git 仓库。请在 fork 仓库根目录运行本工具。")
    if inside != "true":
        die("当前目录不是 git 仓库。")
    host, owner, repo = get_origin_info()
    ok(f"在 GitCode 仓库内：{owner}/{repo}")

    # 配置 git push 凭证缓存（用 token 当密码，24h），避免每次 push 手动输入
    if not args.dry_run:
        origin_url = git(["remote", "get-url", "origin"], check=False) or ""
        if origin_url:
            setup_git_credentials(api, origin_url)

    # [2/5] 分支信息
    step(2, TOTAL, "确认分支...")
    # --git checkout 路由：执行用户 checkout 后重取源分支，跳过同名引导
    if route_key == "checkout":
        run_user_git(git_args)
        source_branch = git(["rev-parse", "--abbrev-ref", "HEAD"], allow_fail_msg="无法获取当前分支。")
        if source_branch == "HEAD":
            die("checkout 后处于 detached HEAD，请确认目标分支。")
        ok(f"已切换到分支：{source_branch}")
    else:
        source_branch = git(["rev-parse", "--abbrev-ref", "HEAD"], allow_fail_msg="无法获取当前分支。")
        if source_branch == "HEAD":
            die("当前处于 detached HEAD，请先 checkout 到一个分支。")
    info(f"源分支（fork）：{source_branch}")
    if args.target:
        target_branch = args.target
        info(f"目标分支（来自 --target）：{target_branch}")
    else:
        target_branch = prompt_default("目标分支（上游）", cfg["default_target_branch"])

    # GitCode 创建 PR 要求源分支 ≠ 目标分支（同名会被 API 以 422 拒绝）
    # 若用户正踩在目标分支上（如 master），引导新建特性分支
    # （--git checkout 路由下，用户已自行切到目标分支，跳过此引导）
    if target_branch == source_branch and route_key != "checkout":
        warn(f"当前在「{source_branch}」分支，与目标分支「{target_branch}」同名。")
        warn("GitCode 创建跨 fork PR 要求源分支≠目标分支（同名会被 API 拒绝）。")
        print(f"\n跨 fork 提 PR 的标准做法：在 fork 上基于 {source_branch} 新建一个特性分支作为源。")
        suggest = f"feature/{source_branch}-patch"
        new_branch = input(f"\n是否新建特性分支？输入分支名 [{suggest}]（直接回车采用建议，输入 n 退出）: ").strip()
        if new_branch.lower() in ("n", "no"):
            die("已取消。请手动 git checkout -b <特性分支> 后重新运行本工具。")
        new_branch = new_branch or suggest
        # 基于 source_branch 新建并切换
        info(f"新建并切换到分支：{new_branch}")
        git(["checkout", "-b", new_branch])
        source_branch = new_branch
        ok(f"已切换到特性分支：{source_branch}")
    ok(f"源分支: {source_branch}  →  目标分支: {target_branch}")

    # 提前查 fork 关系（供 [3/5] 查 PR 模板 + [5/5] 建 PR 复用，避免重复 API 调用）
    repo_info = api.get_repo(owner, repo)
    is_dry = isinstance(repo_info, dict) and repo_info.get("_dry_run")
    if is_dry:
        info("[dry-run] 跳过 fork 关系查询，构造模拟上游。")
        upstream_owner, upstream_repo = "DRYRUN_UPSTREAM_OWNER", "DRYRUN_UPSTREAM_REPO"
    else:
        if not repo_info:
            die("无法获取仓库信息。")
        parent = repo_info.get("parent")
        if not parent:
            die(f"{owner}/{repo} 不是 fork 仓库（响应中无 parent 字段），无法跨仓提 PR。")
        upstream_owner, upstream_repo = parse_parent(parent)
        if not upstream_owner or not upstream_repo:
            die(f"无法从 parent 字段解析上游仓库路径：{parent}")
        info(f"fork 仓库：{owner}/{repo}，上游：{upstream_owner}/{upstream_repo}")

    # [3/5] 收集 PR 标题/描述（智能默认）
    step(3, TOTAL, "准备 PR 标题与描述...")
    # 默认标题 = 最新 commit subject
    last_subject = git(["log", "-1", "--format=%s"], check=False) or ""
    # 默认描述：优先用上游仓库的 PR 模板，无模板则回退到 commit 列表
    ahead_log = git(["log", "--oneline", f"origin/{target_branch}..HEAD"], check=False) or ""
    default_desc = None
    # 查 PR 模板（三级回退：上游 → fork → None），仅非 dry-run
    template = None
    template_source = None
    if not is_dry:
        template, template_source = get_pr_template(api, upstream_owner, upstream_repo, owner, repo)
    if template:
        info(f"已获取 PR 模板（来源：{template_source}），作为描述默认值（可修改）")
        default_desc = template
    elif ahead_log:
        lines = ahead_log.splitlines()
        default_desc = "本分支包含以下提交：\n" + "\n".join(f"- {l}" for l in lines)

    if last_subject:
        info(f"最新提交：{last_subject}")
    if ahead_log:
        info(f"本分支领先 origin/{target_branch} 共 {len(ahead_log.splitlines())} 个提交")
    else:
        info(f"本分支相对 origin/{target_branch} 无领先提交（或尚未 fetch）")

    # --git commit 路由：标题默认值从 -m 提取（因用户 commit 在 [4/5] 才执行，[3/5] 取不到）
    if route_key == "commit":
        title_default = extract_commit_msg(git_args) or last_subject
    else:
        title_default = last_subject
    title = prompt_default("PR 标题", title_default)
    if not title:
        die("PR 标题不能为空。")
    description = prompt_multiline("PR 描述", default_desc)

    # [4/5] 提交 + 推送
    step(4, TOTAL, "提交并推送到 fork...")
    # 子步骤A+B：暂存 + 提交
    if args.no_commit:
        info("已指定 --no-commit，跳过自动提交。")
    else:
        # 检查是否有未提交改动
        status = git(["status", "--porcelain"], check=False) or ""
        if status:
            # --git add 路由：用用户命令替换 git add -A
            if route_key == "add":
                run_user_git(git_args)
            else:
                git(["add", "-A"])
            # --git commit 路由：用用户命令替换自动 commit
            if route_key == "commit":
                run_user_git(git_args)
            else:
                commit_msg = args.commit_msg or title
                proc = subprocess.run(
                    ["git", "commit", "-m", commit_msg],
                    capture_output=True, text=True, encoding="utf-8", errors="replace",
                    cwd=_REPO_DIR,
                )
                if proc.returncode != 0:
                    die(f"git commit 失败：{(proc.stderr or '').strip()}")
                ok(f"已提交：{commit_msg}")
        else:
            # 无未提交改动，但 --git commit/add 仍执行（用户可能想 amend 或 add 特定文件）
            if route_key == "add":
                run_user_git(git_args)
            elif route_key == "commit":
                run_user_git(git_args)
            else:
                info("无未提交改动，跳过 commit。")

    # 子步骤C+D+E：同步远端（fetch + 判定 + rebase）
    # --git pull 路由：用 pull 替换整个 fetch+rebase 同步逻辑
    # --git fetch 路由：仅替换 fetch，保留 behind 判定 + rebase
    # --git rebase/merge 路由：跳过 behind 判定，强制执行用户命令
    if route_key == "pull":
        run_user_git(git_args)
    else:
        if route_key == "fetch":
            run_user_git(git_args)
            fetch_failed = False
        else:
            info(f"同步远端：git fetch origin {source_branch} ...")
            fetch_out = git(["fetch", "origin", source_branch], check=False)
            fetch_failed = (fetch_out is None)
        if fetch_failed:
            warn("fetch origin 失败（可能是新分支远端尚不存在），继续尝试 push。")
        else:
            behind = git(["rev-list", "--count", f"HEAD..origin/{source_branch}"], check=False) or "0"
            behind = behind.strip()
            if behind.isdigit() and int(behind) > 0:
                ahead = git(["rev-list", "--count", f"origin/{source_branch}..HEAD"], check=False) or "0"
                info(f"本地落后远端 {behind} 个提交，领先 {ahead.strip() if ahead.strip().isdigit() else '?'} 个，执行 rebase ...")
                # --git rebase/merge 路由：用用户命令替换
                if route_key in ("rebase", "merge"):
                    run_user_git(git_args)
                else:
                    rebase_proc = subprocess.run(
                        ["git", "rebase", f"origin/{source_branch}"],
                        capture_output=True, text=True, encoding="utf-8", errors="replace",
                        cwd=_REPO_DIR,
                    )
                    if rebase_proc.returncode != 0:
                        stderr = (rebase_proc.stderr or "").strip()
                        stdout = (rebase_proc.stdout or "").strip()
                        detail = stderr or stdout
                        # 保存断点：rebase 待解决，用户解完冲突后可 --resume 续跑
                        save_session(build_session_state(
                            "REBASE_PENDING",
                            _REPO_DIR=_REPO_DIR,
                            owner=owner, repo=repo,
                            source_branch=source_branch, target_branch=target_branch,
                            title=title, description=description,
                            commit_sha=git(["rev-parse", "HEAD"], check=False) or "",
                            args_dry_run=args.dry_run, args_draft=args.draft,
                        ))
                        die(
                            f"rebase 失败，可能存在冲突：\n  {detail}\n"
                            f"请手动解决冲突后执行：\n"
                            f"    git add <冲突文件>\n"
                            f"    git rebase --continue\n"
                            f"解决后运行：python gitcode_pr.py --resume  ← 自动从 push 步骤继续\n"
                            f"或放弃 rebase：git rebase --abort"
                        )
                    ok(f"已 rebase 到 origin/{source_branch}")
            else:
                # 不落后，但 --git rebase/merge 路由仍强制执行用户命令
                if route_key in ("rebase", "merge"):
                    run_user_git(git_args)
                else:
                    info("本地与远端同步（或仅领先），无需 rebase。")

    # 子步骤F：推送
    # --git push 路由：用用户命令替换
    if route_key == "push":
        run_user_git(git_args)
    else:
        push_out = git(["push", "-u", "origin", source_branch], check=False)
        if push_out is None:
            proc = subprocess.run(
                ["git", "push", "-u", "origin", source_branch],
                capture_output=True, text=True, encoding="utf-8", errors="replace",
                cwd=_REPO_DIR,
            )
            stderr = (proc.stderr or "").strip()
            if "non-fast-forward" in stderr or "rejected" in stderr or "fetch first" in stderr:
                die(f"推送被拒绝（非 fast-forward）：\n  {stderr}\n请先 git pull --rebase origin {source_branch} 再重试。")
            die(f"推送失败：\n  {stderr}")
        ok(f"已推送到 origin/{source_branch}")

    # [5/5] 创建跨 fork PR
    step(5, TOTAL, "创建跨 fork PR...")
    # fork 关系已在 [2/5] 后提前查询，这里直接复用 upstream_owner/upstream_repo
    # （is_dry/upstream_owner/upstream_repo 均已就绪）

    # 跨 fork PR 的 head 格式（创建 POST 用）：
    #   path_with_namespace:branch（如 myuser/myrepo:feature-x）
    head_create = f"{owner}/{repo}:{source_branch}"

    # 查重：查上游仓库所有 open PR，在本地按 head/base 匹配
    # 不依赖服务端 head 过滤（GitCode 的 head 过滤格式不确定，之前查重失效导致重复创建）
    existing_prs = []
    if not is_dry:
        info("检查是否已存在同类 PR...")
        all_open = api.list_open_pulls(upstream_owner, upstream_repo)
        all_open = [p for p in all_open if not (isinstance(p, dict) and p.get("_dry_run"))]
        # 本地匹配：base 等于目标分支，且 head 含源分支名
        # 注意：Gitee/GitCode v5 的 head/base 可能是 dict（含 ref/label/repo）或 string
        def branch_name(field):
            """从 head/base 字段提取分支名，兼容 dict 和 string。"""
            if isinstance(field, dict):
                # dict 形式：{"ref": "master", "label": "cann:master", ...}
                return (field.get("ref") or field.get("label") or "").strip()
            if isinstance(field, str):
                return field.strip()
            return ""
        def head_label(field):
            """从 head 字段提取完整 label（含 owner 信息），用于跨 fork 匹配。"""
            if isinstance(field, dict):
                return (field.get("label") or field.get("ref") or "").strip()
            if isinstance(field, str):
                return field.strip()
            return ""
        for p in all_open:
            if not isinstance(p, dict):
                continue
            p_base = branch_name(p.get("base"))
            p_head_label = head_label(p.get("head"))
            p_head_ref = branch_name(p.get("head"))
            # base 的 ref 必须等于目标分支
            if p_base != target_branch:
                continue
            # head 匹配：ref 等于源分支，或 label 以 ":源分支" 结尾（跨 fork 标识）
            if p_head_ref == source_branch or p_head_label.endswith(f":{source_branch}"):
                existing_prs.append(p)

    if existing_prs:
        existing = existing_prs[0]
        ex_number = existing.get("number", "?")
        ex_url = existing.get("html_url") or ""
        ex_title = existing.get("title", "")
        # 兜底：API 响应无 html_url 时自己拼
        if not ex_url and ex_number != "?":
            ex_url = f"{WEB_HOST}/{upstream_owner}/{upstream_repo}/pulls/{ex_number}"
        warn(f"已存在同类 open PR（#{ex_number}），不重复创建。")
        if ex_url:
            print(f"  链接：{ex_url}")
        print(f"  标题：{ex_title}")

        # 询问是否用本次的标题/描述更新已有 PR
        update = input("\n是否用本次的标题/描述更新该 PR？[y/N]: ").strip().lower()
        if update in ("y", "yes"):
            if not is_dry:
                api.update_pull(upstream_owner, upstream_repo, ex_number, title=title, body=description)
                ok("已更新已有 PR 的标题与描述。")
            else:
                info("[dry-run] 跳过更新。")
        else:
            info("保持原 PR 不变。")
        clear_session()  # 流程结束，清除断点
        return

    # 不存在同类 PR，创建新的
    pr = api.create_pull(
        upstream_owner=upstream_owner,
        upstream_repo=upstream_repo,
        title=title,
        head=head_create,
        base=target_branch,
        body=description,
        draft=args.draft,
    )

    if isinstance(pr, dict) and pr.get("_dry_run"):
        print(f"\n{Style.YELLOW}[dry-run] 未实际创建 PR。去掉 --dry-run 后将真正提交。{Style.RESET}")
        return

    web_url = pr.get("html_url") or ""
    number = pr.get("number", "?")
    state = pr.get("state", "?")
    # 兜底：API 响应无 html_url 时，用 上游owner/repo + number 自己拼
    if not web_url and number != "?":
        web_url = f"{WEB_HOST}/{upstream_owner}/{upstream_repo}/pulls/{number}"
    print()
    ok(f"PR 已创建：{web_url}")
    print(f"  number: {number}    state: {state}")
    clear_session()  # 流程成功完成，清除断点
    # 只打印链接，不自动开浏览器


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print(f"\n{Style.YELLOW}已取消。{Style.RESET}")
        sys.exit(130)
