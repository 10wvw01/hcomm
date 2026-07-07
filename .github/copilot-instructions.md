# HCOMM 项目 Copilot 指南

本文件为 GitHub Copilot / OpenCode 在本仓库工作的**通用上下文与规则**。
针对 C/C++ 源文件的编码细则见 [`.github/instructions/cpp.instructions.md`](./instructions/cpp.instructions.md)（自动按文件类型生效）。
构建、安装与测试步骤以 [`docs/zh/build/build.md`](../docs/zh/build/build.md) 和 [`CMakePresets.json`](../CMakePresets.json) 为准；提交前流程见 [`docs/zh/build/pre-commit-guide.md`](../docs/zh/build/pre-commit-guide.md)；架构约束见 [`AGENTS.md`](../AGENTS.md) 与 [`docs/zh/architecture/architecture-brief.md`](../docs/zh/architecture/architecture-brief.md)。

---

## 1. 项目背景

- **领域**: 昇腾（Ascend）AI 加速器生态、CANN 计算框架、集合通信（AllReduce / Broadcast / AllGather / ReduceScatter 等）。
- **本仓库**: HCOMM（Huawei Communication）—— HCCL 的通信基础库，提供通信域与通信资源管理能力，是 CANN 集合通信栈的底层基座。HCCL = HCCL 算子库（`cann/hccl`）+ HCOMM 通信基础库（本仓 `cann/hcomm`），两仓通过 `dlsym` 动态加载解耦。
- **核心模块**:
  - `src/base_comm/` — 基础通信层（L3，最底层）：原语、资源管理、设备/通道/内存。
  - `src/coll_communicator_mgr/` — 集合通信域管理 HCCM（L2）：`api_c_adpt`、`communicator`、`resource_mgr`、`rank_graphs`、`dfx`、`common`。
  - `src/legacy/` — 历史兼容目录，**不承接新特性**，仅 bug 修复与兼容维护。

## 2. 技术栈

- **构建系统**: CMake 3.16+，多预设（`pkg-device` / `host-pkg` / `full-device` / `full-hccd` / `host-full` / `ut` / `st`）。
- **目标平台**: Device (`aarch64-target-linux-gnu`) + Host (`x86_64`)。
- **语言**: C++（主体，C++17）、C（API 适配）、Python（工具）。
- **关键依赖**: OpenSSL、rdma-core、urma(ubengine)、hcomm_utils、securec、CANN runtime/acl。

## 2.1 代码结构与落点

- **新特性优先落 `src/base_comm/` 或 `src/coll_communicator_mgr/`**：按分层归属选择落点。
- **`src/legacy/` 仅历史兼容**：禁止在 legacy 新增功能/算子/接口；仅 bug 修复与兼容维护。
- **通信域与资源管理**：入口在 `src/coll_communicator_mgr/communicator/impl/`、`src/coll_communicator_mgr/resource_mgr/`。
- **基础通信原语/资源**：入口在 `src/base_comm/primitives/`、`src/base_comm/resources/`。
- **公开接口/ABI**：优先查看 `include/`、`pkg_inc/`、`docs/zh/api_ref/`、`docs/zh/comm_op_dev_guide/`，不要从实现细节反推接口语义。

## 3. 架构约束（硬性，不可违反）

改动 `src/`、`include/`、`pkg_inc/` 前必须对照 [`AGENTS.md`](../AGENTS.md) 第 3 节：

- **分层依赖方向**：上层依赖下层，下层不能反向依赖上层（`base_comm` ↛ `coll_communicator_mgr`；两者 ↛ `coll_comm_ops`）。禁止下层 `#include` 上层头文件。
- **控制面/数据面分离**：资源管理、拓扑查询（控制面）与数据搬运/同步（数据面）接口独立演进、互不耦合。
- **HCCL 与 HCOMM 解耦**：HCOMM 不得 `#include` HCCL 私有头；不得引入对 `cann/hccl` 的编译期硬依赖；跨仓调用走符号表 + `dlsym`。
- **legacy 不持续演进**：禁止在 `src/legacy/` 新增特性。

## 4. 总体行为准则

- **代码风格**: 严格遵循《华为 C/C++ 语言编程规范》与《安全编程规范》。
- **格式化要求**: C/C++ 代码以仓库根目录 `.clang-format` 为唯一格式真源（120 列、4 空格、指针右对齐、K&R 大括号）；新增或修改 `*.{h,hpp,c,cc,cpp,cxx,inc}` 后，提交前对变更文件执行 `clang-format -i`，避免 pre-commit 因格式失败。
- **生成代码前**: 先读相邻文件了解既有命名/缩进/注释风格，与之保持一致。
- **修改范围**: 只改用户要求的内容；不顺手重构、不批量加注释、不"美化"无关代码。
- **错误处理**: 系统边界处必须检查返回值并记录日志；内部 helper 不要为不可能的情况做防御。
- **依赖**: 不引入新第三方库，除非用户明确同意。
- **平台差异**: 区分 device/host 代码路径；device 侧避免使用 host-only API。

## 5. 构建与校验

```bash
# 默认包构建（device + host 分阶段）
cmake --preset pkg-device  && cmake --build --preset build-pkg-device  --parallel 8
cmake --preset host-pkg    && cmake --build --preset build-host-pkg    --parallel 8

# 全量包构建（device + hccd + host）
cmake --preset full-device && cmake --build --preset build-full-device --parallel 8
cmake --preset full-hccd   && cmake --build --preset build-full-hccd   --parallel 8
cmake --preset host-full   && cmake --build --preset build-host-full   --parallel 8

# UT / ST
cmake --workflow --preset build-ut-test
cmake --preset ut && cmake --build --preset build-ut

# clang-tidy（变更文件）
HCOMM_CLANG_TIDY_DISABLE=1 HCOMM_CLANG_TIDY_SCOPE=changed bash scripts/clang_tidy_precommit.sh
```

- 以 `CMakePresets.json` 为构建配置真源；能用 preset 时不要手写新的 CMake 目录结构。
- 本仓库常同时存在 `hcomm_9402-build/build_pkg_host/`、`hcomm_9402-build/build_pkg_device/`、`hcomm_9402-build/build_ut/` 等多个 `compile_commands.json`（构建目录在仓外同级 `../hcomm_9402-build/`）；做静态分析或跳转定位时，先确认当前工具使用的是与目标代码一致的 build 目录。
- 若任务只涉及 host 或 device 一侧，优先使用对应 preset 验证，避免无关平台噪音。
- 传统入口 `bash build.sh --pkg` / `--full` / `-u` / `-s` 仍可用，与 preset 等价。

提交前自检：
- [ ] 命名/缩进/行长符合规范
- [ ] 公开接口有 Doxygen 注释
- [ ] 边界检查、资源 RAII、返回值检查
- [ ] clang-tidy 无新增警告
- [ ] 至少一个相关 preset 编译通过

## 6. 文档与注释语言

- 中文注释/中文回复均可；公开 API 注释推荐**中文 + Doxygen 标签**。
- 提交信息使用祈使句，可中可英，但保持单个 PR 内一致。
- `docs/**` 下的功能/子功能/小功能设计文档，优先遵循 [`.github/instructions/doc-srs-sd-sc.instructions.md`](./instructions/doc-srs-sd-sc.instructions.md) 的 **SRS / SD / SC** 组织模板。

## 7. 不要做的事

- 不要为单个改动新建 markdown 文档汇报工作。
- 不要在未读文件的情况下臆测函数签名。
- 不要使用 `--no-verify` 绕过钩子；不要 `git push --force` 已发布分支。
- 不要修改 `third_party/`、`externel_depends/` 等第三方源码。
- 不要把 host-only 头文件包含进 device 翻译单元。
- 不要在 `src/legacy/` 新增功能/算子/接口。

## 8. 可复用专项 instruction

- 代码检视 / PR review：优先遵循 [`.github/instructions/reviewing-gitcode.instructions.md`](./instructions/reviewing-gitcode.instructions.md)
- 单元测试生成与调试：优先遵循 [`.github/instructions/ut-generation.instructions.md`](./instructions/ut-generation.instructions.md)
- DFX triage：优先遵循 [`.github/instructions/dfx-triage.instructions.md`](./instructions/dfx-triage.instructions.md)
