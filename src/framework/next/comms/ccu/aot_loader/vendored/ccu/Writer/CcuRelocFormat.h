//===- CcuRelocFormat.h -------------------------------------------*- C++ -*-===//
//
// Copyright (c) 2026 Huawei Technologies Co., Ltd.
// Licensed under CANN Open Software License v2.0. See LICENSE for details.
//
//===----------------------------------------------------------------------===//
//
// RFC 0004 RELOCATION section structures + pool/kind enums.
//
// Split out of CcuobjFormat.h so consumers can use the reloc table types and
// the table-driven applier (RelocApply.h) WITHOUT pulling in the vendored
// CcuMicrocodeV1.h. That matters for lib/Runtime/ccu_aot_adapter.cpp: it is
// compiled against the *deployed* hcomm headers (CANN pkg_inc), whose
// `hcomm::CcuRep::CcuInstr` must not collide with this repo's vendored copy
// (see examples/hw_verify/Makefile — mixing them causes layout mismatch /
// heap corruption). These structs are pure fixed-width integers with zero
// CcuInstr dependency, so the adapter includes this header freely.
//
// CcuobjFormat.h includes this header, so the `ccu::ccuobj` reloc symbols stay
// in their original namespace and every existing include keeps working.
//
//===----------------------------------------------------------------------===//

#ifndef CCU_WRITER_CCU_RELOC_FORMAT_H
#define CCU_WRITER_CCU_RELOC_FORMAT_H

#include <cstdint>

namespace ccu::ccuobj {

// -- Relocation section (RFC 0004) -------------------------------------------

/// The writer emits microcode with *pool-local 0-indexed* resource ids
/// (xn/gsa/cke/ms) and *logical* channel / notify indices. The runtime
/// allocates each pool as a contiguous physical segment whose base is
/// generally non-zero, and resolves physical channel/notify ids only at
/// launch. A loader must therefore relocate every id-typed field before
/// executing the microcode.
///
/// RFC 0004 makes that relocation self-describing: the writer — which already
/// knows exactly which byte of which instruction holds which pool's id —
/// emits a table of `RelocEntry`. Any loader (this repo's adapter, or hcomm's
/// official `.ccuobj` loader) then relocates mechanically by "read byteOff,
/// look up physical base for pool, apply kind", with zero per-opcode
/// knowledge. This removes the hand-maintained opcode switch in
/// `ccu_aot_adapter.cpp` that silently drifts when the writer's field layout
/// changes.
///
/// Section body layout:
///   RelocSectionHeader
///   RelocKernelHeader[kernelCount]   // KernelTable order; indexes into entries
///   RelocEntry[totalEntryCount]      // all kernels' entries concatenated
///
/// Per-kernel slicing lives in this section (option (b) in RFC 0004 § 2) so
/// the 64-byte `KernelEntry` is untouched and rev-2 readers stay compatible
/// (they ignore unknown section 0x08).

struct RelocSectionHeader {
    uint32_t kernelCount;      // == KernelTable entry count
    uint32_t entrySize;        // == sizeof(RelocEntry); forward-compat self-check
    uint64_t totalEntryCount;  // total RelocEntry count across all kernels
};
static_assert(sizeof(RelocSectionHeader) == 16,
              ".ccuobj RelocSectionHeader layout");

struct RelocKernelHeader {
    uint64_t entryOff;   // starting RelocEntry index (not a byte offset)
    uint64_t entryCount; // number of entries for this kernel
};
static_assert(sizeof(RelocKernelHeader) == 16,
              ".ccuobj RelocKernelHeader layout");

/// Which physical base/table a relocated field belongs to.
enum class RelocPool : uint8_t {
    Xn           = 0,   // += physical xn pool base
    Gsa          = 1,   // += physical gsa pool base
    Cke          = 2,   // += physical cke pool base
    Ms           = 3,   // += physical ms pool base
    // Launch-time Physical lookups (RFC 0004 Step 2b). Resolved via the loader's
    // PhysLookups callbacks, not a pool-base add — channel/notify physical ids
    // are only known at launch (the adapter dlsym's hcomm's CcuUrmaChannel).
    Channel      = 4,   // physChannelId[*field - 1] (1-based; 0 = event mode)
    NotifyCkeRmt = 5,   // getRmtCke(*field) — notify-mode SyncCKE.rmtCKEId
    NotifyCkeLoc = 6,   // getLocCke(*field) — notify-mode SyncCKE.locCKEId
};

/// How to apply the relocation to the (uint16_t) field at `byteOff`.
enum class RelocKind : uint8_t {
    AddBase    = 0,  // *field += physBase[pool]            (unconditional)
    AddBaseTok = 1,  // if (*field) *field += physBase[pool] (token sentinel 0)
    Physical   = 2,  // *field = physTable[pool][*field]    (channel/notify)
};

/// One relocation: the field at `byteOff` within CcuInstr `instrIdx`
/// (kernel-local) is relocated against `pool` using `kind`. All relocated
/// fields are 16-bit (every CcuInstr id field is uint16_t); the loader reads
/// `*reinterpret_cast<uint16_t*>(base + byteOff)`.
struct RelocEntry {
    uint32_t instrIdx;   // which CcuInstr (kernel-local, 0-based)
    uint16_t byteOff;    // field's byte offset within the 32B CcuInstr
    uint8_t  pool;       // RelocPool
    uint8_t  kind;       // RelocKind
};
static_assert(sizeof(RelocEntry) == 8, "RelocEntry packed to 8 bytes");

} // namespace ccu::ccuobj

#endif // CCU_WRITER_CCU_RELOC_FORMAT_H
