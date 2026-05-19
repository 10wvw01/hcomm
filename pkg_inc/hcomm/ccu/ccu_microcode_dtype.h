/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
 * Description: ccu microcode 5-bit on-wire dataType field encoding (public)
 * Create: 2026-05-19
 *
 * Companion to ccu_microcode_v1.h / ccu_microcode_codes.h. The `dataType`
 * 5-bit bit-field on `CcuV2::CcuInstrReduce` (and same-width fields on
 * `CcuInstrTransLocMemToLocMS` etc.) was previously encoded by a private
 * map in src/legacy/unified_platform/ccu/ccu_microcode/ccu_assist.cpp;
 * it is part of the on-disk `.ccuobj` ABI (RFC 0001 § 2) and is promoted
 * here so AOT consumers (ccu-compiler's writer, third-party .ccuobj
 * parsers) can encode / decode without linking the hcomm runtime. Values
 * are byte-identical to that private set; no abiRev bump. See RFC 0003.
 */

#ifndef CCU_MICROCODE_DTYPE_H
#define CCU_MICROCODE_DTYPE_H

#include <cstdint>

namespace hcomm {
namespace CcuRep {

// v1 `CcuInstr` 5-bit `dataType` field on-wire values. These are part of
// the `.ccuobj` byte ABI, **not** aliases of any host-side DataType enum.
// Consumers must explicitly map from their own dtype domain (MLIR attr,
// HcclDataType, private enum, ...) onto one of the values below before
// writing the instruction.
//
// Reduce.Add (SUM) supports all 10 values; Reduce.Max / Reduce.Min support
// the 7-value subset listed by IsValidForReduceMaxMin (HIF8 and the FP8
// variants are not implemented in v1 ISA for MAX/MIN).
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

constexpr bool IsValidForReduceSum(uint16_t dt)
{
    return dt <= ReduceDataType::Int32;
}

constexpr bool IsValidForReduceMaxMin(uint16_t dt)
{
    return (dt == ReduceDataType::Fp32) || (dt == ReduceDataType::Fp16) ||
           (dt == ReduceDataType::Bf16)  || (dt == ReduceDataType::Int8) ||
           (dt == ReduceDataType::Uint8) || (dt == ReduceDataType::Int16) ||
           (dt == ReduceDataType::Int32);
}

} // namespace CcuRep
} // namespace hcomm

#endif // CCU_MICROCODE_DTYPE_H
