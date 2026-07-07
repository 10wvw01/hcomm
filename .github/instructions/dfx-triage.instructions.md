---
applyTo: "src/coll_communicator_mgr/dfx/**,src/legacy/**/dfx/**,src/coll_communicator_mgr/communicator/impl/**,src/base_comm/resources/**"
description: "DFX 故障定位与异常排查说明（task exception / profiling / connection anomaly）"
---

# DFX triage 指引

适用于本仓库中与 DFX 故障定位、task exception、profiling、connection anomaly 相关的代码修改与排查。

## 1. 先看真源，不要重复写流程

本仓 DFX 文档尚在完善中，排查前优先阅读：

- [`AGENTS.md`](../../AGENTS.md) — 架构约束与分层落点。
- [`docs/zh/architecture/architecture-brief.md`](../../docs/zh/architecture/architecture-brief.md) — 分层与控制面/数据面边界。
- 代码路径 `src/coll_communicator_mgr/dfx/**` — DFX 现有实现入口。

若用户请求的是"理解/定位/修复"现有 DFX 行为：

- **链接到上述真源即可**，不要把整段流程复制进说明文件或代码注释。
- 只有在代码行为发生变化、旧文档不再准确时，才补充或更新文档。

## 2. task exception 排查入口

排查异常上报问题时，先确认异常属于哪类，再按对应入口追：

- **HCCM / 通信域异常**：优先从 `src/coll_communicator_mgr/communicator/impl/**`、`src/coll_communicator_mgr/dfx/**` 入口追。
- **base_comm 资源/传输异常**：优先从 `src/base_comm/resources/**`、`src/base_comm/primitives/**` 入口追。
- **legacy 异常**：只在问题明确落在旧流程时进入 `src/legacy/**/dfx/**`，不要在 legacy 新增特性。

### 2.1 关注"数据来源"而不是只看打印

排查异常上报问题时，先确认：

- 异常信息来自 **RTS/CQE/panic log/flagMem** 中的哪一类。
- 错误码转换发生在 host 侧还是 device/aicpu 侧。
- 打印函数是否只是消费数据，还是同时承担状态清理、上报、去重逻辑。

不要只改打印文本而不核对数据来源与上报路径。

## 3. profiling 排查入口

profiling 相关修改，优先对照以下位置：

- `src/coll_communicator_mgr/api_c_adpt/**` — 运行时适配层
- `src/coll_communicator_mgr/communicator/impl/**` — 通信域实现
- `src/base_comm/primitives/**` — 数据面原语

排查原则：

- 明确当前问题属于 **构造期占位**、**资源绑定**、还是 **运行时上报**。
- 修改上报字段前，先确认字段在哪一层补全。
- 不把 profiling 缓存字段误当"纯性能优化"；它们主要用于跨阶段保留语义。

## 4. connection anomaly / 故障节点探测入口

连接异常探测优先查看：

- `src/coll_communicator_mgr/communicator/impl/**`
- `src/coll_communicator_mgr/resource_mgr/**`
- `src/base_comm/resources/**`

排查时先回答三个问题：

1. **谁触发异常路径**：是 P2P enable 失败、socket 建链失败还是其他 transport 错误路径。
2. **功能是否启用**：以对应 env / config 读取函数为准。
3. **是否受设备类型限制**：当前仅支持特定 device type。

重要约束：

- 修改探测逻辑时，必须同时核对超时等待、线程生命周期和白名单清理逻辑，避免只改触发条件造成资源泄漏或刷屏。

## 5. 做新 DFX 能力时的建议

进行这类变更时：

- **优先复用现有上报链路和字段结构**，避免平行再造一套 DFX 通道。
- 若新增 feature 开关，优先与现有 env_config / config 体系保持一致。
- 若只是为定位问题补充日志，优先落在已有 DFX 入口，避免把业务逻辑和调试逻辑混在一起。

## 6. 提交前最少自检

涉及 DFX triage 的改动，提交前至少确认：

- legacy 与新框架没有混用错误的数据结构或命名风格。
- host/device/aicpu 侧错误码与状态转换链路一致。
- connection anomaly 修改后不会改变默认启停语义，除非任务明确要求。
