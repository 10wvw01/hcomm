# RFC 0002 — 把 v1 `CcuInstr` 的 type/code 常量导出到 `pkg_inc/`

- 起始日期：2026-05-19
- RFC PR 编号：（待补充）
- 相关 Issue：（待补充）
- 相关 RFC：[`0001-ccu-aot-compilation.md`](./0001-ccu-aot-compilation.md) § 2 / § 6（`.ccuobj` ABI 合约）；
  `ccu-compiler` 仓 [`docs/rfcs/0002-ccu-instr-binary-encoding.md`](https://gitcode.com/qin437231/ccu_translator/blob/main/docs/rfcs/0002-ccu-instr-binary-encoding.md)（编译器侧 writer 的迁移路径）
- 状态：草案

---

## 概要

新增公共头 **`pkg_inc/hcomm/ccu/ccu_microcode_codes.h`**，把
`CcuInstrHeader.{type, code}` 字节字段所需的常量集（`Load/Ctrl/Trans/Reduce`
四个 `type` 取值 + 它们各自的 `code` 子取值，共 ~25 个常量）作为 `.ccuobj` 字节
ABI 的一部分公开出去。

数值与 `src/legacy/unified_platform/ccu/ccu_microcode/ccu_microcode.cpp` 匿名 namespace
（namespace 名 `Hccl::CcuRep`，legacy 自有一套 `CcuInstr` 副本）中现存的私有常量
**逐字节一致**；这是 RFC 0001 § 2 已声明字节合约的合理延展。

本 RFC **不动** legacy `Hccl::CcuRep` 路径（其使用自己的 `src/legacy/.../ccu_microcode.h`
与同名常量，namespace 与 `pkg_inc/` 公开的 `hcomm::CcuRep::CcuInstr` 不同 ——
two parallel stacks 的局面在 RFC 0001 落地之前已存在，本 RFC 不解耦它们）。本
RFC 服务的是 **AOT 消费者**（`ccu-compiler` writer + 第三方 `.ccuobj` parser），
它们消费的是 `pkg_inc/hcomm/ccu/ccu_microcode_v1.h` 里的 `hcomm::CcuRep::CcuInstr`。

## 背景与动机

### 现状

#### 两套 namespace 并存

`pkg_inc/hcomm/ccu/ccu_microcode_v1.h` 公开 `namespace hcomm::CcuRep` 下的 `CcuInstr`、
`InstrHeader()`、`Load*Instr()` 等 setter 原型。

`src/legacy/unified_platform/ccu/ccu_microcode/{ccu_microcode.h, ccu_microcode.cpp}` 维
护一套 `namespace Hccl::CcuRep` 下的 **同名** 类型副本与对应实现，cpp 内匿名 namespace
里有一份 `LOAD_TYPE`/`*_CODE` 常量。这是迁移期遗物，跟随旧 C++ EDSL 算法路径
（RFC 0001 § "现状" 描述的那一套）。

两者实现机制相同（位域、值相同），但 namespace 不一致。本 RFC **只在公共
（`hcomm::`）侧** 增加常量出口；legacy（`Hccl::`）侧保持原状直到 EDSL 算法
迁移完毕，届时整段 legacy 代码会按 RFC 0001 § "迁移期" 节奏下线。

#### `CcuInstrHeader` 位域

`ccu_microcode_v1.h` (`pkg_inc/`) 公开：

```cpp
union CcuInstrHeader {
    struct {
        uint16_t code : 11;
        uint16_t type : 4;
        uint16_t reserved : 1;
    };
    uint16_t header;
};
```

但是 `type` 与 `code` **取哪些值** 是由 `ccu_microcode.cpp:18-55` 的匿名 namespace
私有定义的：

```cpp
namespace {
constexpr uint16_t LOAD_TYPE   = 0x0;
constexpr uint16_t CTRL_TYPE   = 0x1;
constexpr uint16_t TRANS_TYPE  = 0x2;
constexpr uint16_t REDUCE_TYPE = 0x3;

constexpr uint16_t LOADSQEARGSTOGSA_CODE = 0x0;
// ... 共 ~25 个常量
} // namespace
```

也就是说，今天**任何想生成或解析 `CcuInstr` 字节的代码** —— 包括正在按 RFC 0001
推进的 AOT 编译器 `ccu_translator` 仓的 writer —— 只能：

1. 链接 `ccu_microcode.cpp` 暴露的 `LoadSqeArgsToGSAInstr(...)` 等 setter，但
   这是 host C++ API 入口，AOT 编译器不便在编译期调用。
2. 私下抄一份数值（重复"魔数"，且未来 hcomm 改值时跨仓静默 broken）。
3. 等到 runtime 跑出 `CcuInstr*` 来 `memcmp`（runtime 才能解的字节，编译期不可
   见，违背 AOT）。

三种都不可接受。AGENTS.md 明令编译器仓"不链接 hcomm 内部 C++ 头"，且 RFC 0001
§ "跨仓 ABI" 把 `.ccuobj` 的字节布局作为合约源，那么 **type/code 的具体取值就是
合约的一部分**，必须出现在 `pkg_inc/`。

### 来自下游的具体阻塞

`ccu_translator` 仓的 [`docs/rfcs/0002-ccu-instr-binary-encoding.md`](https://gitcode.com/qin437231/ccu_translator/blob/main/docs/rfcs/0002-ccu-instr-binary-encoding.md)
"阻塞点 (precondition)" 第 1 项明确把"hcomm 把 type/code 常量迁出私有
namespace"列为前置条件。本 RFC 正是为解开它。

## 详细设计

### 1. 总体架构

新增公共头：

```
pkg_inc/hcomm/ccu/ccu_microcode_codes.h
```

`ccu_microcode.cpp` 改为 `#include "ccu_microcode_codes.h"`，删除自己匿名 namespace
里的对应 `constexpr`。语义保持比特一致；不引入新数值、不改变现有任意常量的取值。

### 2. 接口设计

公共头骨架：

```cpp
#ifndef CCU_MICROCODE_CODES_H
#define CCU_MICROCODE_CODES_H

#include <cstdint>

namespace hcomm {
namespace CcuRep {

// `CcuInstrHeader.type` 顶层 4-bit 分组。
namespace InstrType {
inline constexpr uint16_t Load    = 0x0;
inline constexpr uint16_t Ctrl    = 0x1;
inline constexpr uint16_t Trans   = 0x2;
inline constexpr uint16_t Reduce  = 0x3;
} // namespace InstrType

// `CcuInstrHeader.code` 11-bit 子分组，按 InstrType 命名空间各自编号。
namespace LoadCode {
inline constexpr uint16_t LoadSqeArgsToGSA = 0x0;
inline constexpr uint16_t LoadSqeArgsToXn  = 0x1;
inline constexpr uint16_t LoadImdToGSA     = 0x2;
inline constexpr uint16_t LoadImdToXn      = 0x3;
inline constexpr uint16_t LoadGSAXn        = 0x4;
inline constexpr uint16_t LoadGSAGSA       = 0x5;
inline constexpr uint16_t LoadXX           = 0x6;
} // namespace LoadCode

namespace CtrlCode {
inline constexpr uint16_t Loop      = 0x0;
inline constexpr uint16_t LoopGroup = 0x1;
inline constexpr uint16_t SetCKE    = 0x2;
inline constexpr uint16_t ClearCKE  = 0x4;
inline constexpr uint16_t Jmp       = 0x5;
} // namespace CtrlCode

namespace TransCode {
inline constexpr uint16_t TransLocMemToLocMS  = 0x0;
inline constexpr uint16_t TransRmtMemToLocMS  = 0x1;
inline constexpr uint16_t TransLocMSToLocMem  = 0x2;
inline constexpr uint16_t TransLocMSToRmtMem  = 0x3;
inline constexpr uint16_t TransRmtMSToLocMem  = 0x4;
inline constexpr uint16_t TransLocMSToLocMS   = 0x5;
inline constexpr uint16_t TransRmtMSToLocMS   = 0x6;
inline constexpr uint16_t TransLocMSToRmtMS   = 0x7;
inline constexpr uint16_t TransRmtMemToLocMem = 0x8;
inline constexpr uint16_t TransLocMemToRmtMem = 0x9;
inline constexpr uint16_t TransLocMemToLocMem = 0xa;
inline constexpr uint16_t SyncCKE             = 0xb;
inline constexpr uint16_t SyncGSA             = 0xc;
inline constexpr uint16_t SyncXn              = 0xd;
} // namespace TransCode

namespace ReduceCode {
inline constexpr uint16_t Add = 0x0;
inline constexpr uint16_t Max = 0x1;
inline constexpr uint16_t Min = 0x2;
} // namespace ReduceCode

} // namespace CcuRep
} // namespace hcomm

#endif // CCU_MICROCODE_CODES_H
```

命名风格选 **namespace + CamelCase** 而不是直接平铺 `LOAD_TYPE` `LOADIMDTOGSA_CODE`，
理由：
1. 与 `pkg_inc/` 现存其他公共头（`ccu_kernel.h` 里 `CcuRep::Variable` 等）一致。
2. 平铺常量在跨仓使用时容易撞上下游已有的宏（如 `LOAD_TYPE` 在 hcomm 之外可能
   有别的含义）；用 namespace 隔离干净。
3. `ccu_microcode.cpp` 改写 1 行就能把现有引用从 `LOAD_TYPE` 改成
   `InstrType::Load`，工作量小、diff 干净。

旧名（`LOAD_TYPE` 等）**不保留**。理由：它们本来就是匿名 namespace 私有，没有
任何外部依赖。

### 3. 数据结构

无新数据结构。常量值与现有匿名 namespace 一字节不差。

### 4. 实现细节

#### 4.1 公共头落位

`pkg_inc/hcomm/ccu/` 已有同系列头文件（`ccu_microcode_v1.h`、`ccu_instr_info_v1.h`、
`ccu_datatype_v1.h` 等）；新头紧跟此命名约定。

新头不带后缀 `_v1`：常量值不预期随 v2 变化（v2 microcode 在
`ccu_microcode_v1.h` 的 `CcuMicroCodeV2` union 内补充 op，但 type/code 编号方案
不会冲突）。如果将来 v2 真的需要扩 type 取值（4-bit 还有 0x4..0xF 共 12 个空位），
本头**追加**新成员、不修改旧值。

#### 4.2 legacy 路径不动

`src/legacy/unified_platform/ccu/ccu_microcode/ccu_microcode.cpp` 的匿名 namespace
**保持不变**：它在 `Hccl::CcuRep::CcuInstr` 上工作，与 `hcomm::CcuRep::CcuInstr`
是平行的两个类型，硬同步两边的常量需要先合并 namespace —— 那是 RFC 0001 § "迁移期"
末期的任务，不属于本 RFC。

后果：现存 legacy 代码继续以 `LOAD_TYPE` 形式引用，与本 RFC 引入的
`hcomm::CcuRep::InstrType::Load` 数值一致但是不同符号。EDSL 路径下线时一并清理。

### 5. 兼容性考虑

#### 5.1 ABI

`CcuInstrHeader.{type,code}` **字节值不变**。已发布的 `.ccuobj` 文件可继续被
新版 hcomm runtime 加载。RFC 0001 § 6 的 `abiRev` **不需要 bump**：bumping
abiRev 的触发条件是"字节布局 / 编码变更"，本变更属于 spec 公开化，编码本身不动。

#### 5.2 编译时 / 链接时

`ccu_microcode_codes.h` 是 header-only（`inline constexpr`），无 ODR 风险，无新
增链接依赖。`pkg_inc/` 内已有同款 inline-constexpr 风格头作为先例。

#### 5.3 下游消费者

- `ccu_translator` 仓 writer：将 `#include "hcomm/ccu/ccu_microcode_codes.h"`
  （或在仓内 vendored 一份与本头逐字符一致的副本，依其 AGENTS.md 跨仓边界
  约束选择）。
- 第三方 .ccuobj 解析工具：同样可以直接引用本头做 header.type 分派。

### 6. 测试方案

只新增公共头、无 cpp 改动，**理论上没有任何回归面**：

- 本仓 CI 上 `bash build.sh --ut --noexec` 应当只多链一份 header（`pkg_inc/` 下的
  inline-constexpr 头），不影响任何已有目标的编译。
- 不需要新增专用单测：常量值 = 旧 legacy 匿名 namespace 取值（保留），双向数值
  对账由 RFC 0001 § "parity 测试框架" 节奏推进时一并加进 `ccu_aot` UT。

下游（`ccu-compiler`）侧的测试：

- 该仓 lit 测试已经 cover 全部 dialect / pass 行为；本 RFC 落地后，该仓 writer
  改用 `pkg_inc` 常量编码 instr，预期会有一轮 `.ccuobj` 二进制快照更新（值仍与
  legacy `Hccl::` 路径生成的 `CcuInstr[]` 比特一致，因为常量数值同源）。

### 7. 不在本 RFC 范围

- **新增 v2 type 编码** —— 等 dialect 需要时扩充。
- **`CcuInstr` 整体二进制布局变更** —— 那是 RFC 0001 § 6 + abiRev 的范畴。
- **`HcclDataType` / `CCU_REDUCE_*` 的公开化** —— 它们已经在
  `pkg_inc/hcomm/ccu/ccu_microcode_v1.h` 顶部公开了，不在本 RFC 范围。

## 风险评估

| 风险 | 应对 |
| --- | --- |
| 公开了 type/code 后，hcomm 内部今后想改值会被外部锁死 | 与 `.ccuobj` 字节合约的现状一致——这些值本来就影响磁盘字节、想改本来就要 abiRev bump，公开只是把这件事说清楚 |
| 命名风格分歧（`namespace + CamelCase` vs 旧 `*_CODE` 全大写） | 旧风格本就只在私有 namespace 用；外部从未见过。新公共头使用 `pkg_inc/` 通行风格 |
| `inline constexpr` 在某些极老 C++14 编译器上不工作 | 本仓 AGENTS.md 已锁 C++14，`inline constexpr`（C++17）在编译选项里默认开启；如果有 CI 上的旧目标，回退用 `static constexpr` 写在匿名 namespace 内 + header guard，等效 |

## 替代方案

1. **保持私有 + 在 hcomm 暴露 setter API 接受 `enum class`**。被否决：AOT 编译
   器不能在 `.ccuobj` writer 内调用 hcomm 主程序的 host 函数，binary writer 必
   须能在不依赖 hcomm runtime 的环境（CI 上的容器、cross-compile target）下纯
   独立运行。
2. **完全照搬旧大写命名 `LOAD_TYPE` 等到 `pkg_inc/`**。可以做，但跨仓使用时会和
   下游已有宏名空间相撞概率较高。
3. **仅暴露一个聚合枚举 `enum class CcuInstrOp`**。被否决：现有 (type, code) 双
   层结构与硬件 InstrHeader 位域天然对应，强行 flatten 成单个枚举后 bit-pack
   反而失真。

## 开放问题

无。

---

## 评审记录

PR 评论区进行。本 RFC 实现 PR 等本 RFC 合入后再提。
