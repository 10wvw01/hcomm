/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * Licensed under CANN Open Software License v2.0. See LICENSE for details.
 */

/**
 * @file ccuobj_loader.h
 * @brief Internal header for .ccuobj parsing and in-memory representation.
 */

#ifndef HCOMM_CCU_AOT_LOADER_CCUOBJ_LOADER_H
#define HCOMM_CCU_AOT_LOADER_CCUOBJ_LOADER_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>

namespace hcomm {
namespace ccu {

// .ccuobj on-disk format constants (must match ccu_translator's CcuobjFormat.h
// and hcomm RFC 0001 § 2).
namespace ccuobj {

inline constexpr char kMagic[8] = {'C', 'C', 'U', 'O', 'B', 'J', '\0', '\0'};
inline constexpr uint32_t kVersion = 1u;
inline constexpr uint32_t kAbiRev = 3u;
inline constexpr size_t kCcuInstrSize = 32u;

enum class SectionType : uint32_t {
    SymbolTable      = 0x01,
    KernelTable      = 0x02,
    Microcode        = 0x03,
    ArgSignature     = 0x04,
    ResourceManifest = 0x05,
    StringTable      = 0x06,
    DebugInfo        = 0x07,
    Relocation       = 0x08,   // RFC 0004: writer-emitted relocation table
};

#pragma pack(push, 1)

struct FileHeader {
    char     magic[8];
    uint32_t version;
    uint32_t abiRev;
    uint64_t flags;
    uint64_t headerChecksum;
    uint64_t moduleNameOff;
    uint64_t moduleNameLen;
    uint64_t sectionTableOff;
    uint32_t sectionTableCnt;
    uint32_t reserved;
};
static_assert(sizeof(FileHeader) == 64, "FileHeader must be 64 bytes");

struct SectionTableEntry {
    uint32_t type;
    uint32_t flags;
    uint64_t off;
    uint64_t size;
};
static_assert(sizeof(SectionTableEntry) == 24, "SectionTableEntry layout");

struct SymbolEntry {
    uint64_t nameOff;
    uint64_t nameLen;
    uint32_t kernelIdx;
    uint32_t reserved;
};
static_assert(sizeof(SymbolEntry) == 24, "SymbolEntry layout");

struct KernelEntry {
    uint64_t microcodeOff;
    uint64_t microcodeLen;
    uint64_t argSignatureOff;
    uint64_t argSignatureLen;
    uint64_t resourceManifestOff;
    uint64_t resourceManifestLen;
    uint32_t channelArgCount;
    uint32_t taskArgCount;
    uint32_t missionStartInstrId;
    uint32_t missionInstrCount;
};
static_assert(sizeof(KernelEntry) == 64, "KernelEntry layout");

struct ResourceManifestEntry {
    uint32_t varCount;
    uint32_t eventCount;
    uint32_t localAddrCount;
    uint32_t remoteAddrCount;
    uint64_t reserved;
};
static_assert(sizeof(ResourceManifestEntry) == 24, "ResourceManifestEntry layout");

// -- RELOCATION section (RFC 0004) -------------------------------------------
// Vendored byte-for-byte from ccu_translator's include/ccu/Writer/
// CcuRelocFormat.h. The writer — which knows exactly which byte of which
// instruction holds which pool's logical id — emits this table; the loader
// replays it mechanically (read byteOff, look up physical value for pool, apply
// kind) with zero per-opcode knowledge. Keep these structs/enums identical to
// the compiler repo or relocation silently corrupts microcode.
//
// Section body layout:
//   RelocSectionHeader
//   RelocKernelHeader[kernelCount]   // KernelTable order; indexes into entries
//   RelocEntry[totalEntryCount]      // all kernels' entries concatenated

struct RelocSectionHeader {
    uint32_t kernelCount;      // == KernelTable entry count
    uint32_t entrySize;        // == sizeof(RelocEntry); forward-compat self-check
    uint64_t totalEntryCount;  // total RelocEntry count across all kernels
};
static_assert(sizeof(RelocSectionHeader) == 16, "RelocSectionHeader layout");

struct RelocKernelHeader {
    uint64_t entryOff;   // starting RelocEntry index (not a byte offset)
    uint64_t entryCount; // number of entries for this kernel
};
static_assert(sizeof(RelocKernelHeader) == 16, "RelocKernelHeader layout");

struct RelocEntry {
    uint32_t instrIdx;   // which CcuInstr (kernel-local, 0-based)
    uint16_t byteOff;    // field's byte offset within the 32B CcuInstr
    uint8_t  pool;       // RelocPool
    uint8_t  kind;       // RelocKind
};
static_assert(sizeof(RelocEntry) == 8, "RelocEntry packed to 8 bytes");

#pragma pack(pop)

// Which physical base/table a relocated field belongs to (RFC 0004 Step 2b
// split NotifyCke into rmt/loc — they use different physical CKE tables).
enum class RelocPool : uint8_t {
    Xn           = 0,   // += physical xn pool base
    Gsa          = 1,   // += physical gsa pool base
    Cke          = 2,   // += physical cke pool base
    Ms           = 3,   // += physical ms pool base
    Channel      = 4,   // physChannelId[*field - 1] (1-based; 0 = event mode)
    NotifyCkeRmt = 5,   // getRmtCke(*field) — notify-mode SyncCKE.rmtCKEId
    NotifyCkeLoc = 6,   // getLocCke(*field) — notify-mode SyncCKE.locCKEId
};

// How to apply the relocation to the (uint16_t) field at byteOff.
enum class RelocKind : uint8_t {
    AddBase    = 0,  // *field += physBase[pool]            (unconditional)
    AddBaseTok = 1,  // if (*field) *field += physBase[pool] (token sentinel 0)
    Physical   = 2,  // *field = physTable[pool][*field]    (channel/notify)
};

} // namespace ccuobj

// In-memory representation of a loaded .ccuobj module.
struct LoadedKernel {
    std::string name;
    const uint8_t *microcodePtr;  // points into the blob
    uint32_t instrCount;
    uint32_t channelArgCount;
    uint32_t taskArgCount;
    uint32_t missionStartInstrId;
    uint32_t missionInstrCount;
    // Resource manifest
    uint32_t varCount;
    uint32_t eventCount;
    uint32_t localAddrCount;
    uint32_t remoteAddrCount;
    // RFC 0004: this kernel's relocation table slice (empty for pre-0x08
    // .ccuobj files). The loader replays these at launch to turn logical
    // resource/channel ids into physical ones.
    std::vector<ccuobj::RelocEntry> relocs;
    // v0.2 testing aid: microcode patched by the most recent Launch (channel
    // relocation applied). Exposed via HcclCcuKernelGetPatchedMicrocode until
    // hardware submit lands. Empty until the first Launch.
    std::vector<uint8_t> patchedMicrocode;
};

struct LoadedModule {
    std::vector<uint8_t> blob;  // owns the .ccuobj data
    std::string moduleName;
    std::vector<LoadedKernel> kernels;
    std::unordered_map<std::string, size_t> kernelIndex;  // name → index
};

// Parse a .ccuobj blob. Returns nullptr on failure (logs reason).
LoadedModule *ParseCcuobj(const void *data, size_t size);

} // namespace ccu
} // namespace hcomm

#endif // HCOMM_CCU_AOT_LOADER_CCUOBJ_LOADER_H
