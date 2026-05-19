/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026. All rights reserved.
 * Description: ccu microcode instruction type / code constants (public)
 * Create: 2026-05-19
 *
 * Companion to ccu_microcode_v1.h. CcuInstrHeader.{type, code} bit-field
 * values were previously private to ccu_microcode.cpp's anonymous
 * namespace; they are part of the on-disk `.ccuobj` ABI (RFC 0001 § 2)
 * and have been promoted here so AOT consumers (ccu-compiler's writer,
 * third-party .ccuobj parsers) can encode / decode without linking the
 * hcomm runtime. Values are byte-identical to the previous private set;
 * no abiRev bump.
 */

#ifndef CCU_MICROCODE_CODES_H
#define CCU_MICROCODE_CODES_H

#include <cstdint>

namespace hcomm {
namespace CcuRep {

// `CcuInstrHeader.type` (4-bit) top-level group. 0x4..0xF reserved.
namespace InstrType {
inline constexpr uint16_t Load   = 0x0;
inline constexpr uint16_t Ctrl   = 0x1;
inline constexpr uint16_t Trans  = 0x2;
inline constexpr uint16_t Reduce = 0x3;
} // namespace InstrType

// `CcuInstrHeader.code` (11-bit) subgroup, numbered per InstrType.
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
