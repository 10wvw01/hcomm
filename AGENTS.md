# HCOMM Agent 规则

## 1. 适用范围与入口

- 面向 Codex / OpenCode / Claude Code / Cursor / Windsurf / OpenClaw / Trae 等全部 AI 编程工具。
- **AGENTS.md 是唯一主入口**；`CLAUDE.md` 仅作 Claude Code 兼容薄包装，不复制本文件全文。
- 子目录如存在自己的 `AGENTS.md`，以更近的文件补充本文件；冲突时先遵守用户当前明确要求，再遵守更近的子目录规则。
- 本文件约束所有 AI Agent 在 HCOMM 仓内的编码、重构与文档行为；与 `CONTRIBUTING.md`、`SECURITY.md`、`OAT.xml`、`.clang-format`、`blacklist.txt`、`classify_rule.yaml` 共同构成仓库规范。

## 2. 仓库定位

HCOMM（Huawei Communication）是 HCCL 的通信基础库，提供通信域以及通信资源的管理能力，是 CANN 集合通信栈的底层基座。

**关键特性**：

- 支持昇腾设备上的多种通信引擎（AICPU_TS、CPU_TS、AIV、CCU），充分发挥硬件能力。
- 支持多种通信协议，包括 PCIe、HCCS、RDMA/RoCE、UB 等。
- 通信平台与通信算子开发解耦，支持通信算子的独立开发、构建与部署。
- 控制面（拓扑查询、资源管理）与数据面（数据搬运、同步）分离。

**软件组成**：HCCL = HCCL 集合通信算子库（独立仓库 `cann/hccl`）+ HCOMM 通信基础库（本仓 `cann/hcomm`）。两仓通过 `dlsym` 动态加载解耦，可独立编译、独立版本演进。

**版本**：见 `version.cmake`（当前 9.1.0），构建/运行依赖 `runtime`、`metadef`、`bisheng-compiler`、`asc-devkit`（同主次版本）。

## 3. 软件架构与架构约束（核心）

> **架构权威来源**：[`docs/zh/architecture/architecture-brief.md`](./docs/zh/architecture/architecture-brief.md)
>
> 任何 AI Agent 在改动 `src/`、`include/`、`pkg_inc/` 之前，**必须先阅读该文档**的「3 软件分层逻辑」与末尾「软件架构约束说明」章节。本节是其约束的提炼，原文为准。

### 3.1 分层架构

| 软件层次 | 职责 | 代码仓位置 |
|----|------|--------|
| HCCL 集合通信算子 | 算子入口 → 算法选择 → 算法执行 | `cann/hccl` |
| HCOMM 集合通信域管理（HCCM） | 通信域 + 拓扑管理 + 资源管理 | 本仓 `src/coll_communicator_mgr` |
| HCOMM 基础通信 | 资源管理 + 通信原语执行 | 本仓 `src/base_comm` |

依赖方向自上而下：`coll_comm_ops`（hccl 算子）→ `coll_communicator_mgr`（HCCM）→ `base_comm`（基础通信）。

### 3.2 架构约束（硬性，不可违反）⭐

| 约束 | 原文要求 | AI Agent 行为要求 |
|------|---------|------------------|
| **分层依赖方向** | 上层依赖下层，下层不能反向依赖上层：`base_comm` 不能反向依赖 `coll_communicator_mgr`；`coll_communicator_mgr` 与 `base_comm` 不能反向依赖 `coll_comm_ops` | 禁止下层 `#include` 上层头文件；禁止下层调用上层接口；新增类/函数时先判定所属层级，只能调用同层或更下层 |
| **控制面/数据面分离** | 资源管理、拓扑查询属控制面；数据搬运（Write/Read/Reduce）与同步（Notify）属数据面；两层接口独立演进、互不耦合 | 不得在数据面原语中引入控制面资源管理的强耦合；控制面接口不得依赖具体数据面算子实现 |
| **HCCL 与 HCOMM 解耦** | HCCL 算子通过 `dlsym` 动态加载 HCOMM 接口，两仓可独立编译、独立版本演进 | HCOMM 不得 `#include` HCCL 私有头文件；不得引入对 `cann/hccl` 的编译期硬依赖；跨仓调用一律走声明好的符号表 + `dlsym` |
| **legacy 不持续演进** | `legacy/` 仅用于历史版本兼容，不承接新特性；新能力一律落在标准目录 | **禁止在 `src/legacy/` 下新增功能、新算子、新接口**；legacy 仅允许 bug 修复与兼容性维护；新特性落 `src/base_comm/` 或 `src/coll_communicator_mgr/` |

> 违反上述任意一条的改动，应在 PR 描述中显式说明理由并标注架构影响；否则 Committer 将打回。

### 3.3 对外 API 分层

| 层次 | 接口头文件 | 面向 | 职责概述 |
|------|------|------|---------|
| L1 | HCCL 算子（`hccl.h`，位于 `cann/hccl`） | AI 框架适配层 | AllReduce 等标准集合通信算子入口 |
| L2-comm | HCOMM 通信域（`include/hccl/hccl_comm.h`） | 框架适配层 | 通信域创建 |
| L2-res-rank_graph | HCOMM 集合通信域管理（`include/hccl/hccl_res.h`、`include/hccl/hccl_rank_graph.h`） | 算子开发者 | 拓扑查询、资源（Thread/Channel）获取 |
| L3-prim | HCOMM 基础通信原语（`include/hcomm_primitives.h`） | 算子开发者、通信库开发者 | 数据搬运（Write/Read/Reduce）+ 同步（Notify） |
| L3-res | HCOMM 基础通信资源（`include/hcomm_res.h`、`include/hcomm_res_defs.h`） | 通信库开发者 | 通信设备/通道/内存等基础资源的获取与管理 |
| CCU | CCU 通信算子开发接口（`include/ccu/`，如 `ccu_primitives.hpp`、`ccu_res.h`、`ccu_launch.h`） | CCU 算子开发者 | CCU 加速单元的指令下发与数据搬运 |

- `include/` 是对外公开头文件，变更需保证向后兼容。
- `pkg_inc/` 是包间接口头文件（`pkg_inc/hccl/`、`pkg_inc/hcomm/`），仅供 HCOMM↔HCCL 之间使用，不对外承诺稳定。
- L2-res-rank_graph + L3-prim 是**新开放的算子编程接口**，面向自定义通信算子开发；L3-res + L3-prim 是**通信库开发接口**。

## 4. 目录结构

```text
hcomm/
├── src/                              # 源码目录
│   ├── base_comm/                    # 基础通信层（L3，最底层，不可反向依赖上层）
│   │   ├── common/                   # 公共基础功能（含 device）
│   │   ├── primitives/               # 通信原语：aicpu / aiv / api_c_adpt
│   │   └── resources/                # 通信资源：ccu / comm_engine_res / endpoint_pairs
│   │                                 #   / endpoints / hccp / reged_mems / southbound_adpt
│   ├── coll_communicator_mgr/        # 集合通信域管理 HCCM（L2，依赖 base_comm）
│   │   ├── api_c_adpt/               # C 接口适配（dev / resource）
│   │   ├── common/                   # 公共基础功能（含 loggers）
│   │   ├── communicator/             # 通信域（device / group_schedule_mgr）
│   │   ├── dfx/                      # 维测（cluster_monitor / ns_recovery / profiling / taskException）
│   │   ├── rank_graphs/             # 拓扑管理
│   │   └── resource_mgr/             # 资源管理（local / remote）
│   └── legacy/                       # ⚠️ 历史版本兼容目录，不承接新特性
│       ├── ascend910/                # A2 & A3 兼容代码
│       └── ascend950/                # A5 旧流程兼容代码
├── include/                          # 对外头文件（hccl/、ccu/、hcomm_primitives.h 等）
├── pkg_inc/                          # 包间接口头文件（hccl/、hcomm/）
├── test/                             # 测试代码（ut / st / stub / hccl_vm / legacy）
├── docs/                             # 资料文档
├── examples/                         # 样例代码
├── cmake/                            # CMake 构建模块
├── scripts/                          # 工具脚本（含 OAT 合规检查）
├── build.sh                          # 一键编译构建脚本
├── CMakeLists.txt                    # 主 CMake 构建文件
├── version.cmake                     # 版本与依赖声明
├── .clang-format                     # 代码风格配置
├── .pre-commit-config.yaml           # pre-commit 钩子（clang-format + OAT）
├── OAT.xml                           # 开源合规扫描配置
├── classify_rule.yaml                # 代码分类与检视规则
├── blacklist.txt                     # 排除检视的文件清单
├── CONTRIBUTING.md                   # 贡献指南
└── SECURITY.md                       # 安全声明
```

> 目标目录结构（含 `experimental/` 试验性代码目录规划）见架构文档 [`architecture-brief.md`](./docs/zh/architecture/architecture-brief.md) 第 3.2 节。

## 5. 构建系统

### build.sh 命令选项

| 命令 | 用途 |
|------|------|
| `bash build.sh` 或 `bash build.sh --pkg` | 编译 host 包（默认） |
| `bash build.sh --pkg --full` | 编译 host + device 全量包 |
| `bash build.sh -u` 或 `bash build.sh --ut` | 编译并运行 UT |
| `bash build.sh -s` 或 `bash build.sh --st` | 编译并运行 ST |
| `bash build.sh --noexec` | 配合 `--ut`/`--st` 使用：编译测试但不执行用例 |
| `bash build.sh --open_hccl_test` | 编译 open_hccl_test |
| `bash build.sh --executor_hccl_test` | 编译 executor_hccl_test |
| `bash build.sh --aicpu` | 仅编译 aicpu 相关目标 |
| `bash build.sh --build_aarch` | 切换到 aarch64 工具链交叉编译 |
| `bash build.sh --asan` | 启用 AddressSanitizer |
| `bash build.sh --cov` | 启用 GCOV 覆盖率 |
| `bash build.sh --noclean` | 不清理 build 目录（增量构建） |
| `bash build.sh --ccache <program>` | 指定 ccache 程序路径（参数已解析，当前版本未实际启用） |
| `bash build.sh --cann_3rd_lib_path=<PATH>` | 指定第三方依赖包路径（离线编译） |
| `bash build.sh -p, --package-path <PATH>` | 指定 CANN 安装路径 |
| `bash build.sh -j<N>` | 并行编译（推荐 `-j64`） |

### 输出产物

- 编译完成后在 `./build_out/` 生成 `cann-hcomm_<version>_linux-<arch>.run` 软件包（`<arch>` 为 `x86_64` 或 `aarch64`）。
- 包含子包：`cann-hcomm-compat.tar.gz`（兼容升级包）、`cann-hccd-compat.tar.gz`（DataFlow 兼容包）、`aicpu_hcomm.tar.gz`（AI CPU 通信基础包）。

### 构建环境

- 编译前需安装 CANN Toolkit 并 `source set_env.sh`；运行态还需驱动、固件与 ops 算子包。
- 前置依赖：python ≥ 3.7.0、gcc/g++ 7.3.0–13.3.x、cmake ≥ 3.16.0、pkg-config ≥ 0.29.1、patch ≥ 2.7.0。
- 详细指南见 [`docs/zh/build/build.md`](./docs/zh/build/build.md)。

## 6. 编码规范

- **CANN 社区编码规范**：<https://gitcode.com/cann/community/tree/master/contributor/coding-standards>
- **`.clang-format`**：4 空格缩进、120 列宽、K&R 大括号（函数体换行）、指针右对齐（`int *p`）、`SortIncludes: false`、`UseTab: Never`、`ColumnLimit: 120`。
- **pre-commit**（`.pre-commit-config.yaml`）：`clang-format v16.0.0` + OAT 合规检查（`scripts/oat_check.sh`）。提交前请参考 [`docs/zh/build/pre-commit-guide.md`](./docs/zh/build/pre-commit-guide.md)。
- **C++ 标准**：C++14；CMake ≥ 3.16.0。
- **命名约定**：`snake_case_`（成员变量后缀下划线）/ `PascalCase`（类名）/ `kPascalCase`（常量）/ `UPPER_SNAKE_CASE`（宏）。
- **include 顺序**（`.clang-format` IncludeCategories）：系统头 `<...>` 优先级 3，`"hccl..."` 优先级 2，其余 1；不自动排序。
- **合规**：所有新增源文件须带 CANN-2.0 许可头（参考 `OAT.xml` 与现有文件）；第三方依赖更新须同步 `Third_Party_Open_Source_Software_List.yaml` 与 `Third_Party_Open_Source_Software_Notice`。

## 7. 贡献流程

详见 [`CONTRIBUTING.md`](./CONTRIBUTING.md)。要点：

- **简单问题**：查询/认领 Issue → 修改代码（含回归测试）→ 提交 PR → Committer 检视 → `/lgtm` + `/approve` 合入。
- **新功能/新特性**：提交 Requirement Issue → SIG 组决策（`accepted` 标签）→ 系统方案设计 → 在 `docs/zh/rfcs/` 撰写 RFC（参考 `docs/zh/rfcs/0000-template.md`）→ RFC 评审合入 → 按 RFC 实现（含 UT + ST）→ 检视合入。
- **所有 PR 必须关联 Issue**；PR 描述按 `.gitcode/PULL_REQUEST_TEMPLATE.zh-CN.md` 模板填写。
- 涉及新增特性/接口/配置参数/流程修改，须先通过 Issue 方案讨论，否则可能被拒绝合入。
- SIG 工作会议：<https://etherpad-cann.meeting.osinfra.cn/p/sig-hccl>

## 8. 源码架构导览

### `src/base_comm/` — 基础通信层（L3，最底层）

- `common/`：基础通信层公共组件（含 device 适配）。
- `primitives/`：通信原语实现。`aicpu/`（AICPU_TS 引擎）、`aiv/`（AIV 引擎）、`api_c_adpt/`（C 接口适配，对接 `include/hcomm_primitives.h`）。
- `resources/`：通信资源管理。`endpoints/`（通信设备 Endpoint）、`endpoint_pairs/`（含 `channels/` 数据通道）、`reged_mems/`（注册通信内存 CommMem）、`comm_engine_res/`（通信引擎 CommEngine 资源）、`ccu/`（CCU 资源）、`hccp/`（HCCP 协议）、`southbound_adpt/`（南向适配）。

### `src/coll_communicator_mgr/` — 集合通信域管理 HCCM（L2）

- `api_c_adpt/`：C 接口适配（`dev/`、`resource/`），对接 `include/hccl/hccl_res.h`、`hccl_comm.h`。
- `communicator/`：通信域实现（`device/`、`group_schedule_mgr/` 组调度）。
- `rank_graphs/`：RankGraph 拓扑模型管理（Node/Endpoint/Edge/Link/Channel/Fabric/TopoInstance）。
- `resource_mgr/`：资源管理（`local/`、`remote/`）。
- `dfx/`：维测（`cluster_monitor/`、`ns_recovery/`、`profiling/`、`taskException/`）。
- `common/`：公共基础功能（含 `loggers/`）。

### `src/legacy/` — 历史兼容（不演进）

- `ascend910/`：A2 & A3 兼容代码（`algorithm/`、`framework/`、`hccd/`、`platform/`、`pub_inc/`）。
- `ascend950/`：A5 旧流程兼容代码（`framework/`、`interface/`、`service/`、`unified_platform/`、`local_build/`）。
- **仅 bug 修复与兼容维护，禁止新增特性**（见 3.2 节约束）。

## 9. 测试体系

| 类型 | 命令 | 目录 | 说明 |
|------|------|------|------|
| UT | `bash build.sh -u` 或 `--ut` | `test/ut/` | 单元测试，googletest 1.14.0；含 `aicpu_kfc/`、`device/`、`framework/`、`impl/`、`inter/`、`platform/` 等 |
| ST | `bash build.sh -s` | `test/st/` | 系统测试，`algorithm/` |
| stub | — | `test/stub/` | 依赖桩 |

> `build.md` 将 `--ut` 标注为"LLT 测试"（安装软件包后执行），实际即单元测试（UT）；`build.sh` 无独立 LLT 选项，`-u` 与 `--ut` 等价。

- 推送前优先本地验证 `--pkg`（编译）+ `--ut --noexec`（UT 编译）+ `--st --noexec`（ST 编译）三个目标，不能只验证 `--pkg`。
- `classify_rule.yaml` 配置：`ut_check: true`、`st_check: false`；`blacklist.txt` 列出排除检视的文件（多为 aicpu 端代码）。

## 10. 文档体系

| 目录 | 内容 |
|------|------|
| `docs/zh/architecture/` | 软件架构文档：[`architecture-brief.md`](./docs/zh/architecture/architecture-brief.md)（架构简介+约束）、`architecture.md`、`overview.md`、`base_comm/`、`coll_comm/`、`diagrams/` |
| `docs/zh/api_ref/` | API 参考：`comm_mgr_c/`、`comm_mgr_python/`、`comm_opdev/` |
| `docs/zh/build/` | 构建指南：`build.md`、`pre-commit-guide.md` |
| `docs/zh/comm_op_dev_guide/` | 通信算子开发指南：`aicpu_comm_op_dev/`、`aiv_comm_op_dev/`、`ccu_comm_op_dev/`、`prog_models_concepts/` |
| `docs/zh/rfcs/` | RFC 设计文档：`0000-template.md`、`README.md` |

## 11. Agent 工作原则

- 优先小而可审查的变更；除非用户明确要求，避免大范围重构。
- 编辑前先定位需要修改的文件，并用 3-6 条说明计划。
- 不确定 API、配置、路径或事实时，先搜索仓库或查证，不要臆造。
- 改动 `src/` 前先对照第 3.2 节架构约束：是否违反分层依赖方向？是否在 `legacy/` 新增特性？是否破坏控制面/数据面分离？是否引入对 `cann/hccl` 的编译期硬依赖？
- 严禁把密钥、token、密码、私钥、`.env` 值或凭据写入代码、日志或回复。
- 除非用户要求，不新增遥测、分析上报或额外网络调用。
- 行为变更应在项目已有测试体系下补充或更新测试；优先跑最快相关验证。
- 涉及 `src/` 目录重命名/移动时，同步检查 `CMakeLists.txt`、测试目录 include 路径、`#include` 相对路径、`classify_rule.yaml`、`blacklist.txt`，并清理 build 目录后重新验证。
- 需要执行命令时，先说明命令目的；破坏性命令、`git commit`、`git push` 必须得到用户明确许可。
- 默认用中文解释；输出保持简洁、具体、可复制。

## 12. 可用 Skills 索引

| Skill | 触发场景 |
|-------|---------|
| `hcomm-build` | 编译、测试、打包 HCOMM |
| `ascend-build` | CANN/Ascend 构建环境准备与诊断 |
| `hcomm-aicpu-build-verification` | HCOMM AICPU 构建验证 |
| `hcomm-aicpu-custom-build` | HCOMM AICPU 自定义构建 |
| `hcomm-aicpu-independent-build` | HCOMM AICPU 独立构建 |
| `hcomm-aicpu-installation-config` | HCOMM AICPU 安装配置 |
| `hcomm-aicpu-linking` | HCOMM AICPU 链接 |
| `hccl-hcomm-gitcode-workflow` | GitCode 开发全流程（Issue→PR→CI→检视→合入） |
| `hccl-hcomm-auto-review` | GitCode PR 行级自动检视 |
| `hccl-code-review` | HCCL/HCOMM 域特定深度检视（并发/生命周期） |
| `ci-repair` | CI 失败诊断与修复 |

---

*本文件由社区维护，是 HCOMM 仓 AI Agent 治理主入口。架构约束以 [`docs/zh/architecture/architecture-brief.md`](./docs/zh/architecture/architecture-brief.md) 为权威来源；贡献流程以 [`CONTRIBUTING.md`](./CONTRIBUTING.md) 为准。如有变更建议，请通过 Issue 提出。*
