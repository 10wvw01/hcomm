#!/usr/bin/env python3
"""
在 GitCode PR 中发布评论
支持 Python 3.x

Token 从配置文件读取：../config.yaml
"""

import requests
import json
import argparse
import sys
from pathlib import Path

def load_config():
    """加载配置文件"""
    script_dir = Path(__file__).parent
    config_path = script_dir.parent / 'config.yaml'
    
    if not config_path.exists():
        print(f"错误: 配置文件不存在: {config_path}", file=sys.stderr)
        return None
    
    try:
        import yaml
        with open(config_path, 'r', encoding='utf-8') as f:
            return yaml.safe_load(f) or {}
    except ImportError:
        print("错误: 未安装 PyYAML，请运行: pip install pyyaml", file=sys.stderr)
        return None
    except Exception as e:
        print(f"错误: 加载配置文件失败 - {e}", file=sys.stderr)
        return None

def main():
    parser = argparse.ArgumentParser(
        description='在 GitCode PR 中发布评论',
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
示例:
  python3 post_pr_comment.py --pr_id 305 --md_file PR_305_review.md
  python3 post_pr_comment.py --pr_id 305 --md_file PR_305_review.md --repo CANN/hcomm
        """
    )
    
    parser.add_argument('--pr_id', type=int, required=True, help='PR ID')
    parser.add_argument('--md_file', type=str, required=True, help='Markdown 文档路径')
    parser.add_argument('--repo', type=str, help='仓库路径（默认: CANN/hcomm）')
    parser.add_argument('--api_base', type=str, help='API 基础 URL（默认: https://api.gitcode.com/api/v5）')
    
    args = parser.parse_args()

    # 加载配置
    config = load_config()
    if config is None:
        return 1

    gitcode_config = config.get('gitcode', {})

    # 获取 Token
    token = gitcode_config.get('token')
    if not token:
        print("错误: 配置文件中未找到 GitCode Token", file=sys.stderr)
        print("", file=sys.stderr)
        print("请在配置文件中添加 token:", file=sys.stderr)
        print("  gitcode:", file=sys.stderr)
        print("    token: your_token_here", file=sys.stderr)
        print("    repo: CANN/hcomm", file=sys.stderr)
        return 1

    # 获取配置值
    repo = args.repo or gitcode_config.get('repo', 'CANN/hcomm')
    api_base = args.api_base or gitcode_config.get('api_base', 'https://api.gitcode.com/api/v5')

    # 检查文件是否存在
    md_file_path = Path(args.md_file)
    if not md_file_path.exists():
        print(f"错误: 文件 {args.md_file} 不存在", file=sys.stderr)
        return 1

    # 读取 markdown 文档内容
    try:
        with open(md_file_path, 'r', encoding='utf-8') as f:
            md_content = f.read()
    except Exception as e:
        print(f"错误: 读取文件失败 - {e}", file=sys.stderr)
        return 1

    # 构建请求 URL
    url = f"{api_base}/repos/{repo}/pulls/{args.pr_id}/comments?access_token={token}"

    # 构建请求 payload
    payload = json.dumps({
        "body": md_content
    })
    headers = {
        'Content-Type': 'application/json',
        'Accept': 'application/json'
    }

    # 发送请求
    try:
        print(f"正在提交评论到 PR #{args.pr_id}...", file=sys.stderr)
        response = requests.post(url, headers=headers, data=payload)
        response.raise_for_status()
        
        result = response.json()
        print(f"✓ 评论已成功提交到 PR #{args.pr_id}")
        print(f"  评论ID: {result.get('id')}")
        print(f"  评论URL: {result.get('html_url')}")
        return 0
        
    except requests.exceptions.HTTPError as e:
        print(f"错误: 提交评论失败 - HTTP {e.response.status_code}", file=sys.stderr)
        try:
            error_data = e.response.json()
            print(f"  错误信息: {error_data.get('message', 'Unknown')}", file=sys.stderr)
        except:
            print(f"  响应内容: {e.response.text[:200]}", file=sys.stderr)
        return 1
        
    except requests.exceptions.RequestException as e:
        print(f"错误: 提交评论失败 - {e}", file=sys.stderr)
        return 1

if __name__ == "__main__":
    sys.exit(main())
