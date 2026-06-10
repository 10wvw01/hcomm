/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * Licensed under CANN Open Software License v2.0. See LICENSE for details.
 */

/**
 * @file ccuobj_loader.cc
 * @brief .ccuobj parser implementation (RFC 0001 § 2).
 */

#include "ccuobj_loader.h"

#include <cstring>
#include <cstdio>

namespace hcomm {
namespace ccu {

using namespace ccuobj;

// Helper: safe read from blob with bounds checking.
static bool boundsCheck(size_t off, size_t len, size_t blobSize)
{
    return (off <= blobSize) && (len <= blobSize - off);
}

LoadedModule *ParseCcuobj(const void *data, size_t size)
{
    if (!data || size < sizeof(FileHeader)) {
        fprintf(stderr, "[CCU AOT] blob too small (%zu bytes, need >= 64)\n", size);
        return nullptr;
    }

    const auto *blob = static_cast<const uint8_t *>(data);
    FileHeader hdr;
    std::memcpy(&hdr, blob, sizeof(hdr));

    // Validate magic.
    if (std::memcmp(hdr.magic, kMagic, 8) != 0) {
        fprintf(stderr, "[CCU AOT] invalid magic\n");
        return nullptr;
    }

    // Validate version.
    if (hdr.version != kVersion) {
        fprintf(stderr, "[CCU AOT] unsupported version %u (expected %u)\n",
                hdr.version, kVersion);
        return nullptr;
    }

    // Validate abiRev (strict equality).
    if (hdr.abiRev != kAbiRev) {
        fprintf(stderr, "[CCU AOT] abiRev mismatch: file=%u, runtime=%u\n",
                hdr.abiRev, kAbiRev);
        return nullptr;
    }

    // Parse section table.
    const size_t stOff = hdr.sectionTableOff;
    const uint32_t stCnt = hdr.sectionTableCnt;
    const size_t stSize = stCnt * sizeof(SectionTableEntry);
    if (!boundsCheck(stOff, stSize, size)) {
        fprintf(stderr, "[CCU AOT] section table out of bounds\n");
        return nullptr;
    }

    std::vector<SectionTableEntry> sections(stCnt);
    std::memcpy(sections.data(), blob + stOff, stSize);

    // Find required sections.
    const SectionTableEntry *symSec = nullptr;
    const SectionTableEntry *kernSec = nullptr;
    const SectionTableEntry *microSec = nullptr;
    const SectionTableEntry *resSec = nullptr;
    const SectionTableEntry *strSec = nullptr;
    const SectionTableEntry *relSec = nullptr;  // RFC 0004: optional

    for (auto &s : sections) {
        switch (static_cast<SectionType>(s.type)) {
        case SectionType::SymbolTable:      symSec = &s; break;
        case SectionType::KernelTable:      kernSec = &s; break;
        case SectionType::Microcode:        microSec = &s; break;
        case SectionType::ResourceManifest: resSec = &s; break;
        case SectionType::StringTable:      strSec = &s; break;
        case SectionType::Relocation:       relSec = &s; break;  // RFC 0004
        default: break; // tolerate unknown sections
        }
    }

    if (!symSec || !kernSec || !microSec || !resSec || !strSec) {
        fprintf(stderr, "[CCU AOT] missing required section(s)\n");
        return nullptr;
    }

    // Validate section bounds.
    if (!boundsCheck(symSec->off, symSec->size, size) ||
        !boundsCheck(kernSec->off, kernSec->size, size) ||
        !boundsCheck(microSec->off, microSec->size, size) ||
        !boundsCheck(resSec->off, resSec->size, size) ||
        !boundsCheck(strSec->off, strSec->size, size)) {
        fprintf(stderr, "[CCU AOT] section body out of bounds\n");
        return nullptr;
    }
    // RFC 0004: RELOCATION is optional; validate bounds only if present. A
    // malformed reloc section disables table-driven relocation (relSec dropped)
    // rather than failing the whole load — pre-0x08 fixtures have no section at
    // all and must still load.
    if (relSec && !boundsCheck(relSec->off, relSec->size, size)) {
        fprintf(stderr, "[CCU AOT] RELOCATION section out of bounds -> ignoring\n");
        relSec = nullptr;
    }

    // Create module.
    auto *mod = new LoadedModule();
    mod->blob.assign(blob, blob + size);

    // Re-base pointers into owned blob.
    const uint8_t *b = mod->blob.data();

    // Parse module name from string table.
    if (boundsCheck(strSec->off + hdr.moduleNameOff, hdr.moduleNameLen, size)) {
        mod->moduleName.assign(
            reinterpret_cast<const char *>(b + strSec->off + hdr.moduleNameOff),
            hdr.moduleNameLen);
    }

    // Parse kernel table.
    const size_t kernCount = kernSec->size / sizeof(KernelEntry);
    std::vector<KernelEntry> kernEntries(kernCount);
    std::memcpy(kernEntries.data(), b + kernSec->off, kernCount * sizeof(KernelEntry));

    // Parse symbol table to get kernel names.
    const size_t symCount = symSec->size / sizeof(SymbolEntry);
    std::vector<SymbolEntry> symEntries(symCount);
    std::memcpy(symEntries.data(), b + symSec->off, symCount * sizeof(SymbolEntry));

    // Build kernel list.
    mod->kernels.resize(kernCount);
    for (size_t i = 0; i < kernCount; ++i) {
        auto &ke = kernEntries[i];
        auto &lk = mod->kernels[i];

        // Microcode pointer.
        lk.microcodePtr = b + microSec->off + ke.microcodeOff;
        lk.instrCount = static_cast<uint32_t>(ke.microcodeLen / kCcuInstrSize);
        lk.channelArgCount = ke.channelArgCount;
        lk.taskArgCount = ke.taskArgCount;
        lk.missionStartInstrId = ke.missionStartInstrId;
        lk.missionInstrCount = ke.missionInstrCount;

        // Resource manifest.
        if (boundsCheck(resSec->off + ke.resourceManifestOff,
                        sizeof(ResourceManifestEntry), size)) {
            ResourceManifestEntry rm;
            std::memcpy(&rm, b + resSec->off + ke.resourceManifestOff, sizeof(rm));
            lk.varCount = rm.varCount;
            lk.eventCount = rm.eventCount;
            lk.localAddrCount = rm.localAddrCount;
            lk.remoteAddrCount = rm.remoteAddrCount;
        }

        // RFC 0004: decode this kernel's RELOCATION slice. Section body =
        // RelocSectionHeader, RelocKernelHeader[kernelCount], RelocEntry[total].
        // RelocKernelHeader[i] gives kernel i's entry slice (entryOff/entryCount
        // are RelocEntry indices, not bytes). Mirrors ccu_translator's adapter
        // ParseCcuobj. Any inconsistency leaves lk.relocs empty (no relocation).
        if (relSec && relSec->size >= sizeof(RelocSectionHeader)) {
            const uint8_t *rs = b + relSec->off;
            RelocSectionHeader rsh;
            std::memcpy(&rsh, rs, sizeof(rsh));
            const size_t hdrsEnd = sizeof(RelocSectionHeader) +
                                   static_cast<size_t>(rsh.kernelCount) * sizeof(RelocKernelHeader);
            if (rsh.entrySize == sizeof(RelocEntry) && i < rsh.kernelCount &&
                hdrsEnd <= relSec->size) {
                RelocKernelHeader rkh;
                std::memcpy(&rkh, rs + sizeof(RelocSectionHeader) + i * sizeof(RelocKernelHeader),
                            sizeof(rkh));
                const size_t entriesBase = relSec->off + hdrsEnd;
                const size_t sliceBytes = static_cast<size_t>(rkh.entryCount) * sizeof(RelocEntry);
                const size_t sliceOff = entriesBase +
                                        static_cast<size_t>(rkh.entryOff) * sizeof(RelocEntry);
                if (boundsCheck(sliceOff, sliceBytes, size)) {
                    lk.relocs.resize(rkh.entryCount);
                    std::memcpy(lk.relocs.data(), b + sliceOff, sliceBytes);
                }
            } else if (rsh.entrySize != sizeof(RelocEntry)) {
                fprintf(stderr, "[CCU AOT] RELOCATION entrySize=%u (expected %zu) "
                        "-> ignoring relocation table\n",
                        rsh.entrySize, sizeof(RelocEntry));
            }
        }
    }

    // Map symbol names to kernels.
    for (size_t i = 0; i < symCount; ++i) {
        auto &se = symEntries[i];
        if (se.kernelIdx < kernCount &&
            boundsCheck(strSec->off + se.nameOff, se.nameLen, size)) {
            std::string name(
                reinterpret_cast<const char *>(b + strSec->off + se.nameOff),
                se.nameLen);
            mod->kernels[se.kernelIdx].name = name;
            mod->kernelIndex[name] = se.kernelIdx;
        }
    }

    return mod;
}

} // namespace ccu
} // namespace hcomm
