# CCU 自定义集合通信接口

本目录是面向**下一代 CCU 集合通信芯片**自定义算法开发的用户接口参考。本接口走 AOT 编译路径：用户用 C/C++ 写 kernel，由独立编译器项目 `ccu_translator`（`ccu-compiler`）静态编译成 CCU 微码对象（`.ccuobj`），加载并发射任务。完整设计见 [RFC 0001](../../rfcs/0001-ccu-aot-compilation.md)。

> 状态：**草案 / 设计阶段**。所有符号以 RFC 落地版本与编译器仓首版 release 为准。

> **文档归属（2026-06-10）**：用户编程模型与 loader/launch C API 的**实体文档与代码均在编译器仓 `ccu_translator`**，本目录只保留 hcomm 侧关心的"两路并存 / runtime 契约"部分，不再重复维护：
> - 编程模型（源语言子集、`__attribute__((ccu_kernel))`、intrinsic）→ 编译器仓 `docs/api_ref/programming_model.md`。
> - loader/launch C API 逐函数说明 → 编译器仓 `include/ccu/Loader/ccu_loader.h`（`HcclCcu*` C API；软件 loader `CcuLoader` 库的公共头）。该 API 从前的 `include/hccl/hccl_ccu.h` 已随 loader 迁出本仓（见 RFC 0001 迁移说明）。

## 两条路径速览

```
新 AOT 路径                                  旧运行时 EDSL 路径 (保留)
+--------------------------------+          +------------------------------+
| ccu_translator                 |          | C++ CcuKernel 子类           |
|   source.cc → .ccuobj          |          |   写 Algorithm()             |
+--------------------------------+          +------------------------------+
| HcclCcuModuleLoad              |          | HcclCcuKernelRegister        |
| HcclCcuKernelGet               |          | HcclCcuKernelRegisterFinish  |
| HcclCcuKernelLaunch            |          | HcclCcuKernelLaunch (老)     |
+--------------------------------+          +------------------------------+
ccu_translator: ccu/Loader/ccu_loader.h     pkg_inc/hcomm/ccu/hccl_ccu_res.h
```

## 选择哪条路径

| 场景 | 建议 |
| --- | --- |
| 新算法（无历史代码） | 新 AOT 路径 |
| 已有 `CcuKernel` 子类，未排期迁移 | 继续旧路径 |
| 同进程需要同时跑两类算法 | 默认 `HCCL_CCU_KERNEL_SOURCE=auto`，loader 与 register 共存 |
| 想强制走某一条 | 设环境变量 `HCCL_CCU_KERNEL_SOURCE=module` 或 `=legacy` |

## 编程模型简介（实体见编译器仓 `docs/api_ref/programming_model.md`）

```c
// 编译器仓定义最终语法；以下仅为示意
__attribute__((ccu_kernel))
void allreduce_1d(__ccu_channel_t ch,
                  __ccu_local_addr_t in, __ccu_local_addr_t out,
                  uint64_t len) {
    __ccu_event_t e = __ccu_event_create();
    __ccu_write_nb(ch, /*remote=*/__ccu_remote_of(ch, 0), in, len, e);
    __ccu_wait_event(e);
    // ... 略
}
```

编译产物 `allreduce.ccuobj` 包含 module 内所有 `__ccu_kernel` 标记的函数。

## 运行时使用速览（实体见编译器仓 `ccu/Loader/ccu_loader.h`）

```c
#include "ccu/Loader/ccu_loader.h"   // 编译器仓 CcuLoader 库公共头

HcclCcuModule mod;
HcclCcuModuleLoad(blob, blobSize, &mod);

HcclCcuKernel kn;
HcclCcuKernelGet(mod, "allreduce_1d", &kn);

uint64_t channels[] = { physChannelId };
uint64_t args[] = { lenValue };
HcclCcuKernelLaunch(kn, channels, 1, args, 1);

// 进程结束前
HcclCcuModuleUnload(mod);
```

## 与旧接口的关系

`pkg_inc/hcomm/ccu/hccl_ccu_res.h` 中的 `HcclCcuKernelRegister/RegisterFinish/Launch` 在迁移期内**保留且不变**；新接口与旧接口正交，句柄类型不可混用。CMake 选项 `HCCL_CCU_ENABLE_LEGACY_KERNEL=OFF` 可在不再需要旧路径时裁掉对应实现。

## 等价性看护

为减少新算法上板验证成本，在迁移期内同一算法可同时提供编译器产出的 `.ccuobj`（fixture）与本仓内同语义的旧 C++ `CcuKernel` oracle 做字节级 parity。**parity 测试已随软件 loader 迁至编译器仓**（`ccu_translator` 的 loader 单测 + lit）；hcomm 侧将来接 live runtime 后，再补"AOT launch vs 旧路径 JIT" 的硬件 parity。详见 RFC § 5。

## 反馈与变更

- `.ccuobj` 对象格式字段的修改属于 ABI 变更，必须经 RFC 评审（格式 spec 权威见编译器仓，本仓 runtime 契约同步）。
- 变更触达编译器仓时，请在 PR 描述里 cc 对端 maintainer，并同步更新 [RFC 0001](../../rfcs/0001-ccu-aot-compilation.md)。
