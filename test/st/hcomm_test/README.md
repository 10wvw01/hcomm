# hcomm_test — base_comm + coll_comm 公共接口 ST

验证 `coll_communicator_mgr`（Hccl* 上层 API，`include/hccl/hccl_res.h`）与 `base_comm`（Hcomm* 原语，`include/hcomm_res.h` / `hcomm_primitives.h`）对外标准接口的系统级测试。同一二进制支持三环境运行：

| 环境 | 构建选项 | 覆盖 | 依赖 |
|------|---------|------|------|
| MOCK | `MOCK_HCCL=ON` | 全用例离线自测 | 无 NPU 无 hccl_vm，仅 pthread |
| hccl-vm | `MOCK_HCCL=OFF` + `--hccl_vm` | coll_comm 用例（base_comm skip，O1 待验证） | hccl_vm 已安装 |
| 真实 NPU | `MOCK_HCCL=OFF` | 全用例端到端 | NPU + CANN |

## 目录

```
test/st/hcomm_test/
├── CMakeLists.txt              # MOCK_HCCL 选项 + ST_TASKS 门控 + 链接选择
├── cmake/hcomm_test_utils.cmake # EnsureSharedOrStub
├── framework/                  # Config/Registry/TestBase/main（header-only + main.cpp）
├── env/                        # mock_macros/mock_state/mock_provider（MOCK 桩，编译为可执行内）
├── cases/coll_comm/            # 迁移自 hcomm-dev 的 8 个用例
├── utils/                      # rank_table_parser/barrier/data_verifier（header-only）
├── scripts/                    # run_mock.sh / run_hccl_vm.sh
├── ranktable.json / ranktable-2p.json
└── README.md
```

## 构建

通过 `build.sh` 触发（需先集成 `--hcomm_test` 选项，见 build.sh 改动）：

```bash
bash build.sh --hcomm_test        # 非 MOCK（真实 NPU / hccl_vm）
bash build.sh --hcomm_test_mock   # MOCK（离线自测）
```

或独立构建：

```bash
cd test/st/hcomm_test
bash scripts/run_mock.sh          # MOCK 构建 + 跑全部
bash scripts/run_hccl_vm.sh       # 非 MOCK 构建 + hccl-vm 包裹
```

## 运行

```bash
# 列出用例
./hcomm_test --list

# MOCK 模式跑全部
./hcomm_test --cluster_info ranktable.json --rank 0

# 指定用例
./hcomm_test --cluster_info ranktable-2p.json --rank 0 --test channel_create --engine 1

# hccl-vm 模式（跳过 skipOnHcclVm 用例）
./hcomm_test --cluster_info ranktable.json --rank 0 --hccl_vm
```

环境变量回退：`RANK_TABLE_FILE`（cluster_info）、`RANK_ID`（rank）。

## 用例

| 用例 | 接口 | minRanks | skipHcclVm | 迁移自 |
|------|------|----------|-----------|--------|
| comminit | HcclCommInitClusterInfoConfig/Destroy | 1 | 否 | comminit |
| alloc_thread_aicpu | HcclThreadAcquire(AICPU_TS) | 1 | 否 | alloc_aicpu_thread |
| alloc_thread_host | HcclThreadAcquire(CPU_TS) | 1 | 否 | alloc_host_thread |
| channel_create | HcclChannelAcquire | 2 | 否 | channel_create |
| host_write_read | HcclGetHcclBuffer+HcclChannelGetHcclBuffer+HcommWrite/ReadOnThread | 1 | 是（O1） | host_write_read |
| stress | 50× init+channel | 1 | 否 | stress |
| alloc_notify_aicpu | HcclAllocNotify/HcommFreeNotify | 1 | 是（O2） | alloc_aicpu_notify |
| alloc_notify_host | 同上（CPU_TS） | 1 | 是（O2） | alloc_host_notify |

## 扩展用例

新增用例只需在 `cases/` 下新增 `.cpp`，写一个函数 + 一行注册宏：

```cpp
#include "hcomm_test_framework.h"
using namespace hcomm_test;
static bool case_my(const Config &cfg) {
    TestBase t(cfg);
    if (!t.InitAcl()) return false;
    HcclComm comm = t.InitComm();
    /* ... 调被测接口 + EXPECT_OK ... */
    t.DestroyComm(comm);
    t.FiniAcl();
    return true;
}
REGISTER_HCOMM_TEST(my_case, "coll_comm", "sub", "smoke", 1, 60, case_my);
```

`CMakeLists.txt` 通过 `file(GLOB_RECURSE cases/*.cpp)` 自动收集用例，新增 `.cpp` 即自动纳入构建，**无需改 CMake**。

> tags 为逗号分隔字符串（如 `"smoke,multi_rank"`），避免大括号初始化的宏参数歧义。

## MOCK 机制

- `MOCK_HCCL=ON` 时编译 `env/src/mock_provider.cpp`（提供 11 个 API 的 mock 实现），不链接真实 libhcomm/libhccl。
- mock 桩用 `MOCK_RET_SUCCESS(ret, name, sig)` 宏批量生成（返回成功），少数有数据流的（write/read memcpy、GetBuffer 返回缓存）单独实现。
- `MOCK_HCCL=OFF` 时链接真实库，可跑 NPU/hccl_vm；`HcclAllocNotify`/`HcommFreeNotify` 未在 master include，以 weak 符号声明，库未提供时用例自动跳过。
