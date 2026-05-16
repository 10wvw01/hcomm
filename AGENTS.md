# 仓库工作指引

## 构建与环境
- 本仓为 CMake/C++14 的 HCOMM/HCCL 工程；常规构建一律走根目录 `build.sh`，不要直接调 `cmake`。
- 构建强依赖 CANN toolkit，`build.sh` 解析顺序：`-p|--package-path` → `ASCEND_HOME_PATH` → `ASCEND_OPP_PATH` → `/usr/local/Ascend/ascend-toolkit/latest` → `$HOME/Ascend/ascend-toolkit/latest`，随后 source `$ASCEND_CANN_PACKAGE_PATH/set_env.sh`。默认路径不对时用 `-p <toolkit path>` 而不是改 CMake。
- 三方源码默认在 configure 阶段下载；离线构建用 `--cann_3rd_lib_path=<path>`，`hcomm_utils` 还可以放在 `utils/` 下，文件名形如 `cann-hcomm-utils_*_linux-<arch>.tar.gz`（参见 `cmake/hcomm_utils.cmake`）。
- `bash build.sh --pkg` 在打 host 包到 `build_out/cann-hcomm_<version>_linux-<arch>.run` 之前，会先在 `build_device/` 里编一遍 device kernel 包。
- `bash build.sh --pkg --full` 在 host 打包前额外构建完整 device/HCCD 包（`build_device/`、`build_hccd/`）。
- `bash build.sh --aicpu` 只编 device 侧 `ccl_kernel` / AI CPU custom 目标。
- `build.sh` 默认会 `rm -rf build/`（test/kernel 构建之外还会清 `build_out/`）；想复用已有 configure/build 树时加 `--noclean`，重复 `--ut`/`--st` 之间也用它跳过重新 configure。
- `build.sh` 的顶层 mode 标志互斥（`--ut`、`--st`、`--aicpu`、`--fwk_test_hlt[_mock]`、`--cb_test_verify`、`--full`，最后才是默认打包）。脚本按出现顺序匹配第一个 mode 后立即返回，所以只能按文档允许的方式组合（如 `--pkg --full`、`--ut --cov`、`--ut --noexec`），不要乱叠。

## 测试
- 单元测试：`bash build.sh --ut`。脚本会用 `ENABLE_TEST=on -DENABLE_UT=on` 配置，**unset `LD_LIBRARY_PATH`**，构建全部 UT 目标，然后 `ctest --stop-on-failure`，单 case 超时 1000s。
- 只编不跑：加 `--noexec`，例如 `bash build.sh --ut --noexec` 或 `bash build.sh --st --noexec`。
- UT 覆盖率：`bash build.sh --ut --cov`，结果在 `cov/`（`genhtml` 出 HTML）。依赖 `lcov`；脚本会自动检测 lcov v2+ 并切换 `--ignore-errors` 选项集。
- 系统测试：`bash build.sh --st` 跑全部 ST 任务；细粒度入口：`--open_hccl_test`、`--executor_hccl_test`、`--executor_reduce_hccl_test`、`--executor_pipeline_hccl_test`。
- legacy ST 入口（不在 `--help` 里列出）：`--legacy_all_testcase`、`--legacy_aicpu_2d_testcase`、`--legacy_ccu_2d_testcase`、`--legacy_ccu_1d_hf16p_testcase`、`--legacy_ccu_1d_testcase_part1`、`--legacy_ccu_1d_testcase_part2`、`--legacy_alg_ccu_reduce`、`--legacy_function_ut_testcase`、`--legacy_alg_testcase`。
- `--ut --noexec` 之后，进入 `build/` 跑单个 CTest 用例：`ctest -R <add_test name> --output-on-failure`；想跑单个 GoogleTest case 直接执行二进制，例如 `./build/test/hccl_utest_framework_op_base_api --gtest_filter=HcclCommInitRootInfoTest.*`。
- ST 可执行文件落在 `build/test/st/algorithm/testcase/...`，标准路径见 `test/README.md`。

## 代码格式与 Pre-commit
- pre-commit 跑 clang-format **v16** 和本地 OAT 合规检查（`bash scripts/oat_check.sh`）。流程见 `docs/build/pre-commit-guide.md`。
- 手动调用：`pre-commit run clang-format`、`pre-commit run oat-check`、`pre-commit run --all-files`。
- `scripts/oat_check.sh` 首次运行会 clone/build `../tools_oat`，缺 Java/Maven 时尝试 `sudo apt`/`yum`/`brew` 安装；失败时仅打印指引并 `exit 0`（即 commit 通过但没有合规检查）。报告写到 `oat_reports/single/result.txt`。
- 非默认的 clang-format 风格：4 空格缩进、120 列宽、自定义 brace wrapping（`AfterFunction: true`）、`SortIncludes: false`、`IndentCaseLabels: true`，`IncludeCategories` 把 `"hccl*"` 头单独分组。**不要**手工调整 include 顺序。
- 新增 C/C++/脚本必须带与现有源文件一致的 CANN Open Software License 头，否则 OAT 会拒绝。

## 源码布局
- 对外 C 头：`include/hccl/`、`include/hcomm*.h`；包间头：`pkg_inc/`；模块内部头多在 `src/pub_inc/`。
- CMake target 归属：`src/framework` 出 `hcomm`，`src/algorithm` 出 `hccl_alg`，`src/platform` 出 `hccl_plf`；`src/CMakeLists.txt` 自身定义 device 侧目标 `hccd`、`ccl_kernel_plf`（共享）和 `ccl_kernel_plf_a`（静态，输出名仍叫 `ccl_kernel_plf`）。
- HCCL 风格 API 入口在 `src/framework/op_base/src/op_base.cc`；V2 兼容实现在 `src/legacy/framework/entrance/op_base/`（`op_base_v2.cc`）。
- `src/legacy/` 仍参与现有 target 与测试的编译，**不是死代码**。
- `python/` 由 CMake 打成 wheel，文件名硬编码为 `hccl-0.1.0-py3-none-any.whl`（`python/CMakeLists.txt`）；只有内嵌的 `sys_version.py` 才会从 `version.cmake` 的 `set_cann_package(hcomm VERSION ...)` 重新生成。

## 样例与运行时注意
- 样例工程构建：`bash build.sh --cb_test_verify`（驱动 `examples/build.sh`），或在某个样例目录直接 `make`。
- `examples/build.sh` 遍历 `examples/*/*/` 时会**跳过** `examples/01_communicators/01_one_device_per_process/` 与 `examples/01_communicators/02_one_device_per_process_rank_table/`。
- 跑样例通常需要：source CANN 环境、安装 CANN ops 包、多 rank 用例下有 MPI、有可见 NPU 设备。`/root/set_davinci.txt` 存在时 `examples/build.sh` 会把它写到 `ASCEND_RT_VISIBLE_DEVICES`。
- 本地编出来的 `cann-hcomm-compat.tar.gz`、`cann-hccd-compat.tar.gz`、`aicpu_hcomm.tar.gz` 没签名，要在 NPU 上跑 HCCL Test 必须先关掉驱动的安全校验，参见 `docs/build/build.md`。

## 仓内贡献流程
- 所有 PR 描述里必须关联 Issue（见 `CONTRIBUTING.md`）。
- 新功能 / 新接口 / 新配置参数必须先有 RFC PR（目录 `docs/rfcs/`，模板 `docs/rfcs/0000-template.md`），RFC 合入之后才能提实现 PR。
- 合入需要 Committer 打 `/lgtm` 与 `/approve` 标签。

## 当前主任务：CCU 自定义集合通信 AOT 编译路径
- 目标：用一条独立 out-of-tree 的 Clang/LLVM 工具链（项目代号 `ccu-compiler`，**不在本仓**），把用户写的 `__attribute__((ccu_kernel))` C/C++ 源码经 MLIR 自定义 `ccu` dialect 一路下降，AOT 编译成 CCU 微码对象（`.ccuobj`）。hcomm runtime 只做 module load + kernel lookup + launch，**完全不再跑** `hcomm::CcuKernel::Algorithm()` 这种"运行时构造 IR 再翻译成微码"的旧流程。
- 旧 C++ EDSL 路径（`src/framework/next/comms/ccu/ccu_representation/`、`pkg_inc/hcomm/ccu/ccu_kernel.h` 那一套）通过 CMake 选项 + 运行时环境变量与新路径**长期并存**，作为等价性 oracle，迁移完成前不删除。
- hcomm 仓的职责（编译器本体不在本仓内）：
  - 定义并版本化 `.ccuobj` 二进制对象格式（compiler ↔ runtime 的合约，影响向后兼容）。
  - 在 `include/hccl/hccl_ccu.h` 暴露 `HcclCcuModuleLoad / HcclCcuModuleUnload / HcclCcuKernelGet / HcclCcuKernelLaunch` 这套 loader/启动 API；旧 `pkg_inc/hcomm/ccu/hccl_ccu_res.h` 不动。
  - 在 `src/framework/next/comms/ccu/aot_loader/`（新建子目录）实现 module 解析、kernel 表、与现有 `rtCCULaunch` 路径的拼接，**复用** `src/framework/next/coll_comms/api_c_adpt/coll_comm_res_c_adpt.cc:398` 的 `LaunchCcuTasks` 实现思路。
  - 提供 CMake 选项 `HCCL_CCU_ENABLE_LEGACY_KERNEL`（默认 ON）和运行时环境变量 `HCCL_CCU_KERNEL_SOURCE=legacy|module|auto`（默认 `auto`），保证两条路径可独立开关、可在同一进程并存。
  - 在 `test/ut/framework/ccu_aot/` 接住编译器仓产出的预编译 `.ccuobj` artifact（CI 通过 git submodule 或 release tarball 注入），把同一算法的"旧 `CcuKernel` 翻译结果"与"新 `.ccuobj` 内嵌 `CcuInstr[]`"做字节级对比，作为 parity 看护。
- 文档：
  - 设计 RFC：`docs/rfcs/0001-ccu-aot-compilation.md`（必须先 merge，再启动实现 PR）。
  - 用户接口参考：`docs/api_ref/ccu/`，分 `programming_model.md`（源语言子集、attribute、intrinsic 总览，详细规格指向编译器仓）和 `runtime_api.md`（loader/launch C API 详情）。
- 节奏（按 PR 顺序，每个 PR 都要带对应的 parity UT；不允许批量合入）：
  1. RFC + `.ccuobj` 格式 spec 落标签。
  2. Loader 框架 + feature flag + 空 module 跑通。
  3. 单算子 parity（AllReduce → ReduceScatter → AllGather → 2D 变体），每个算子在编译器仓侧实现完毕后，本仓 PR 只加 parity UT 与必要 launch 适配。
  4. 文档（每条 API 一个 `.md`）与样例。
  5. 旧路径标记 deprecated（**最后**一步，在所有内部用例迁移完成后）。
- 约束：本任务跨仓协作。任何对 `.ccuobj` 字段、loader 入参、resource manifest 的改动都属于 ABI 变更，必须更新 RFC § "兼容性考虑" 并同步通知编译器仓。
