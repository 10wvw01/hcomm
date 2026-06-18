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
  python gitcode_pr.py --draft    # 创建草稿 MR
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
import subprocess
import sys
import urllib.parse
import urllib.request
import urllib.error
from pathlib import Path

# ============ 常量 ============

SCRIPT_NAME = "gitcode_pr.py"
CONFIG_DIR = Path.home() / ".gitcode-pr"
CONFIG_FILE = CONFIG_DIR / "config.json"
DEFAULT_HOST = "https://gitcode.com"
API_PREFIX = "/api/v1"
USER_AGENT = "gitcode-pr-tool/1.0 (+python-urllib)"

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
            return cfg
        except (json.JSONDecodeError, OSError) as e:
            warn(f"配置文件读取失败（{e}），将重新创建。")

    return init_config()


def init_config():
    """引导用户创建配置文件。"""
    print(f"\n{Style.BOLD}首次运行，需要配置 GitCode 凭证。{Style.RESET}")
    print(f"配置将写入：{CONFIG_FILE}")
    print(f"  1. 访问 {DEFAULT_HOST}/profile/personal_access_tokens 生成 PAT")
    print(f"     勾选 scope: {Style.CYAN}api{Style.RESET}（创建 MR 所必需）")
    print(f"  2. 将生成的 token 粘贴到下方（输入时不会回显）\n")

    import getpass
    token = getpass.getpass("Personal Access Token: ").strip()
    if not token:
        die("token 不能为空。")

    host = input(f"GitCode 站点地址 [{DEFAULT_HOST}]: ").strip() or DEFAULT_HOST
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

        req = urllib.request.Request(url, data=data, headers=headers, method=method)
        try:
            with urllib.request.urlopen(req, timeout=30) as resp:
                raw = resp.read().decode("utf-8", errors="replace")
                code = resp.getcode()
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

        if code == 401:
            die(f"认证失败（401）。token 无效或已过期。\n  请到 {self.host}/profile/personal_access_tokens 重新生成（勾选 api scope）。\n  详情：{detail}")
        if code == 403:
            die(f"权限不足（403）。token 可能缺少 api scope，或无权操作该仓库。\n  详情：{detail}")
        if code == 404:
            die(f"资源不存在（404）：{method} {path}\n  请确认仓库路径、fork 关系是否正确。\n  详情：{detail}")
        if code == 409:
            die(f"已存在同类 MR（409）。可能已有来自该分支的 open MR。\n  详情：{detail}")
        if code == 418:
            die(f"被 CloudWAF 拦截（418）。请稍后重试，降低请求频率。\n  详情：{detail}")
        if code == 422:
            die(f"参数校验失败（422）。\n  常见原因：分支不存在、目标分支与源分支相同、或非 fork 关系。\n  详情：{detail}")
        die(f"API 错误（{code}）：{method} {path}\n  详情：{detail}")

    def get_project(self, owner, repo):
        """GET /projects/{owner%2Frepo} —— 返回项目信息（含 forked_from_project）。"""
        encoded = urllib.parse.quote(f"{owner}/{repo}", safe="")
        return self._request("GET", f"/projects/{encoded}")

    def list_merge_requests(self, project_id, source_branch, target_branch):
        """查询某项目下已存在的 MR（跨 fork 时应在【上游项目】上查）。
        GET /projects/{id}/merge_requests?source_branch=..&target_branch=..&state=opened
        返回 MR 列表（list）；dry-run 返回 [{"_dry_run": True}]。
        """
        params = urllib.parse.urlencode({
            "source_branch": source_branch,
            "target_branch": target_branch,
            "state": "opened",
            "per_page": 20,
        })
        result = self._request("GET", f"/projects/{project_id}/merge_requests?{params}")
        # _request 对正常响应返回 dict 或 list；dry-run 返回 {"_dry_run": True}
        if isinstance(result, list):
            return result
        # dict：要么是 dry-run 标记，要么是异常已 die
        return [result] if isinstance(result, dict) and result.get("_dry_run") else []

    def update_merge_request(self, project_id, mr_iid, title=None, description=None):
        """更新已有 MR 的标题/描述。PUT /projects/{id}/merge_requests/{iid}。"""
        body = {}
        if title is not None:
            body["title"] = title
        if description is not None:
            body["description"] = description
        if not body:
            return None
        return self._request("PUT", f"/projects/{project_id}/merge_requests/{mr_iid}", body=body)

    def create_merge_request(self, fork_project_id, source_branch, target_branch,
                             title, description, target_project_id, draft=False):
        body = {
            "source_branch": source_branch,
            "target_branch": target_branch,
            "title": ("Draft: " + title) if draft else title,
            "description": description or "",
            "target_project_id": target_project_id,
        }
        return self._request("POST", f"/projects/{fork_project_id}/merge_requests", body=body)

# ============ 交互输入 ============

def prompt_default(label, default):
    """单行输入，回车采用默认值。"""
    if default:
        s = input(f"{label} [{default}]: ").strip()
        return s or default
    else:
        return input(f"{label}: ").strip()


def prompt_multiline(label, default):
    """多行输入。Windows 用 Ctrl+Z+回车 结束；Linux/macOS 用 Ctrl+D 结束。"""
    # 结束按键提示按平台区分
    if os.name == "nt":
        eof_hint = "Ctrl+Z 然后回车"
    else:
        eof_hint = "Ctrl+D"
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
            "  python gitcode_pr.py --draft      # 创建草稿 MR\n"
            "  python gitcode_pr.py --no-commit  # 跳过自动 commit\n"
            "  python gitcode_pr.py --reconfig   # 重新配置 token 等\n"
            "  python gitcode_pr.py --target develop  # 指定目标分支为 develop（跳过交互）\n"
            "  python gitcode_pr.py --commit-msg 'fix: 修复登录'  # 指定 commit 信息（不传则用 PR 标题）\n"
        ),
    )
    parser.add_argument("--dry-run", action="store_true", help="只打印将执行的 API 请求，不实际创建 PR")
    parser.add_argument("--draft", action="store_true", help="创建草稿 MR（标题加 Draft: 前缀）")
    parser.add_argument("--no-commit", action="store_true", help="跳过自动 git add/commit 步骤")
    parser.add_argument("--reconfig", action="store_true", help="重新进行首次配置（token/分支等）")
    parser.add_argument("--target", metavar="BRANCH", default=None,
                        help="目标分支（上游仓库的分支，如 master/develop）。不传则交互式输入，默认取配置的 default_target_branch")
    parser.add_argument("--commit-msg", metavar="MSG", default=None,
                        help="commit 信息。仅当有未提交改动需要自动 commit 时生效；不传则默认用 PR 标题作为 commit 信息")
    args = parser.parse_args()

    # 0. 运行时自检
    check_runtime()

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
    inside = git(["rev-parse", "--is-inside-work-tree"], allow_fail_msg="当前目录不是 git 仓库。请在 fork 仓库根目录运行。")
    if inside != "true":
        die("当前目录不是 git 仓库。")
    host, owner, repo = get_origin_info()
    ok(f"在 GitCode 仓库内：{owner}/{repo}")

    # [2/5] 分支信息
    step(2, TOTAL, "确认分支...")
    source_branch = git(["rev-parse", "--abbrev-ref", "HEAD"], allow_fail_msg="无法获取当前分支。")
    if source_branch == "HEAD":
        die("当前处于 detached HEAD，请先 checkout 到一个分支。")
    info(f"源分支（fork）：{source_branch}")
    if args.target:
        target_branch = args.target
        info(f"目标分支（来自 --target）：{target_branch}")
    else:
        target_branch = prompt_default("目标分支（上游）", cfg["default_target_branch"])

    # GitCode/GitLab 创建 MR 要求源分支 ≠ 目标分支（同名会 422）
    # 若用户正踩在目标分支上（如 master），引导新建特性分支
    if target_branch == source_branch:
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

    # [3/5] 收集 PR 标题/描述（智能默认）
    step(3, TOTAL, "准备 PR 标题与描述...")
    # 默认标题 = 最新 commit subject
    last_subject = git(["log", "-1", "--format=%s"], check=False) or ""
    # 默认描述 = 本分支相对 origin/<target> 的独有 commit
    ahead_log = git(["log", "--oneline", f"origin/{target_branch}..HEAD"], check=False) or ""
    default_desc = None
    if ahead_log:
        lines = ahead_log.splitlines()
        default_desc = "本分支包含以下提交：\n" + "\n".join(f"- {l}" for l in lines)

    if last_subject:
        info(f"最新提交：{last_subject}")
    if ahead_log:
        info(f"本分支领先 origin/{target_branch} 共 {len(ahead_log.splitlines())} 个提交")
    else:
        info(f"本分支相对 origin/{target_branch} 无领先提交（或尚未 fetch）")

    title = prompt_default("PR 标题", last_subject)
    if not title:
        die("PR 标题不能为空。")
    description = prompt_multiline("PR 描述", default_desc)

    # [4/5] 提交 + 推送
    step(4, TOTAL, "提交并推送到 fork...")
    if args.no_commit:
        info("已指定 --no-commit，跳过自动提交。")
    else:
        # 检查是否有未提交改动
        status = git(["status", "--porcelain"], check=False) or ""
        if status:
            git(["add", "-A"])
            # commit message：优先用 --commit-msg 指定，否则默认用 PR 标题
            commit_msg = args.commit_msg or title
            proc = subprocess.run(
                ["git", "commit", "-m", commit_msg],
                capture_output=True, text=True, encoding="utf-8", errors="replace",
            )
            if proc.returncode != 0:
                # pre-commit hook 失败等
                die(f"git commit 失败：{(proc.stderr or '').strip()}")
            ok(f"已提交：{commit_msg}")
        else:
            info("无未提交改动，跳过 commit。")

    # push 前同步远端：fetch + 必要时 rebase
    info(f"同步远端：git fetch origin {source_branch} ...")
    fetch_out = git(["fetch", "origin", source_branch], check=False)
    if fetch_out is None:
        # fetch 失败不致命（可能是新分支远端还没有），继续尝试 push
        warn("fetch origin 失败（可能是新分支远端尚不存在），继续尝试 push。")
    else:
        # 比较本地分支与 origin/<分支> 的领先/落后情况
        # 若本地落后远端（远端有本地没有的提交），则 rebase
        behind = git(["rev-list", "--count", f"HEAD..origin/{source_branch}"], check=False) or "0"
        behind = behind.strip()
        if behind.isdigit() and int(behind) > 0:
            ahead = git(["rev-list", "--count", f"origin/{source_branch}..HEAD"], check=False) or "0"
            info(f"本地落后远端 {behind} 个提交，领先 {ahead.strip() if ahead.strip().isdigit() else '?'} 个，执行 rebase ...")
            rebase_proc = subprocess.run(
                ["git", "rebase", f"origin/{source_branch}"],
                capture_output=True, text=True, encoding="utf-8", errors="replace",
            )
            if rebase_proc.returncode != 0:
                stderr = (rebase_proc.stderr or "").strip()
                stdout = (rebase_proc.stdout or "").strip()
                detail = stderr or stdout
                die(
                    f"rebase 失败，可能存在冲突：\n  {detail}\n"
                    f"请手动解决冲突后执行：\n"
                    f"    git add <冲突文件>\n"
                    f"    git rebase --continue\n"
                    f"或放弃 rebase：git rebase --abort\n"
                    f"解决后重新运行本工具。"
                )
            ok(f"已 rebase 到 origin/{source_branch}")
        else:
            info("本地与远端同步（或仅领先），无需 rebase。")

    # 推送
    push_out = git(["push", "-u", "origin", source_branch], check=False)
    if push_out is None:
        # push 失败，单独再跑一次拿 stderr
        proc = subprocess.run(
            ["git", "push", "-u", "origin", source_branch],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
        stderr = (proc.stderr or "").strip()
        if "non-fast-forward" in stderr or "rejected" in stderr or "fetch first" in stderr:
            die(f"推送被拒绝（非 fast-forward）：\n  {stderr}\n请先 git pull --rebase origin {source_branch} 再重试。")
        die(f"推送失败：\n  {stderr}")
    ok(f"已推送到 origin/{source_branch}")

    # [5/5] 创建跨 fork PR
    step(5, TOTAL, "创建跨 fork PR...")
    project = api.get_project(owner, repo)
    if not project or project.get("_dry_run"):
        if project and project.get("_dry_run"):
            info("[dry-run] 跳过项目信息查询，构造模拟 fork 关系。")
            fork_id = "DRYRUN_FORK_ID"
            upstream_id = "DRYRUN_UPSTREAM_ID"
        else:
            die("无法获取项目信息。")
    else:
        fork_id = project.get("id")
        forked = project.get("forked_from_project")
        if not forked:
            die(f"{owner}/{repo} 不是 fork 仓库（响应中无 forked_from_project 字段），无法跨仓提 PR。\n"
                f"若要给本仓库提 MR，请去掉跨 fork 逻辑。")
        upstream_id = forked.get("id")
        upstream_path = forked.get("path_with_namespace", "?")
        info(f"fork 项目 ID: {fork_id}，上游：{upstream_path} (ID: {upstream_id})")

    # 查重：是否已存在同源分支→目标分支的 open MR（跨 fork MR 登记在上游项目下）
    existing_mrs = []
    if not (isinstance(fork_id, str) and fork_id.startswith("DRYRUN")):
        info("检查是否已存在同类 PR...")
        existing_mrs = api.list_merge_requests(upstream_id, source_branch, target_branch)
        # 过滤掉 dry-run 标记项
        existing_mrs = [m for m in existing_mrs if not (isinstance(m, dict) and m.get("_dry_run"))]

    if existing_mrs:
        # 取第一个 open MR 复用
        existing = existing_mrs[0]
        ex_iid = existing.get("iid", "?")
        ex_url = existing.get("web_url") or existing.get("url", "")
        ex_title = existing.get("title", "")
        warn(f"已存在同类 open PR（iid: {ex_iid}），不重复创建。")
        if ex_url:
            print(f"  链接：{ex_url}")
        print(f"  标题：{ex_title}")

        # 询问是否用本次输入的标题/描述更新已有 PR
        update = input("\n是否用本次的标题/描述更新该 PR？[y/N]: ").strip().lower()
        if update in ("y", "yes"):
            if not (isinstance(fork_id, str) and fork_id.startswith("DRYRUN")):
                api.update_merge_request(upstream_id, ex_iid, title=title, description=description)
                ok("已更新已有 PR 的标题与描述。")
            else:
                info("[dry-run] 跳过更新。")
        else:
            info("保持原 PR 不变。")

        # 尝试打开已有 PR
        open_browser(ex_url)
        return

    # 不存在同类 PR，创建新的
    mr = api.create_merge_request(
        fork_project_id=fork_id,
        source_branch=source_branch,
        target_branch=target_branch,
        title=title,
        description=description,
        target_project_id=upstream_id,
        draft=args.draft,
    )

    if mr.get("_dry_run"):
        print(f"\n{Style.YELLOW}[dry-run] 未实际创建 PR。去掉 --dry-run 后将真正提交。{Style.RESET}")
        return

    web_url = mr.get("web_url") or mr.get("url")
    iid = mr.get("iid", "?")
    state = mr.get("state", "?")
    print()
    if web_url:
        ok(f"PR 已创建：{web_url}")
    else:
        ok(f"PR 已创建（iid: {iid}, state: {state}）")
    print(f"  iid: {iid}    state: {state}")

    # 尝试浏览器打开
    open_browser(web_url)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print(f"\n{Style.YELLOW}已取消。{Style.RESET}")
        sys.exit(130)
