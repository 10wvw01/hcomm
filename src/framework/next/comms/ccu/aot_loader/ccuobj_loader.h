/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * Licensed under CANN Open Software License v2.0. See LICENSE for details.
 */

/**
 * @file ccuobj_loader.h
 * @brief In-memory representation of a loaded .ccuobj module.
 *
 * Parsing of the `.ccuobj` byte format is NOT done here — it is delegated to the
 * authoritative, hcomm-free reader vendored from ccu_translator
 * (vendored/ccu/Loader/CcuobjReader.h). The `.ccuobj` format is defined by that
 * repo; per its AGENTS.md ("解析层归位") the parser/relocation layer lives there
 * and is vendored here, not reimplemented. See vendored/VENDORED.md.
 */

#ifndef HCOMM_CCU_AOT_LOADER_CCUOBJ_LOADER_H
#define HCOMM_CCU_AOT_LOADER_CCUOBJ_LOADER_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>

#include "ccu/Loader/CcuobjReader.h"   // vendored from ccu_translator

namespace hcomm {
namespace ccu {

// The .ccuobj abiRev this loader supports (strict equality at load). Tracks
// ccu_translator's kAbiRev; bumped in the same cross-repo window. The on-disk
// format structs / section types / relocation layout all live in the vendored
// reader (ccu::ccuobj::*), so they are no longer redeclared here.
namespace ccuobj {
inline constexpr uint32_t kAbiRev = 3u;
}

// Reuse the vendored reader's relocation types directly (single source of truth).
using RelocEntry = ::ccu::ccuobj::RelocEntry;
using RelocPool  = ::ccu::ccuobj::RelocPool;
using RelocKind  = ::ccu::ccuobj::RelocKind;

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
    std::vector<RelocEntry> relocs;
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
