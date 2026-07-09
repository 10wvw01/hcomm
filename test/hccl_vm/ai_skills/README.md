# 计算网络 skills 使用指导

## 前置要求

- 已安装 [OpenCode.ai](https://opencode.ai)
- 已安装 Git

## 安装步骤

### 1. 执行安装脚本

```bash
bash /opencode/install.sh
```

### 2. 重启 OpenCode

重启 OpenCode。技能将自动可用。

验证方法：询问 "列出可用的技能"

## 使用方法

### 查找技能

使用 OpenCode 原生的 `skill` 工具列出可用技能：

```
使用 skill 工具列出技能
```

### 加载技能

使用 OpenCode 原生的 `skill` 工具加载特定技能：

```
使用 skill 工具加载 compute-network-skills/reviewing-gitcode
```

## 可用技能

### reviewing-gitcode
**描述：** 检视代码、审查PR、代码review - 从GitCode拉取指定PR的提交，进行代码检视，并将检视结果提交到指定仓库

### ut-test-checkerl2
**描述：** 本 skill 为 CheckerL2 仓库生成 UT 用例和运行报告。

### reviewing-code
**描述：** 检视本地代码、代码审计 - 对指定目录或文件进行代码检视，生成代码质量报告

## TODO
- [ ] reviewing-gitcode当前需要配合本地Hcomm_Review以及gitcode-api, 需支持配置
- [ ] plantuml部分语法错误