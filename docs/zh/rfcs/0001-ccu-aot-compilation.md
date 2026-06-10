# RFC 0001 — CCU 自定义集合通信 AOT 编译路径

- 起始日期：2026-05-16
- RFC PR 编号：(待补充)
- 相关 Issue：(待补充)
- 状态：草案。**取代**旧版本《CCU 自定义集合通信 C 风格对外接口》（该方案为运行时录制回放薄壳，方向错误，git 历史可追溯，文件已按 `git mv` 改名为当前文件）

---

## 概要

为下一代 CCU 集合通信专用芯片开辟一条 **AOT 编译路径**：由独立 out-of-tree 编译器项目（基于 Clang + MLIR + LLVM，代号 `ccu-compiler`，不在本仓）将用户编写的 `__attribute__((ccu_kernel))` C/C++ 源码逐级下降，最终静态产出 CCU 微码对象（`.ccuobj`）；hcomm runtime 通过新增的 `HcclCcuModule*` / `HcclCcuKernelLaunch` 套件加载该对象并发射任务。

本路径**完全替换**当前 `hcomm::CcuKernel` + `CcuRep::*` "运行时构造 IR → mgr.Translate → 微码" 的流程。旧路径与新路径通过 CMake 选项 + 运行时环境变量长期并存，作为算法迁移期的等价性 oracle。

本 RFC 只覆盖 **hcomm 仓** 的职责面（对象格式合约、loader/launch API、并存机制、parity 测试框架）；编译器本体的 dialect 设计、Clang 集成、codegen 等由 `ccu-compiler` 仓自有 RFC 描述，本文中只标注接口边界与版本依赖。

> **迁移说明（2026-06-10）**：`.ccuobj` 的**软件 loader**（`HcclCcuModule*` / `HcclCcuKernelLaunch`
> 的解析、relocation 重放、module registry、channel patch）原型曾落在本仓
> `src/framework/next/comms/ccu/aot_loader/`，但它对 hcomm 零依赖、纯 `.ccuobj` 处理，按编译器仓
> （`ccu_translator`）的"解析层归位 / 开发优先本仓"原则**已整体迁回编译器仓**
> （`include/ccu/Loader/ccu_loader.h` + `lib/Loader/`，提供同名 `HcclCcu*` C API + `CcuLoader` 库）。
> 本仓的 `aot_loader/` + `test/ut/framework/ccu_aot/` + `include/hccl/hccl_ccu.h` 已删除。
> hcomm 在真正把 loader 接上硬件（`CcuKernelMgr` / `resPack` / `rtCCULaunch`）时，从编译器仓取
> `CcuLoader` 库，只在本仓新增**薄绑定层**完成物理资源申请 + 微码 device 加载 + 提交。

## 背景与动机

### 现状

CCU 编程模型集中在 `src/framework/next/comms/ccu/`：

- 用户继承 `hcomm::CcuKernel`（`pkg_inc/hcomm/ccu/ccu_kernel.h`），在 `Algorithm()` 中用成员函数（`WriteNb`/`ReadNb`/`NotifyWait` …）、运算符重载（`Variable::operator= / + / +=`）和 RAII 宏（`CCU_IF` / `CCU_WHILE` / `CCU_BREAK`）描述算法。
- 这些调用在 host 上**实时构造** `CcuRep` rep tree。
- `HcclCcuKernelRegisterFinish` 触发 `CcuKernelMgr::Translate`，遍历 rep tree → 资源分配 → 翻译成 `CcuInstr[]` 微码 → 缓存。
- `HcclCcuKernelLaunch` 调用 `GeneTaskParam` 把微码切成 `rtCcuTaskInfo_t`，下发 `rtCCULaunch`（实现见 `src/framework/next/coll_comms/api_c_adpt/coll_comm_res_c_adpt.cc:398` 的 `LaunchCcuTasks`）。

### 现存路径的问题

1. **编程门槛过高**：必须 C++14 + 模板 + `std::shared_ptr` + 宏 + 运算符重载，外部用户与 FFI 桥接无法低成本消费。
2. **运行时开销与不确定性**：每次 register 都要在 host 上跑用户的 `Algorithm()` 构造 rep tree 并翻译，编译期可发现的错误（资源越界、参数数不匹配 `CCU_SQE_ARGS_LEN`）被推迟到运行时。
3. **微码 layout 散落**：微码字节级布局由 `Translate()` 各 rep 子类 + `GeneArgs()` + `GeneTaskParam()` 三处协同决定，每个新算法都要上板验证。
4. **诊断弱**：rep tree 没有标准 dump，难以做编译期 lint、性能分析、可视化；问题定位主要靠日志。
5. **路径不对等**：当前的 `HcclCcuKernelRegister/RegisterFinish/Launch`（`pkg_inc/hcomm/ccu/hccl_ccu_res.h`）声称是 C 接口，实际入参是 `void *` 包裹的 C++ 对象，纯 C 调用方无法构造。

### 目标

1. 用户写 **普通 C/C++ 函数**：返回类型 `void`，加 `__attribute__((ccu_kernel))`；用 `__ccu_*` intrinsic 表达 CCU 操作；用 `if`/`while`/`for`/普通函数调用表达控制流；用 `__ccu_var_t` / `__ccu_event_t` / `__ccu_buf_t` 等类型描述资源（语法细节归 `ccu-compiler` 仓 RFC）。
2. 编译器在主机端 AOT 产出 `.ccuobj`；其中包含微码二进制、资源 manifest、参数签名、kernel 名表等。
3. hcomm runtime 只做 **load + 查表 + launch**，不再有"用户代码 → IR → 微码" 这一段。
4. 与旧路径在同一进程内可共存可切换，迁移期内对外 ABI 不破坏。
5. 提供等价性 parity 框架：把同一算法的旧 C++ 实现与新 `.ccuobj` 产物做 `CcuInstr[]` 字节级对比，作为迁移期内的回归看护，减少上板验证。

### 非目标

- **不**在本仓内实现编译器。Clang front-end、`ccu` MLIR dialect、lowering passes、codegen 均在独立仓 `ccu-compiler`。
- **不**改动旧 C++ 路径已有头与实现，迁移期内继续接受 PR 修复。
- **不**修改 `rtCCULaunch` ABI 或 device 侧固件。
- **不**修改 `HcclCcuKernelRegister/RegisterFinish/Launch` 现有签名（旧 C 接口保留）。

## 详细设计

### 1. 总体架构

```
+-------------------------------------------+
| User .cc：__attribute__((ccu_kernel))     |
+-------------------------------------------+
              |  ccu-clang (独立仓)
              v
+-------------------------------------------+
| MLIR ccu dialect                          |
|   ccu.kernel / ccu.write_nb / ccu.if /    |
|   ccu.while / ccu.loop / ccu.var ...      |
+-------------------------------------------+
              |  lowering passes (独立仓)
              v
+-------------------------------------------+
| .ccuobj (host 端静态产物)                  |
|   header + manifest + symbol table +      |
|   CcuInstr[] + arg signature              |
+-------------------------------------------+
              |  分发到 runtime（任意方式：磁盘、内存）
              v
+--------------------- 本仓 ---------------------+
| HcclCcuModuleLoad(blob,size,&mod)              |
| HcclCcuKernelGet(mod,"name",&kernel)           |
| HcclCcuKernelLaunch(comm,thread,kernel,...)    |
|   └─ 拼 rtCcuTaskInfo_t → rtCCULaunch          |
| (复用现有 LaunchCcuTasks 思路)                 |
+------------------------------------------------+

           并存（feature flag）
+--------- 旧路径，迁移期不删 ---------+
| HcclCcuKernelRegister / RegisterFinish / Launch |
| → CcuKernel + CcuRep + Translate                |
+--------------------------------------+
```

### 2. `.ccuobj` 对象格式

`.ccuobj` 是 compiler ↔ runtime 之间的**唯一合约**，是 ABI。

> **格式 spec 权威归属（2026-06-10 厘清）**：`.ccuobj` **容器格式由编译器仓
> `ccu_translator` 定义**（writer 产出，权威真源是其 `include/ccu/Writer/CcuobjFormat.h`
> + RFC 0004）——格式由"谁产出谁定义"。本节是该格式的**跨仓 ABI 镜像**，供 hcomm 侧
> 阅读对齐；任何字节级改动以编译器仓为准，本节随后同步。**对称地**：device 微码指令
> ISA（`CcuInstr` 字节布局、type/code 常量、reduce dtype 编码）**由本仓（hcomm）定义**
> （硬件/固件权威，见 §2.1、RFC 0002/0003、`pkg_inc/hcomm/ccu/ccu_microcode_*.h`），
> 编译器仓 vendored 引用。判据：**ISA 归 hcomm（硬件），容器格式归编译器仓（产出方）。**

固定 little-endian 编码，全部偏移与长度都是 `uint64_t`。结构：

```
+-----------------------------------------------------------+
| FileHeader (固定 64 字节)                                  |
|   magic       : char[8]  = "CCUOBJ\0\0"                   |
|   version     : uint32   /* 见 §2.1 版本策略 */            |
|   abiRev      : uint32   /* 微码指令格式修订号，与         |
|                              CcuInstr 内部 layout 绑定 */  |
|   flags       : uint64   /* 保留，全 0 */                   |
|   headerChecksum : uint64 /* CRC64-XZ，覆盖除本字段外的     |
|                             整个文件；仅用于检测分发 /     |
|                             磁盘损坏，非密码学签名 */       |
|   moduleNameOff: uint64                                    |
|   moduleNameLen: uint64                                    |
|   sectionTableOff : uint64                                 |
|   sectionTableCnt : uint32                                 |
|   reserved    : uint32                                     |
+-----------------------------------------------------------+
| SectionTable[sectionTableCnt]                              |
|   type : uint32    /* 见 §2.2 section 类型 */              |
|   flags: uint32                                            |
|   off  : uint64                                            |
|   size : uint64                                            |
+-----------------------------------------------------------+
| Section bodies (顺序无关，按 SectionTable 偏移定位)         |
+-----------------------------------------------------------+
```

#### 2.1 版本策略

- `version` 仅在结构变化（新增/修改 section、调整 header 字段）时递增。
- `abiRev` 与 device 微码指令字节布局（`CcuInstr` struct）绑定，由本仓维护，**任何对 `CcuInstr` 字段、`CCU_SQE_ARGS_LEN` 等的修改都会 bump `abiRev`** 并同步给编译器仓。`abiRev` 也在 relocation 契约变更时 bump：**rev 3（RFC 0004 Step 5）** 起 `RELOCATION`（0x08）section 成为 load-bearing——loader 用它做逻辑→物理 id 重定位，缺表即不能正确 launch；与编译器仓 `kAbiRev` 同窗口从 2 升 3（`CcuInstr` 字节布局本身未变）。
- runtime 在 load 时强校验 `magic == "CCUOBJ\0\0"`、`version` 在支持区间、`abiRev` 严格等于运行时支持值，否则返回 `HCCL_E_NOT_SUPPORT` 并写日志。

#### 2.2 Section 类型

| type | 名称 | 内容 |
| --- | --- | --- |
| `0x01` | `SYMBOL_TABLE` | kernel 符号表：`[{nameOff,nameLen,kernelIdx}]`，按 `name` 升序 |
| `0x02` | `KERNEL_TABLE` | kernel 元信息数组：每项含微码 section 偏移/长度、`argSignatureOff/Len`、`resourceManifestOff/Len`、`loadArgCount`（对应旧路径的 `loadArgIndex_`）、`missionStartInstrId` 等 |
| `0x03` | `MICROCODE` | 连续 `CcuInstr[]` 二进制，runtime 直接以 `reinterpret_cast<const CcuInstr*>` 读取（不允许重排，必须与旧 `instrInfo_.instrVec` 同字节序） |
| `0x04` | `ARG_SIGNATURE` | 参数描述：`[{slot, dtype, role(in/out), name}]`，runtime 校验 `HcclCcuKernelLaunch` 的 args 数量、类型 |
| `0x05` | `RESOURCE_MANIFEST` | 资源需求 = 旧 `CcuResReq` 的序列化：`loopEngineReq` / `msReq` / `ckeReq` / `xnReq` / `gsaReq` / `missionReq` 每 die 计数 |
| `0x06` | `STRING_TABLE` | 集中存放所有变长字符串（kernel name、参数 name），所有 `*NameOff/Len` 都指向本 section |
| `0x07` | `DEBUG_INFO`（optional） | 源映射、profiling 名等，runtime 容忍缺失 |
| `0x08` | `RELOCATION`（RFC 0004） | writer 产出的重定位表：每项记录"哪条指令的哪个字节偏移、属于哪类资源池/通道、如何应用"。loader 读表做逻辑 id→物理 id 的重定位（资源池基址加法 + channel/notify 物理查表），**零 opcode 知识**，取代手抄编译器字段布局的旧做法。结构见编译器仓 `CcuRelocFormat.h` / RFC 0004；loader 实现亦在编译器仓 `lib/Loader/`（见上"迁移说明"）。abiRev=3 起 load-bearing |
| `0x40–0xFF` | 厂商保留 | 编译器侧实验用，runtime 必须容忍 unknown type 而不报错（仅日志 warn） |

#### 2.3 与旧路径数据的对应

| 旧路径 | `.ccuobj` 对应物 |
| --- | --- |
| `CcuKernelSignature` | `MODULE` 名 + kernel name 串（不再用 ostringstream，由源码 mangling 决定） |
| `CcuKernel::GetResourceRequest()` 返回的 `CcuResReq` | `RESOURCE_MANIFEST` section |
| `CcuKernel::GetInstrCount()` / `instrInfo_.instrVec` | `KERNEL_TABLE.microcodeOff/Len` + `MICROCODE` section |
| `CcuKernel::loadArgIndex_` | `KERNEL_TABLE.loadArgCount` |
| `CcuKernel::GeneArgs(arg)` 返回的 `vector<uint64_t>` | runtime 根据 `ARG_SIGNATURE` + `HcclCcuKernelLaunch` 的入参 args 直接构造，**无需运行用户代码** |
| `CcuKernel::AddCcuProfiling` 累积的 `CcuProfilingInfo` | `DEBUG_INFO` section（可选） |

### 3. 运行时 API

> **API 实体已迁出本仓（2026-06-10）**：loader/launch C API（`HcclCcuModule*` /
> `HcclCcuKernel*`）的权威声明现在编译器仓 `include/ccu/Loader/ccu_loader.h`（软件
> loader `CcuLoader` 库的公共头），随软件 loader 一并迁出（见篇首"迁移说明"）。下面的
> 签名是设计期初稿，**最终以编译器仓头为准**（实际实现去掉了 `HcclComm comm` 形参——
> 软件 loader 不依赖 comm；comm/stream/资源上下文将在 hcomm 接 live runtime 的薄绑定层
> 引入）。本节保留作设计背景。

旧设计初稿（公共头 `include/hccl/hccl_ccu.h`，**已迁出**；旧 EDSL 头 `pkg_inc/hcomm/ccu/hccl_ccu_res.h` 不动）：

```c
typedef uint64_t HcclCcuModule;
typedef uint64_t HcclCcuKernel;   /* 与旧 CcuKernelHandle 类型上正交 */

/* 加载 / 卸载 module（一次性，注册期） */
HcclResult HcclCcuModuleLoad(HcclComm comm,
                             const void *blob, size_t size,
                             HcclCcuModule *module);
HcclResult HcclCcuModuleUnload(HcclComm comm, HcclCcuModule module);

/* 查 kernel 句柄（按名字） */
HcclResult HcclCcuKernelGet(HcclCcuModule module, const char *kernelName,
                            HcclCcuKernel *kernel);

/* 启动 kernel（性能路径） */
HcclResult HcclCcuKernelLaunch(HcclComm comm,
                               ThreadHandle thread,
                               HcclCcuKernel kernel,
                               const ChannelHandle *channels, uint32_t channelNum,
                               const uint64_t *args, size_t argCount);
```

设计要点：

- `HcclCcuModuleLoad` 在 load 时校验 header / abiRev、解析 section table、把 `RESOURCE_MANIFEST` 翻译成 `CcuResReq` 走现有的 `ccuContainer` 资源申请路径（复用 `coll_comm_res_c_adpt.cc:347` 附近的资源申请逻辑，仅替换 kernel 构造来源）。
- `HcclCcuKernelLaunch` **不**调用用户代码，直接拼 `rtCcuTaskInfo_t`：参考现有 `LaunchCcuTasks` 实现，循环按 `CCU_SQE_ARGS_LEN` 切片，复制 `args` 到 `taskInfo.args`，调用 `rtCCULaunch`。
- 老接口 `HcclCcuKernelRegister/RegisterFinish/Launch` 保留；新接口与之**正交**：句柄类型不同，互不返还。

### 4. 并存机制（feature flag）

#### 4.1 编译期开关

- 新增 CMake 选项 `HCCL_CCU_ENABLE_LEGACY_KERNEL`（默认 `ON`，写入 `cmake/config.cmake`）。
- `OFF` 时不编译 `src/framework/next/comms/ccu/ccu_representation/`、`ccu_kernel/`、`ccu_microcode/`、旧的 `HcclCcuKernelRegister/RegisterFinish` 路径，只保留公共头 `hccl_ccu_res.h` 内的 launch 兼容 stub。
- ~~新增的 `src/framework/next/comms/ccu/aot_loader/` 子目录无论开关如何，**永远编译**。~~ **已删（2026-06-10）**：软件 loader 迁至编译器仓 `CcuLoader` 库；hcomm 将来接 live runtime 时新增的薄绑定层另行约定开关。
- 默认 `ON` 直到所有内部用例完成迁移并 GA。

#### 4.2 运行时开关

- 环境变量 `HCCL_CCU_KERNEL_SOURCE`，取值 `legacy` | `module` | `auto`（默认 `auto`）。
- `auto` 行为：用户优先调用 `HcclCcuModuleLoad` 加载 module 时走新路径；否则回退旧路径。
- `legacy`：强制旧路径，新接口返回 `HCCL_E_NOT_SUPPORT`。
- `module`：强制新路径，旧接口返回 `HCCL_E_NOT_SUPPORT`。
- 开关解析在 `EnvConfig` 内集中处理（参考 `env_config.h`），不污染 launch 性能路径。

### 5. Parity 等价性测试框架

> **位置更新（2026-06-10）**：原计划放在本仓 `test/ut/framework/ccu_aot/` 的
> `.ccuobj` 加载 + 字节级 parity 测试，已随软件 loader 迁至编译器仓（`ccu_translator`
> 的 loader 单测 + lit，喂其 `expected/*.ccuobj` fixture，本仓内自洽）。**本仓将来只
> 保留够不到编译器仓的那半**：hcomm 接 live runtime 后，"AOT 经软件 loader launch
> 的硬件结果 vs 旧 EDSL/JIT 路径"的**硬件 parity**——那才真正需要 hcomm 的
> `CcuKernel` oracle + 设备。下面的设计描述其思路，目录路径以届时落地为准。

#### 5.1 思路

迁移期内**编译器仓产出的某个 `.ccuobj` 与本仓某个旧 `CcuKernel` 子类必须语义等价**，由 hcomm 这边负责 byte-level 对比看护：

1. 编译器仓 CI 在每次 release 时打 tag，发布一个内嵌 `.ccuobj` 的 artifact tarball（命名约定 `ccu-aot-fixtures-<ver>.tar.gz`）。
2. hcomm CI 通过 git submodule 或直接 wget 拉取 tarball 到 `test/ut/framework/ccu_aot/fixtures/`（**不**入 git）。
3. 每个 fixture 关联一个本仓内已有的 C++ `CcuKernel` 子类（位于 `test/ut/framework/ccu_aot/oracles/`）。
4. UT 同时：
   - 把 oracle C++ kernel 走 `CcuKernelMgr::Translate` 翻译，导出 `instrInfo_.instrVec` 与 `GetResourceRequest()`。
   - 用 `HcclCcuModuleLoad` 加载 fixture `.ccuobj`，从 `MICROCODE` section 与 `RESOURCE_MANIFEST` section 取出对应数据。
   - `memcmp(...) == 0`，资源 manifest 字段一一相等；不等则 fail 并打印 diff 索引。

#### 5.2 测试目录

```
test/ut/framework/ccu_aot/
├── CMakeLists.txt
├── fixtures/                        # CI 注入，.gitignore
│   ├── allreduce_1d.ccuobj
│   ├── reduce_scatter_1d.ccuobj
│   └── ...
├── oracles/                         # 旧路径 C++ 实现
│   ├── allreduce_1d_oracle.cc
│   ├── reduce_scatter_1d_oracle.cc
│   └── ...
├── parity_test.cc                   # GTest 主入口
└── parity_test_util.{h,cc}          # blob 解析与 diff 工具
```

#### 5.3 失败退化

- 若 fixtures 缺失（开发环境无网络）：UT skip + 显式 WARN，但不 fail，避免本地构建被远端 CI artifact 阻塞。
- 若 abiRev 不匹配：UT fail，要求先升 `CcuInstr` ABI 的一方在 RFC 评论里同步对端。

#### 5.4 上板验证收敛

- 一旦某算子的 parity UT 通过，新增微码改动只需跑该 UT，不再要求该算子全量上板回归。
- 上板回归集合保留到旧路径标记 deprecated 那一刻为止。

### 6. 兼容性考虑

- **对外 ABI**：新增头 `include/hccl/hccl_ccu.h`，纯增量。旧头 `pkg_inc/hcomm/ccu/hccl_ccu_res.h` 不动。
- **构建兼容**：CMake 选项 `HCCL_CCU_ENABLE_LEGACY_KERNEL` 默认 `ON`，老内部用户构建零变化。
- **运行时兼容**：默认 `auto`，无 module 加载即沿用老路径。
- **跨仓 ABI**：`.ccuobj` 是 hcomm 与 `ccu-compiler` 之间的 ABI，**任何对 section 类型、字段、`CcuInstr` 布局的修改都属于 ABI 变更**，必须：
  1. 更新本 RFC 此节，列入变更条目。
  2. 在 hcomm 仓 issue 中 cc 编译器仓 maintainer，确认其同步发版。
  3. bump `version` 或 `abiRev`。
- **灰度策略**：先在 internal CI 把所有 ST 用 `auto` 跑通；再让特定算子用 `HCCL_CCU_KERNEL_SOURCE=module` 跑全量回归；通过后该算子的旧实现仅作为 oracle 保留。

### 7. 测试方案

#### 7.1 UT

> **已迁出（2026-06-10）**：下列 loader 解析 / 错误路径 UT 随软件 loader 迁至编译器仓
> （`ccu_translator` 的 `test/Unit/ccu_loader_test.cpp` + `ccuobj_reader_test.cpp` + lit，
> 覆盖 header/abiRev/越界/未知 section/kernel 名/args 数量/module load 等）。本仓不再持有
> `test/ut/framework/ccu_aot/`。hcomm 侧 UT 待接 live runtime 后新增（薄绑定层 + 硬件 parity）。

- ~~`test/ut/framework/ccu_aot/`：parity 测试（§5）。~~ → 编译器仓 loader 单测。
- ~~`test/ut/framework/ccu_aot/loader_test.cc`：header/abiRev/越界/... 错误路径。~~ → 编译器仓
  `ccu_loader_test.cpp`（已覆盖这些 + abiRev=2 拒绝）。
- ~~`build.sh --ut --cov` 的 `lcov -e` 白名单加入 `aot_loader/`。~~ → 该目录已删，无需白名单。

#### 7.2 ST

- 新增 `test/st/algorithm/testcase/ccu_aot/` 与 `build.sh` 标志 `--ccu_aot_testcase`。
- 复用 `--legacy_ccu_*` 套件中已有的 1D/2D 用例，在脚本层用 `HCCL_CCU_KERNEL_SOURCE=module` 重跑，断言端到端结果一致。
- legacy ST 套件 `--legacy_ccu_*` 继续存在直到旧路径删除。

#### 7.3 持续集成

- hcomm CI 新增 job `ccu-aot-parity`，pull 编译器仓最新 release fixtures → 跑 `ccu_aot` UT。
- 编译器仓 CI 反向：拉本仓的 `parity_test` 二进制（or oracle 头）做对端验证。

### 8. 风险评估

| 风险 | 影响 | 应对 |
| --- | --- | --- |
| 跨仓节奏不一致，编译器仓 RFC 滞后 | 高 | 本 RFC merge 时只保证 hcomm 侧 §2/§3 完整；编译器侧 RFC 用 link 引用，不堵塞本仓 loader 框架落地 |
| `.ccuobj` ABI 后续频繁变 | 高 | 单设独立 `abiRev`，与 `version` 分离；fixture 文件名带 `-abiNN` 后缀避免 stale 误用 |
| `RESOURCE_MANIFEST` 与旧 `CcuResReq` 字段漂移 | 中 | runtime 用同一 struct（`CcuResReq`）做内存表示，loader 只填字段；新增字段必须同时升 `abiRev` |
| Parity 测试只能覆盖到编译器仓发布的 fixture | 中 | hcomm 仓的 oracle 子集决定 fixture 范围，缺失即时 fail；ST 端到端覆盖 oracle 之外的场景 |
| 旧路径死代码膨胀 | 低 | feature flag `OFF` 构建在 CI 上每周跑一次，保证旧代码可拆 |
| 用户混用新老接口造成资源冲突 | 中 | loader 申请的资源走 `ccuContainer`，与老路径同一池；module load 时检查与 legacy register 的资源是否冲突，冲突则报 `HCCL_E_INTERNAL` 并打印诊断 |

### 9. 替代方案

1. **薄壳 C wrapper（旧版 RFC 0001）**：仅把 C++ EDSL 包装成 C handle/builder API。否决：不符合"完全替换"目标，外部用户仍要 host 端跑 IR 构造。
2. **运行时 JIT**：runtime 内嵌 LLVM 在 load 时 JIT。否决：体积大、启动慢，且与"AOT 静态产物"目标冲突。
3. **直接发 LLVM bitcode**：runtime 调 LLVM 工具链 lower。否决：runtime 体积膨胀且 deployment 复杂；微码格式过于稳定，没必要拖 LLVM 进设备测路径。

## 开放问题

- `.ccuobj` 是否需要密码学签名？**v1 不签名**。依据：当前 CCU 路径下，微码（`CcuInstr[]`）就是 host 在 `CcuKernelMgr::Translate` 后构造、未签名直接送 `rtCCULaunch`；`rtCCULaunch` 不做签名校验（参见 `rt_external_kernel.h:267` 与 stub `test/ut/stub/llt_hccl_stub_rts.cc:47`）；现有签名（`cann-hcomm-compat.tar.gz` / `cann-hccd-compat.tar.gz` / `aicpu_hcomm.tar.gz`）只覆盖**设备 / host 端的库与服务二进制**，不覆盖任何具体算法微码。`.ccuobj` 的信任级别等同于今天的"host 内存中临时构造的 `CcuInstr[]`"，无需密码学签名。仅以 `headerChecksum` (CRC64-XZ) 检测分发损坏。若未来设备固件升级要求微码必须签名，按 `abiRev` bump 处理。
- module 是否支持同名 kernel 多版本（如 fp16 / bf16 不同特化）？初版每个 kernel 名唯一；后续可扩 `KERNEL_TABLE` 加 `variantSelector`。
- 是否需要在 `.ccuobj` 中携带反向链回源码 hash，供 profiling/调试关联？放 `DEBUG_INFO` section，optional。
- 旧 `HcclCcuKernelRegisterFinish` 阶段做的资源全局编排（多个 kernel 共享资源池）在新路径下如何对应？倾向于在 `HcclCcuModuleLoad` 内一次性完成 module 内所有 kernel 的资源编排；跨 module 共享留为 future work。
- `ccu-compiler` 仓的正式名称、所有权、首版 release 时间，待 SIG 决议。

---

## 评审记录

评审过程在 PR 评论区进行，详细评审意见请参阅对应的 PR 评论。
