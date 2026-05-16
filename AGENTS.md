# Repository Guidelines

## Build and Environment
- This is a CMake/C++14 HCOMM/HCCL repository; drive all normal builds through the root `build.sh` rather than invoking `cmake` directly.
- A CANN toolkit install is required. `build.sh` resolves it from `-p|--package-path`, then `ASCEND_HOME_PATH`, then `ASCEND_OPP_PATH`, then `/usr/local/Ascend/ascend-toolkit/latest` or `$HOME/Ascend/ascend-toolkit/latest`, and sources `$ASCEND_CANN_PACKAGE_PATH/set_env.sh`. If the default path is wrong, pass `-p <toolkit path>` instead of editing CMake.
- Third-party sources are downloaded during configure unless already present. For offline builds, pass `--cann_3rd_lib_path=<path>`; `hcomm_utils` can also be supplied under `utils/` as `cann-hcomm-utils_*_linux-<arch>.tar.gz` (`cmake/hcomm_utils.cmake`).
- `bash build.sh --pkg` builds the host package into `build_out/cann-hcomm_<version>_linux-<arch>.run` after also building the device kernel package in `build_device/`.
- `bash build.sh --pkg --full` additionally builds full device/HCCD packages (`build_device/`, `build_hccd/`) before host packaging.
- `bash build.sh --aicpu` only builds the device `ccl_kernel`/AI CPU custom targets.
- `build.sh` wipes `build/` (and `build_out/` when not a test/kernel build) by default; pass `--noclean` to reuse an existing configure/build tree, including between repeated `--ut`/`--st` runs.
- `build.sh` flags are mutually exclusive at the top level (`--ut`, `--st`, `--aicpu`, `--fwk_test_hlt[_mock]`, `--cb_test_verify`, `--full`, then default packaging); the script picks the first match and returns, so combine flags only when the script documents it (e.g. `--pkg --full`, `--ut --cov`, `--ut --noexec`).

## Tests
- Unit tests: `bash build.sh --ut`. Configures with `ENABLE_TEST=on -DENABLE_UT=on`, **unsets `LD_LIBRARY_PATH`**, builds all UT targets, then runs `ctest --stop-on-failure` with a 1000s per-test timeout.
- Build tests without executing: add `--noexec`, e.g. `bash build.sh --ut --noexec` or `bash build.sh --st --noexec`.
- UT coverage: `bash build.sh --ut --cov`; output is written under `cov/` (HTML via `genhtml`). Requires `lcov`; the script auto-detects lcov v2+ and adjusts `--ignore-errors` flags.
- System tests: `bash build.sh --st` runs all ST tasks. Focused ST shortcuts: `--open_hccl_test`, `--executor_hccl_test`, `--executor_reduce_hccl_test`, `--executor_pipeline_hccl_test`.
- Legacy ST shortcuts (not shown in `--help`): `--legacy_all_testcase`, `--legacy_aicpu_2d_testcase`, `--legacy_ccu_2d_testcase`, `--legacy_ccu_1d_hf16p_testcase`, `--legacy_ccu_1d_testcase_part1`, `--legacy_ccu_1d_testcase_part2`, `--legacy_alg_ccu_reduce`, `--legacy_function_ut_testcase`, `--legacy_alg_testcase`.
- After `--ut --noexec`, run a single CTest target from `build/` with `ctest -R <add_test name> --output-on-failure`; run a single GoogleTest case directly, e.g. `./build/test/hccl_utest_framework_op_base_api --gtest_filter=HcclCommInitRootInfoTest.*`.
- ST executables live under `build/test/st/algorithm/testcase/...` (see `test/README.md` for canonical paths).

## Formatting and Pre-commit
- Pre-commit runs clang-format **v16** for C/C++ and the local OAT compliance hook `bash scripts/oat_check.sh`. See `docs/build/pre-commit-guide.md` for the supported workflow.
- Manual checks: `pre-commit run clang-format`, `pre-commit run oat-check`, or `pre-commit run --all-files`.
- `scripts/oat_check.sh` clones/builds `../tools_oat` on first run and will try to `sudo apt`/`yum`/`brew` install Java + Maven if missing; on failure it prints guidance and exits 0 (commit proceeds with no compliance check). Reports go to `oat_reports/single/result.txt`.
- The clang-format style is non-default: 4-space indent, 120 columns, custom brace wrapping with `AfterFunction: true`, `SortIncludes: false`, `IndentCaseLabels: true`, and `IncludeCategories` that groups `"hccl*"` headers separately. Do not reorder includes by hand.
- New C/C++/script files must include the CANN Open Software License header that all existing sources carry, or OAT will reject them.

## Source Layout
- Public C headers: `include/hccl/` and `include/hcomm*.h`. Package-internal headers: `pkg_inc/`. Internal implementation headers: mostly `src/pub_inc/`.
- CMake target ownership: `src/framework` builds `hcomm`, `src/algorithm` builds `hccl_alg`, `src/platform` builds `hccl_plf`; `src/CMakeLists.txt` itself defines the device-side targets `hccd`, `ccl_kernel_plf` (shared) and `ccl_kernel_plf_a` (static, output name `ccl_kernel_plf`).
- HCCL-style API entrypoints live in `src/framework/op_base/src/op_base.cc`; V2 compatibility implementations live in `src/legacy/framework/entrance/op_base/` (`op_base_v2.cc`).
- `src/legacy/` is still compiled into the current targets and tests; do not treat it as dead code.
- `python/` is packaged by CMake into a wheel whose filename is hardcoded as `hccl-0.1.0-py3-none-any.whl` (`python/CMakeLists.txt`); only the embedded `sys_version.py` is regenerated from `version.cmake` (`set_cann_package(hcomm VERSION ...)`).

## Examples and Runtime Notes
- Build sample programs with `bash build.sh --cb_test_verify` (drives `examples/build.sh`) or with `make` from a specific example directory.
- `examples/build.sh` iterates `examples/*/*/` and **skips** `examples/01_communicators/01_one_device_per_process/` and `examples/01_communicators/02_one_device_per_process_rank_table/`.
- Running examples generally needs a sourced CANN env, an installed CANN ops package, MPI for multi-rank examples, and visible NPU devices. `examples/build.sh` exports `ASCEND_RT_VISIBLE_DEVICES` from `/root/set_davinci.txt` when that file exists.
- Locally built unsigned `cann-hcomm-compat.tar.gz`, `cann-hccd-compat.tar.gz`, and `aicpu_hcomm.tar.gz` require disabling driver security verification before on-device HCCL Test runs; see `docs/build/build.md`.

## Contribution Workflow (repo-specific)
- All PRs must reference an Issue in the description (see `CONTRIBUTING.md`).
- New features / new interfaces / new config parameters require an RFC PR under `docs/rfcs/` (template `docs/rfcs/0000-template.md`) that lands before the implementation PR.
- Merging requires Committer `/lgtm` and `/approve` labels.

## Current Main Task: CCU C-style Custom Collective API
- Goal: design and deliver a C-callable API that exposes the current low-level CCU programming model (today only reachable through the C++ `hcomm::CcuKernel` / `CcuRep::*` surface under `src/framework/next/comms/ccu`) to external users that build custom collective algorithms for the next-gen CCU accelerator.
- Hard constraint: the new C API must be a **thin handle/builder layer** over the existing `CcuKernel` and rep-tree translator. The emitted `CcuRep` sequence, microcode (`CcuInstr[]`) and per-task `rtCcuTaskInfo_t`/`CcuTaskParam` produced from a C-built kernel must be **byte-identical** to the equivalent C++-built kernel, so on-NPU validation effort is minimized.
- Deliverables that must stay in sync:
  - Public header `include/hccl/hccl_ccu.h` (sibling of `pkg_inc/hcomm/ccu/hccl_ccu_res.h`; pure C, `extern "C"`).
  - Implementation under `src/framework/next/comms/ccu/api_c/` that only delegates into existing reps/kernel; **must not** introduce a parallel lowering path.
  - Design RFC `docs/rfcs/0001-ccu-c-api.md` (must land before the impl PR).
  - User-facing API reference `docs/api_ref/ccu_c/README.md` plus per-API pages.
  - Equivalence tests under `test/ut/framework/ccu_c_api/` that, for each supported op, build the same algorithm via the C++ surface and the C surface and assert bit-for-bit equality of `CcuRep::CcuRepContext::GetRepSequence()` `Describe()` output and the translated `CcuInstr` vector.
  - ST harness under `test/st/algorithm/testcase/ccu_c_api/` that reruns existing CCU ST scenarios through the C builder.
- Pacing rule: land the RFC + handle table + signature/arg marshalling first, then add op groups (data ops → notify/event → control flow → loop/repeat) one PR at a time, each PR shipping its equivalence UT in the same commit. Do not batch op groups.
- See `docs/rfcs/0001-ccu-c-api.md` for the design and `docs/api_ref/ccu_c/README.md` for the API surface.
