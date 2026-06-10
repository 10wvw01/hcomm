//===- RelocApply.h -----------------------------------------------*- C++ -*-===//
//
// Copyright (c) 2026 Huawei Technologies Co., Ltd.
// Licensed under CANN Open Software License v2.0. See LICENSE for details.
//
//===----------------------------------------------------------------------===//
//
// RFC 0004 Step 4: table-driven `.ccuobj` microcode relocation.
//
// The writer emits a RELOCATION section (see CcuobjFormat.h / RFC 0004) that
// records, per id-typed CcuInstr field, which physical resource pool it belongs
// to and how to apply the base. A loader replays that table mechanically — no
// per-opcode knowledge — replacing the hand-written `relocateMicrocode` switch
// in lib/Runtime/ccu_aot_adapter.cpp (the B-plan that silently drifts when the
// writer's field layout changes).
//
// This header is deliberately hcomm-free: it addresses fields by raw byte
// offset into the 32-byte CcuInstr array, so both the adapter (which has
// hcomm's CcuInstr type) and the host-side equivalence test (which uses the
// vendored cfmt::CcuInstr) include the same single source of truth.
//
//===----------------------------------------------------------------------===//

#ifndef CCU_WRITER_RELOC_APPLY_H
#define CCU_WRITER_RELOC_APPLY_H

#include "ccu/Writer/CcuRelocFormat.h"

#include <cstddef>
#include <cstdint>

namespace ccu::ccuobj {

/// Physical pool base ids, indexed by RelocPool. hcomm allocates each resource
/// pool as a contiguous segment whose base is generally non-zero (observed on
/// hardware: xn@144, gsa@48, cke@224); these come from the runtime's resource
/// repository query at register time.
struct PhysBases {
    uint32_t xn  = 0;
    uint32_t gsa = 0;
    uint32_t cke = 0;
    uint32_t ms  = 0;
};

/// Apply one kernel's resource-pool relocations to its microcode buffer.
///
/// `instrBytes` points at the kernel's CcuInstr array (instrCount * 32 bytes).
/// Each RelocEntry names a 16-bit field by (instrIdx, byteOff); the field is
/// rebased against `base` per its pool and kind:
///   - AddBase:    *field += physBase[pool]                 (unconditional)
///   - AddBaseTok: if (*field) *field += physBase[pool]     (token sentinel 0)
///   - Physical:   skipped here — channel/notify ids are resolved at launch
///                 (see applyChannelNotifyRelocs / RFC 0004 Step 2b).
/// Channel / NotifyCkeRmt / NotifyCkeLoc pools are likewise skipped (they only
/// appear with Physical). This mirrors the writer's buildKernelRelocs
/// AddBase/AddBaseTok semantics field-for-field.
inline void applyResourceRelocs(uint8_t *instrBytes, const RelocEntry *relocs,
                                size_t n, const PhysBases &base) {
    for (size_t k = 0; k < n; ++k) {
        const RelocEntry &r = relocs[k];
        uint32_t b = 0;
        switch (static_cast<RelocPool>(r.pool)) {
        case RelocPool::Xn:  b = base.xn;  break;
        case RelocPool::Gsa: b = base.gsa; break;
        case RelocPool::Cke: b = base.cke; break;
        case RelocPool::Ms:  b = base.ms;  break;
        default: continue;  // Channel / NotifyCke -> Physical, not handled here
        }
        auto *f = reinterpret_cast<uint16_t *>(
            instrBytes + static_cast<size_t>(r.instrIdx) * 32 + r.byteOff);
        switch (static_cast<RelocKind>(r.kind)) {
        case RelocKind::AddBase:
            *f = static_cast<uint16_t>(*f + b);
            break;
        case RelocKind::AddBaseTok:
            if (*f) *f = static_cast<uint16_t>(*f + b);
            break;
        case RelocKind::Physical:
            // launch-time channel/notify lookup — not a pool base add.
            break;
        }
    }
}

/// Launch-time physical lookups for channel/notify relocation (RFC 0004
/// Step 2b). Unlike resource pools (a compile-time-known base add), channel ids
/// and notify CKE ids are only resolved at launch — the adapter dlsym's hcomm's
/// CcuUrmaChannel methods. Each callback maps a logical field value to its
/// physical value; on out-of-range / failure a callback must return its input
/// unchanged (no-op), matching the hand-written relocateChannelNotify.
///
/// Plain function pointers + ctx (not std::function) keep this header zero-
/// dependency and match the adapter's dlsym style.
struct PhysLookups {
    uint16_t (*channel)(void *ctx, uint16_t argIdx1);     // 0 → return 0 (event mode)
    uint16_t (*notifyRmtCke)(void *ctx, uint16_t logIdx); // getRmtCke
    uint16_t (*notifyLocCke)(void *ctx, uint16_t logIdx); // getLocCke
    void *ctx;
};

/// Apply one kernel's channel/notify (Physical) relocations to its microcode.
///
/// Only RelocKind::Physical entries on the Channel / NotifyCkeRmt / NotifyCkeLoc
/// pools are handled; resource-pool entries are skipped (applyResourceRelocs'
/// job). Each field at (instrIdx, byteOff) is replaced via the matching
/// callback. This mirrors the adapter's relocateChannelNotify field-for-field;
/// the writer emits these entries from buildKernelRelocs.
inline void applyChannelNotifyRelocs(uint8_t *instrBytes, const RelocEntry *relocs,
                                     size_t n, const PhysLookups &lk) {
    for (size_t k = 0; k < n; ++k) {
        const RelocEntry &r = relocs[k];
        if (static_cast<RelocKind>(r.kind) != RelocKind::Physical) continue;
        auto *f = reinterpret_cast<uint16_t *>(
            instrBytes + static_cast<size_t>(r.instrIdx) * 32 + r.byteOff);
        switch (static_cast<RelocPool>(r.pool)) {
        case RelocPool::Channel:      *f = lk.channel(lk.ctx, *f);      break;
        case RelocPool::NotifyCkeRmt: *f = lk.notifyRmtCke(lk.ctx, *f); break;
        case RelocPool::NotifyCkeLoc: *f = lk.notifyLocCke(lk.ctx, *f); break;
        default: break;  // Xn/Gsa/Cke/Ms -> applyResourceRelocs
        }
    }
}

} // namespace ccu::ccuobj

#endif // CCU_WRITER_RELOC_APPLY_H
