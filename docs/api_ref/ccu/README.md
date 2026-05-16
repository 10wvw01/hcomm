# CCU 自定义集合通信接口

本目录是面向**下一代 CCU 集合通信芯片**自定义算法开发的用户接口参考。本接口走 AOT 编译路径：用户用 C/C++ 写 kernel，由独立编译器项目 `ccu-compiler` 静态编译成 CCU 微码对象（`.ccuobj`），hcomm runtime 加载并发射任务。完整设计见 [RFC 0001](../../rfcs/0001-ccu-aot-compilation.md)。

> 状态：**草案 / 设计阶段**。所有符号以 RFC 落地版本与编译器仓首版 release 为准。

## 文档结构

| 文件 | 受众 | 内容 |
| --- | --- | --- |
| [`programming_model.md`](./programming_model.md) | 算法开发者 | 源语言子集、`__attribute__((ccu_kernel))`、CCU intrinsic 与资源类型总览；详细规格指向编译器仓 |
| [`runtime_api.md`](./runtime_api.md) | 框架集成者 | `include/hccl/hccl_ccu.h` 中 loader / launch C API 的逐函数说明 |

## 两条路径速览

```
新 AOT 路径 (本目录)                         旧运行时 EDSL 路径 (保留)
+--------------------------------+          +------------------------------+
| ccu-compiler                   |          | C++ CcuKernel 子类           |
|   source.cc → .ccuobj          |          |   写 Algorithm()             |
+--------------------------------+          +------------------------------+
| HcclCcuModuleLoad              |          | HcclCcuKernelRegister        |
| HcclCcuKernelGet               |          | HcclCcuKernelRegisterFinish  |
| HcclCcuKernelLaunch            |          | HcclCcuKernelLaunch (老)     |
+--------------------------------+          +------------------------------+
include/hccl/hccl_ccu.h                     pkg_inc/hcomm/ccu/hccl_ccu_res.h
```

## 选择哪条路径

| 场景 | 建议 |
| --- | --- |
| 新算法（无历史代码） | 新 AOT 路径 |
| 已有 `CcuKernel` 子类，未排期迁移 | 继续旧路径 |
| 同进程需要同时跑两类算法 | 默认 `HCCL_CCU_KERNEL_SOURCE=auto`，loader 与 register 共存 |
| 想强制走某一条 | 设环境变量 `HCCL_CCU_KERNEL_SOURCE=module` 或 `=legacy` |

## 编程模型简介（详见 `programming_model.md`）

```c
// 编译器仓将定义最终语法；以下仅为示意，待 ccu-compiler 仓 RFC 落定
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

## 运行时使用速览（详见 `runtime_api.md`）

```c
#include "hccl/hccl_ccu.h"

HcclCcuModule mod;
HcclCcuModuleLoad(comm, blob, blobSize, &mod);

HcclCcuKernel kn;
HcclCcuKernelGet(mod, "allreduce_1d", &kn);

uint64_t args[] = { lenValue };
HcclCcuKernelLaunch(comm, thread, kn, channels, channelNum, args, 1);

// 进程结束前
HcclCcuModuleUnload(comm, mod);
```

## 与旧接口的关系

`pkg_inc/hcomm/ccu/hccl_ccu_res.h` 中的 `HcclCcuKernelRegister/RegisterFinish/Launch` 在迁移期内**保留且不变**；新接口与旧接口正交，句柄类型不可混用。CMake 选项 `HCCL_CCU_ENABLE_LEGACY_KERNEL=OFF` 可在不再需要旧路径时裁掉对应实现。

## 等价性看护

为减少新算法上板验证成本，在迁移期内同一算法可同时提供：

- 编译器产出的 `.ccuobj`（fixture），与
- 本仓内同语义的旧 C++ `CcuKernel` oracle，

由 `test/ut/framework/ccu_aot/` 做 `CcuInstr[]` 字节级 parity 测试。算法 PR 必须通过 parity UT 才能合入。详见 RFC § 5。

## 反馈与变更

- 任何对 `hccl_ccu.h` 中 API、`.ccuobj` 对象格式字段的修改都属于 ABI 变更，必须经 RFC 评审。
- 变更触达编译器仓时，请在 PR 描述里 cc 对端 maintainer，并同步更新 [RFC 0001](../../rfcs/0001-ccu-aot-compilation.md) § "兼容性考虑"。
