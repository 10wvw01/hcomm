//===- CcuobjReader.h ---------------------------------------------*- C++ -*-===//
//
// Copyright (c) 2026 Huawei Technologies Co., Ltd.
// Licensed under CANN Open Software License v2.0. See LICENSE for details.
//
//===----------------------------------------------------------------------===//
//
// Authoritative, hcomm-free `.ccuobj` reader (RFC 0004 / AGENTS.md "解析层归位").
//
// The `.ccuobj` format is defined by this repo (writer + RFC 0004); its parsing
// must not be reimplemented per-consumer. This header is the single source of
// truth for turning a `.ccuobj` blob into section/kernel/manifest/relocation
// views. Both consumers use it verbatim:
//   - this repo's runtime adapter (lib/Runtime/ccu_aot_adapter.cpp)
//   - hcomm's official loader (vendored alongside CcuRelocFormat.h/RelocApply.h)
//
// It is deliberately hcomm-free: raw fixed-width byte reads + the reloc structs
// from CcuRelocFormat.h, zero CcuInstr / hcomm dependency. Relocation entries
// are returned as zero-copy pointers into the caller's blob (the blob must
// outlive the ParsedModule). On-disk layout mirrors the writer's CcuobjFormat.h
// and hcomm RFC 0001 § 2; offsets are bounds-checked (malformed → parse fails
// or the optional section is dropped, never an out-of-bounds read).
//
//===----------------------------------------------------------------------===//

#ifndef CCU_LOADER_CCUOBJ_READER_H
#define CCU_LOADER_CCUOBJ_READER_H

#include "ccu/Writer/CcuRelocFormat.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace ccu::ccuobj {

/// One kernel's parsed views. Pointers reference the caller-owned blob.
struct ParsedKernel {
    const char    *name      = nullptr;  // into StringTable (not NUL-terminated)
    uint32_t       nameLen   = 0;
    const uint8_t *microcode = nullptr;  // CcuInstr[] (instrCount * 32 bytes)
    uint32_t       instrCount = 0;
    uint32_t       channelArgCount = 0;
    uint32_t       taskArgCount = 0;
    uint32_t       missionStartInstrId = 0;
    uint32_t       missionInstrCount = 0;
    // ResourceManifest (ccu-allocate-resources per-class 0-based counts).
    uint32_t       varCount = 0;
    uint32_t       eventCount = 0;
    uint32_t       localAddrCount = 0;
    uint32_t       remoteAddrCount = 0;
    // RFC 0004 RELOCATION slice for this kernel (zero-copy into blob). Empty
    // when the .ccuobj predates the section or it is malformed.
    const RelocEntry *relocs = nullptr;
    size_t            relocCount = 0;
};

/// A parsed `.ccuobj` module: header facts + every kernel's views.
struct ParsedModule {
    uint32_t version = 0;
    uint32_t abiRev  = 0;
    const char *moduleName = nullptr;
    uint32_t    moduleNameLen = 0;
    std::vector<ParsedKernel> kernels;
};

namespace detail {

// On-disk constants (mirror CcuobjFormat.h / RFC 0001 § 2). Section bodies are
// located by the section table; field offsets within each struct are fixed.
enum : uint32_t {
    kSecSymbolTable      = 0x01,
    kSecKernelTable      = 0x02,
    kSecMicrocode        = 0x03,
    kSecResourceManifest = 0x05,
    kSecStringTable      = 0x06,
    kSecRelocation       = 0x08,
};
constexpr size_t kCcuInstrSize = 32u;
constexpr size_t kSectionEntrySize = 24u;  // type@0 flags@4 off@8 size@16
constexpr size_t kKernelEntrySize  = 64u;
constexpr size_t kSymbolEntrySize  = 24u;  // nameOff@0 nameLen@8 kernelIdx@16

// Bounds: is [off, off+len) within [0, blobSize)? (overflow-safe)
inline bool inBounds(uint64_t off, uint64_t len, size_t blobSize) {
    return off <= blobSize && len <= static_cast<uint64_t>(blobSize) - off;
}

template <typename T>
inline T rd(const uint8_t *p) {  // unaligned little-endian read
    T v;
    std::memcpy(&v, p, sizeof(T));
    return v;
}

} // namespace detail

/// Parse a `.ccuobj` blob into `out`. Returns false on malformed/foreign input
/// (bad magic, truncated, required section missing/out-of-bounds). The optional
/// RELOCATION section is dropped (kernels keep empty reloc slices) rather than
/// failing the parse. `out.kernels[i].*` pointers reference `data`, which must
/// outlive `out`. Header-only + inline so consumers (incl. hcomm vendored) need
/// no extra translation unit. abiRev is reported, NOT enforced — callers decide
/// the policy (the adapter and hcomm loader gate on it separately).
inline bool parseCcuobj(const void *data, size_t size, ParsedModule &out) {
    using namespace detail;
    if (!data || size < 64) return false;
    const auto *base = static_cast<const uint8_t *>(data);
    if (std::memcmp(base, "CCUOBJ\0\0", 8) != 0) return false;

    out.version = rd<uint32_t>(base + 8);
    out.abiRev  = rd<uint32_t>(base + 12);
    const uint64_t modNameOff = rd<uint64_t>(base + 32);
    const uint64_t modNameLen = rd<uint64_t>(base + 40);
    const uint64_t secOff = rd<uint64_t>(base + 48);
    const uint32_t secCnt = rd<uint32_t>(base + 56);

    if (!inBounds(secOff, static_cast<uint64_t>(secCnt) * kSectionEntrySize, size))
        return false;

    // Collect section bodies (off + size), keyed by type.
    uint64_t ktOff = 0, ktSz = 0, mcOff = 0, mcSz = 0, rmOff = 0, rmSz = 0;
    uint64_t strOff = 0, strSz = 0, symOff = 0, symSz = 0, relOff = 0, relSz = 0;
    bool haveKT = false, haveMC = false, haveRM = false, haveStr = false,
         haveSym = false, haveRel = false;
    for (uint32_t i = 0; i < secCnt; ++i) {
        const uint8_t *s = base + secOff + i * kSectionEntrySize;
        const uint32_t type = rd<uint32_t>(s);
        const uint64_t off  = rd<uint64_t>(s + 8);
        const uint64_t sz   = rd<uint64_t>(s + 16);
        switch (type) {
        case kSecSymbolTable:      symOff = off; symSz = sz; haveSym = true; break;
        case kSecKernelTable:      ktOff = off;  ktSz = sz;  haveKT = true;  break;
        case kSecMicrocode:        mcOff = off;  mcSz = sz;  haveMC = true;  break;
        case kSecResourceManifest: rmOff = off;  rmSz = sz;  haveRM = true;  break;
        case kSecStringTable:      strOff = off; strSz = sz; haveStr = true; break;
        case kSecRelocation:       relOff = off; relSz = sz; haveRel = true; break;
        default: break;  // tolerate unknown sections (0x40-0xFF vendor range)
        }
    }
    if (!haveKT || !haveMC) return false;
    if (!inBounds(ktOff, ktSz, size) || !inBounds(mcOff, mcSz, size)) return false;
    if (haveRM && !inBounds(rmOff, rmSz, size)) return false;
    if (haveStr && !inBounds(strOff, strSz, size)) return false;
    if (haveSym && !inBounds(symOff, symSz, size)) return false;
    if (haveRel && !inBounds(relOff, relSz, size)) { haveRel = false; }

    // Module name (StringTable-relative).
    if (haveStr && inBounds(strOff + modNameOff, modNameLen, size)) {
        out.moduleName = reinterpret_cast<const char *>(base + strOff + modNameOff);
        out.moduleNameLen = static_cast<uint32_t>(modNameLen);
    }

    const size_t kernCount = static_cast<size_t>(ktSz / kKernelEntrySize);
    out.kernels.clear();
    out.kernels.resize(kernCount);

    // Pre-decode the relocation section header once (shared across kernels).
    bool relUsable = false;
    uint32_t relKernelCount = 0;
    const uint8_t *relEntries = nullptr;  // base of RelocEntry[] array
    if (haveRel && relSz >= sizeof(RelocSectionHeader)) {
        const uint8_t *rs = base + relOff;
        relKernelCount = rd<uint32_t>(rs + 0);
        const uint32_t entrySize = rd<uint32_t>(rs + 4);
        const uint64_t hdrsEnd = sizeof(RelocSectionHeader) +
            static_cast<uint64_t>(relKernelCount) * sizeof(RelocKernelHeader);
        if (entrySize == sizeof(RelocEntry) && hdrsEnd <= relSz) {
            relEntries = rs + hdrsEnd;
            relUsable = true;
        }
    }

    for (size_t i = 0; i < kernCount; ++i) {
        const uint8_t *ke = base + ktOff + i * kKernelEntrySize;
        ParsedKernel &k = out.kernels[i];
        // KernelEntry: microcodeOff@0 (Microcode-section-relative), microcodeLen@8,
        // resourceManifestOff@32, channelArgCount@48, taskArgCount@52,
        // missionStartInstrId@56, missionInstrCount@60.
        const uint64_t mcRel = rd<uint64_t>(ke + 0);
        const uint64_t mcLen = rd<uint64_t>(ke + 8);
        const uint64_t rmRel = rd<uint64_t>(ke + 32);
        if (inBounds(mcOff + mcRel, mcLen, size)) {
            k.microcode = base + mcOff + mcRel;
            k.instrCount = static_cast<uint32_t>(mcLen / kCcuInstrSize);
        }
        k.channelArgCount = rd<uint32_t>(ke + 48);
        k.taskArgCount    = rd<uint32_t>(ke + 52);
        k.missionStartInstrId = rd<uint32_t>(ke + 56);
        k.missionInstrCount   = rd<uint32_t>(ke + 60);

        if (haveRM && inBounds(rmOff + rmRel, 16, size)) {
            const uint8_t *rm = base + rmOff + rmRel;
            k.varCount        = rd<uint32_t>(rm + 0);
            k.eventCount      = rd<uint32_t>(rm + 4);
            k.localAddrCount  = rd<uint32_t>(rm + 8);
            k.remoteAddrCount = rd<uint32_t>(rm + 12);
        }

        // RELOCATION slice for kernel i: RelocKernelHeader[i] → entry range.
        if (relUsable && i < relKernelCount) {
            const uint8_t *rkh = base + relOff + sizeof(RelocSectionHeader) +
                                 i * sizeof(RelocKernelHeader);
            const uint64_t entryOff   = rd<uint64_t>(rkh + 0);
            const uint64_t entryCount = rd<uint64_t>(rkh + 8);
            const uint64_t sliceByteOff =
                (relEntries - base) + entryOff * sizeof(RelocEntry);
            const uint64_t sliceBytes = entryCount * sizeof(RelocEntry);
            if (inBounds(sliceByteOff, sliceBytes, size)) {
                k.relocs = reinterpret_cast<const RelocEntry *>(base + sliceByteOff);
                k.relocCount = static_cast<size_t>(entryCount);
            }
        }
    }

    // Kernel names from SymbolTable (SymbolEntry: nameOff@0 nameLen@8 kernelIdx@16).
    if (haveSym && haveStr) {
        const size_t symCount = static_cast<size_t>(symSz / kSymbolEntrySize);
        for (size_t i = 0; i < symCount; ++i) {
            const uint8_t *se = base + symOff + i * kSymbolEntrySize;
            const uint64_t nameOff = rd<uint64_t>(se + 0);
            const uint64_t nameLen = rd<uint64_t>(se + 8);
            const uint32_t kIdx    = rd<uint32_t>(se + 16);
            if (kIdx < kernCount && inBounds(strOff + nameOff, nameLen, size)) {
                out.kernels[kIdx].name =
                    reinterpret_cast<const char *>(base + strOff + nameOff);
                out.kernels[kIdx].nameLen = static_cast<uint32_t>(nameLen);
            }
        }
    }
    return true;
}

} // namespace ccu::ccuobj

#endif // CCU_LOADER_CCUOBJ_READER_H
