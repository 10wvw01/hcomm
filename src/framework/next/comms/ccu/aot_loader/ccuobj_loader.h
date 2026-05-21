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
inline constexpr uint32_t kAbiRev = 2u;
inline constexpr size_t kCcuInstrSize = 32u;

enum class SectionType : uint32_t {
    SymbolTable      = 0x01,
    KernelTable      = 0x02,
    Microcode        = 0x03,
    ArgSignature     = 0x04,
    ResourceManifest = 0x05,
    StringTable      = 0x06,
    DebugInfo        = 0x07,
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

#pragma pack(pop)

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
