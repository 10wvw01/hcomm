@AGENTS.md

## Claude Code Notes

- 本仓库通用规则以 `AGENTS.md` 为准；本文件只是 Claude Code 兼容入口。
- 如需确认 Claude 已加载项目记忆，可使用 `/memory` 查看。
- 不要把 `AGENTS.md` 的全文复制到本文件，避免规则漂移。
- Claude 专属的临时个人偏好请放在未提交的 `CLAUDE.local.md`；跨工具的个人偏好用 `AGENTS.local.md`（均已 gitignore，符合业界 `*.local.md` 约定）。
- 改动 `src/` 前务必先阅读 [`docs/zh/architecture/architecture-brief.md`](./docs/zh/architecture/architecture-brief.md) 的「软件架构约束说明」章节。
