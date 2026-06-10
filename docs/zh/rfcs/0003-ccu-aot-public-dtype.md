# RFC 0003 — 把 v1 `CcuInstr` 的 5-bit `dataType` 编码 promote 到 `pkg_inc/`

- 起始日期：2026-05-19
- RFC PR 编号：（待补充）
- 相关 Issue：（待补充）
- 相关 RFC：[`0001-ccu-aot-compilation.md`](./0001-ccu-aot-compilation.md) § 2 / § 6（`.ccuobj` ABI 合约）；
  [`0002-ccu-aot-public-microcode-codes.md`](./0002-ccu-aot-public-microcode-codes.md)（同形态的 type/code 常量公开化）；
  `ccu-compiler` 仓 [`docs/rfcs/0002-ccu-instr-binary-encoding.md`](https://gitcode.com/qin437231/ccu_translator/blob/main/docs/rfcs/0002-ccu-instr-binary-encoding.md)
  阻塞点 § 4
- 状态：草案（实现一并提交）

---

## 概要

新增公共头 **`pkg_inc/hcomm/ccu/ccu_microcode_dtype.h`**，把
`CcuV2::CcuInstrReduce::dataType`（以及 `CcuInstrTransLocMemToLocMS::dataType`
等同位宽 5-bit 字段）所使用的 **10 个 on-wire 取值**（FP32=0 / FP16=1 / BFP16=2 /
HIF8=3 / FP8E4M3=4 / FP8E5M2=5 / INT8=6 / UINT8=7 / INT16=8 / INT32=9）作为
`.ccuobj` 字节 ABI 的一部分公开出去，并提供两条 `constexpr` 谓词标注
Reduce.Add（SUM）与 Reduce.Max/Min 各自接受的子集。

数值与 `src/legacy/unified_platform/ccu/ccu_microcode/ccu_assist.cpp:118-147`
中现存的私有 map（`ccuSumDataTypeMap` / `ccuMaxMinDataTypeMap`）**逐字节一致**。

## 背景与动机

### 现状

`pkg_inc/hcomm/ccu/ccu_microcode_v1.h` 已经把 `CcuInstr*` 的位域结构（含
`uint16_t dataType : 5`）公开。但 `dataType` 字段**写哪个值**目前只在
`src/legacy/unified_platform/ccu/ccu_microcode/ccu_assist.cpp:118-147` 给出：

```cpp
uint16_t GetCcuDataType(DataType dataType, ReduceOp reduceOp)
{
    static std::map<DataType, uint16_t> ccuSumDataTypeMap = {
        {DataType::FP32, 0},    {DataType::FP16, 1}, {DataType::BFP16, 2},
        {DataType::HIF8, 3},    {DataType::FP8E4M3, 4}, {DataType::FP8E5M2, 5},
        {DataType::INT8, 6},    {DataType::UINT8, 7}, {DataType::INT16, 8},
        {DataType::INT32, 9},
    };

    static std::map<DataType, uint16_t> ccuMaxMinDataTypeMap = {
        {DataType::FP32, 0},  {DataType::FP16, 1},  {DataType::BFP16, 2},
        {DataType::INT8, 6},  {DataType::UINT8, 7}, {DataType::INT16, 8},
        {DataType::INT32, 9},
    };
    // ...
}
```

注意 `DataType`（`src/legacy/common/types/data_type.h`）是 `MAKE_ENUM` 的 host
枚举类，其底层存储值（INT8=0, INT16=1, ..., FP16=3, FP32=4, ...）**与 on-wire
5-bit 编码不同**。所以 map 是必要的；on-wire 编码的 10 个数字才是 `.ccuobj`
合约。

### 来自下游的具体阻塞

`ccu-compiler` 仓 `docs/rfcs/0002-ccu-instr-binary-encoding.md` "阻塞点 § 4"
的描述与本 RFC 解决目标完全对应：

> dtype 值表 —— `pkg_inc/hcomm/ccu/ccu_datatype_v1.h` 已存在，但内容是 CcuRep
> wrapper classes ... canonical 映射目前只在 hcomm 私有
> `src/legacy/unified_platform/ccu/ccu_microcode/ccu_assist.cpp:118-147`
> ... AGENTS.md 仅允许 vendor `pkg_inc/`，因此仍待 hcomm 把此表 promote
> 到公共头。

下游 writer 当前直接把自己 MLIR dialect 的 `Ccu_DataTypeAttr` 枚举值塞进 5-bit
字段（dialect 枚举为 f16=0, f32=1, i8=3, i16=4, i32=5 ...），与 hcomm 期望的
on-wire 值（FP32=0, FP16=1, INT8=6, INT16=8, INT32=9 ...）不对齐，跨仓 parity
fixture 在所有 reduce 系指令上都会 diff。本 RFC 提供 single source of truth
让下游写一次 dialect → on-wire 转换。

### 为什么不顺手 fix `ccu_assist.cpp`

RFC 0002 同等情形（type/code 公开化）保留了 `src/legacy/...` 那侧的私有副本
不动，理由：legacy 路径在 `Hccl::CcuRep::CcuInstr`（与 `pkg_inc/` 公开的
`hcomm::CcuRep::CcuInstr` 是平行的两套类型）上工作，且 EDSL 路径将在 RFC 0001
迁移期末端整段下线，没有必要为短期收益重构。本 RFC 沿用同节奏：只新增公共
头，不动 `ccu_assist.cpp`。

## 详细设计

### 1. 总体架构

新增公共头：

```
pkg_inc/hcomm/ccu/ccu_microcode_dtype.h
```

`pkg_inc/hcomm/ccu/` 已有同系列头（`ccu_microcode_v1.h`、`ccu_microcode_codes.h`、
`ccu_datatype_v1.h`），本头紧跟此命名约定。

不带 `_v1` 后缀的理由与 `ccu_microcode_codes.h` 同：on-wire 编码值不预期随 v2
变化（4-bit `type` 字段还有 0x4..0xF 共 12 个空位，未来扩 v2 op 时**追加**新
encoded 取值、不修改既有取值）。

### 2. 接口设计

```cpp
#ifndef CCU_MICROCODE_DTYPE_H
#define CCU_MICROCODE_DTYPE_H

#include <cstdint>

namespace hcomm {
namespace CcuRep {

// v1 `CcuInstr` 5-bit `dataType` 字段（出现在 `CcuV2::CcuInstrReduce` /
// `CcuInstrTransLocMemToLocMS` 等 instr）on-wire 取值。
//
// 这些是 `.ccuobj` 字节 ABI 的一部分（RFC 0001 § 2），不是任何 host C++ 枚举
// 的别名 —— 消费者（编译器 writer / 第三方 parser）需要在自己的 dtype 域
// （MLIR attr / HcclDataType / 私有 enum）和本 namespace 给出的 on-wire 值
// 之间做一次 explicit 映射。
//
// Reduce.Add 支持 10 个取值（0..9 全部），Reduce.Max / Reduce.Min 只支持
// 浮点 fp32/fp16/bf16 与整数 i8/u8/i16/i32 共 7 个，HIF8/FP8E4M3/FP8E5M2
// 不支持（hcomm v1 ISA 硬约束）。
namespace ReduceDataType {
inline constexpr uint16_t Fp32    = 0;
inline constexpr uint16_t Fp16    = 1;
inline constexpr uint16_t Bf16    = 2;  // BFP16
inline constexpr uint16_t Hif8    = 3;  // SUM only
inline constexpr uint16_t Fp8E4M3 = 4;  // SUM only
inline constexpr uint16_t Fp8E5M2 = 5;  // SUM only
inline constexpr uint16_t Int8    = 6;
inline constexpr uint16_t Uint8   = 7;
inline constexpr uint16_t Int16   = 8;
inline constexpr uint16_t Int32   = 9;
} // namespace ReduceDataType

// 谓词：on-wire `dt` 是否合法作为 `Reduce.Add` (SUM) 的 dataType 字段。
constexpr bool IsValidForReduceSum(uint16_t dt) {
    return dt <= ReduceDataType::Int32;
}

// 谓词：on-wire `dt` 是否合法作为 `Reduce.Max` / `Reduce.Min` 的 dataType
// 字段。HIF8 / FP8E4M3 / FP8E5M2 不支持。
constexpr bool IsValidForReduceMaxMin(uint16_t dt) {
    return (dt == ReduceDataType::Fp32) || (dt == ReduceDataType::Fp16) ||
           (dt == ReduceDataType::Bf16) || (dt == ReduceDataType::Int8) ||
           (dt == ReduceDataType::Uint8) || (dt == ReduceDataType::Int16) ||
           (dt == ReduceDataType::Int32);
}

} // namespace CcuRep
} // namespace hcomm

#endif // CCU_MICROCODE_DTYPE_H
```

#### 命名取舍

- **`ReduceDataType` 而不是 `DataType`**：避免与 `Hccl::DataType`（host 枚举类）
  名称冲撞；同时显式标注这是 reduce/cast 系 instr 用的 on-wire 编码，与 host
  枚举值不通用。下游消费者从函数签名就能识别"啊这是 5-bit 字段的值，不能
  直接当 `HcclDataType` 用"。
- **`Fp32` 而不是 `FP32`**：与 RFC 0002 公开头 `InstrType::Load` /
  `LoadCode::LoadImdToXn` 的 CamelCase 一致。旧 `FP32` 全大写风格只在 `Hccl::`
  侧 `MAKE_ENUM` 内出现。
- **两个谓词函数**：单字面常量不足以表达"Max/Min 不接受 FP8 系"这个 ISA 约束。
  把约束以 `constexpr bool` 形式 vendor 出去，让消费者在编码时显式校验，比让
  消费者自己重抄白名单稳健。

### 3. 数据结构

无新数据结构。

### 4. 关键逻辑

无运行时逻辑。Header-only `inline constexpr` + `constexpr` 函数。

### 5. 兼容性考虑

#### 5.1 ABI

`CcuInstr*::dataType` 字节值不变；本 RFC 只把已经隐式生效的合约显式公开。
RFC 0001 § 6 的 `abiRev` **不需要 bump**。

#### 5.2 编译时 / 链接时

Header-only（`inline constexpr` + `constexpr`），无 ODR 风险，无新增链接依赖。
`pkg_inc/hcomm/ccu/ccu_microcode_codes.h` 已是相同形态的先例。

#### 5.3 legacy 路径

`src/legacy/unified_platform/ccu/ccu_microcode/ccu_assist.cpp` 的
`ccuSumDataTypeMap` / `ccuMaxMinDataTypeMap` **保持不变**。与 RFC 0002 § 4.2
同节奏。EDSL 路径在 RFC 0001 迁移期末端一并下线。

#### 5.4 下游消费者

- `ccu-compiler` writer：vendor 本头到 `include/ccu/Writer/CcuMicrocodeDtype.h`
  （比照 vendor `ccu_microcode_codes.h` 的做法）。Writer 内补一个 dialect
  `Ccu_DataTypeAttr` → `ReduceDataType::*` 的小转换函数（dialect 11 个 enum
  与 on-wire 10 个不是 1:1：dialect 的 i64/u16/u32/u64 在 v1 ISA 没有对应
  reduce 编码，writer 在编译期就 `emitOpError`）。
- 第三方 `.ccuobj` parser：直接 `#include` 本头做 `dataType` 字段反向解析。

### 6. 测试方案

只新增 header-only 公共头、无 cpp 改动，理论上没有回归面。

- 本仓 CI：`bash build.sh --ut --noexec` 应只多链一份 header，不影响任何已
  有目标的编译。
- 不新增专用单测：常量值与 `ccu_assist.cpp` 现存私有 map 同源；双向数值对账
  由 RFC 0001 § "parity 测试框架" 节奏推进时一并加进 `test/ut/framework/
  ccu_aot/`。

下游（`ccu-compiler`）侧测试：
- 该仓 `test/EndToEnd/microcode-notify-reduce.mlir` 现行快照写的是 dialect 直
  传值（f16 → 0），本 RFC 落地后 writer 改写 canonical 值（f16 → 1），快照
  会被该仓本轮 PR 一并刷新；不需要 hcomm 这边额外配合。

## 风险评估

| 风险 | 应对 |
| --- | --- |
| 公开 on-wire 编码后 hcomm 内部今后想改值会被外部锁死 | 与 `.ccuobj` 字节合约的现状一致——这些值本来就影响磁盘字节、想改本来就要 abiRev bump，公开只是把这件事说清楚 |
| `IsValidForReduceMaxMin` 白名单遗漏新增 dtype | 新增 dtype 时必须同时审 SUM / MAX·MIN 是否支持；RFC 0001 迁移期末把 `ccu_assist.cpp` 的 map 移到本头当 canonical source 后该风险自动消失 |
| 命名 `ReduceDataType` 暗示只用于 Reduce instr，但同字段也出现在 TransLocMemToLocMS::dataType 上 | 文档注释里显式列出"出现在 `CcuV2::CcuInstrReduce` / `CcuInstrTransLocMemToLocMS` 等 instr"；如果将来真有一个非 reduce 系 instr 用了不同的 5-bit 编码语义，再加平行 namespace |

## 替代方案

1. **直接复用 `Hccl::DataType` 枚举值作为 on-wire 编码**。被否决：两套值不对齐
   （`Hccl::DataType` host enum 的存储值 INT8=0 / INT16=1 / ... 与 on-wire
   INT8=6 / INT16=8 / ... 完全不同），强行让它们一致会破坏 `Hccl::` 侧 EDSL
   已有的依赖关系。
2. **暴露 `enum class CcuReduceDataType`** 而不是 namespace + `inline constexpr`。
   可以做，但与 RFC 0002 落地的 `ccu_microcode_codes.h` 选用的风格不一致；
   `enum class` 还会导致下游 `static_cast<uint16_t>(...)` 才能塞进 5-bit 字段，
   而 namespace + `inline constexpr uint16_t` 直接对齐 wire 类型。
3. **把 5-bit 表加到 `ccu_microcode_codes.h` 而不是新建头**。被否决：那个头
   是 instr type/code 的 dispatch dispatch 表，混进 dtype 编码会让命名空间
   语义稀释。本 RFC 选择独立头，与 `ccu_microcode_v1.h` 的多头细分风格一致。

## 开放问题

无。本 RFC 与实现 commit 同一 PR 提交（参见 PR 评审记录）。

---

## 评审记录

PR 评论区进行。
