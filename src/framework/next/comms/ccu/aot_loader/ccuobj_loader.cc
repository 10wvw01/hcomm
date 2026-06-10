/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * Licensed under CANN Open Software License v2.0. See LICENSE for details.
 */

/**
 * @file ccuobj_loader.cc
 * @brief .ccuobj loader — delegates byte parsing to the vendored authoritative
 *        reader (ccu_translator), keeps hcomm's in-memory module + abiRev policy.
 */

#include "ccuobj_loader.h"

#include <cstdio>

namespace hcomm {
namespace ccu {

LoadedModule *ParseCcuobj(const void *data, size_t size)
{
    // Byte-level parsing + bounds checking live in the vendored reader (single
    // source of truth shared with ccu_translator's adapter). We add hcomm's
    // load policy on top: version + strict abiRev equality.
    ::ccu::ccuobj::ParsedModule pm;
    if (!::ccu::ccuobj::parseCcuobj(data, size, pm)) {
        fprintf(stderr, "[CCU AOT] parse failed (bad magic / truncated / missing section)\n");
        return nullptr;
    }
    if (pm.version != 1u) {
        fprintf(stderr, "[CCU AOT] unsupported version %u (expected 1)\n", pm.version);
        return nullptr;
    }
    if (pm.abiRev != ccuobj::kAbiRev) {
        fprintf(stderr, "[CCU AOT] abiRev mismatch: file=%u, runtime=%u\n",
                pm.abiRev, ccuobj::kAbiRev);
        return nullptr;
    }

    auto *mod = new LoadedModule();
    mod->blob.assign(static_cast<const uint8_t *>(data),
                     static_cast<const uint8_t *>(data) + size);
    // Re-parse against the owned blob so pointers reference mod->blob (the input
    // `data` may be freed by the caller). Same bytes -> same result.
    ::ccu::ccuobj::ParsedModule owned;
    if (!::ccu::ccuobj::parseCcuobj(mod->blob.data(), mod->blob.size(), owned)) {
        delete mod;  // should not happen (already parsed once)
        return nullptr;
    }
    if (owned.moduleName)
        mod->moduleName.assign(owned.moduleName, owned.moduleNameLen);

    mod->kernels.resize(owned.kernels.size());
    for (size_t i = 0; i < owned.kernels.size(); ++i) {
        const auto &pk = owned.kernels[i];
        auto &lk = mod->kernels[i];
        lk.name.assign(pk.name ? pk.name : "", pk.name ? pk.nameLen : 0);
        lk.microcodePtr = pk.microcode;
        lk.instrCount = pk.instrCount;
        lk.channelArgCount = pk.channelArgCount;
        lk.taskArgCount = pk.taskArgCount;
        lk.missionStartInstrId = pk.missionStartInstrId;
        lk.missionInstrCount = pk.missionInstrCount;
        lk.varCount = pk.varCount;
        lk.eventCount = pk.eventCount;
        lk.localAddrCount = pk.localAddrCount;
        lk.remoteAddrCount = pk.remoteAddrCount;
        lk.relocs.assign(pk.relocs, pk.relocs + pk.relocCount);
        if (!lk.name.empty())
            mod->kernelIndex[lk.name] = i;
    }
    return mod;
}

} // namespace ccu
} // namespace hcomm
