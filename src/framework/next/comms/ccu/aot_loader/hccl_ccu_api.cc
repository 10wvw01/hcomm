/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * Licensed under CANN Open Software License v2.0. See LICENSE for details.
 */

/**
 * @file hccl_ccu_api.cc
 * @brief Implementation of the public HcclCcuModule* / HcclCcuKernel* C API.
 */

#include "hccl/hccl_ccu.h"
#include "ccuobj_loader.h"
#include "ccu/Writer/RelocApply.h"   // vendored: shared table-driven applier

#include <cstring>
#include <mutex>
#include <unordered_map>

using namespace hcomm::ccu;

// Global module registry (thread-safe via mutex).
static std::mutex g_moduleMutex;
static uint64_t g_nextModuleId = 1;
static std::unordered_map<uint64_t, LoadedModule *> g_modules;

// Kernel handle encoding: upper 32 bits = module ID, lower 32 bits = kernel index.
static uint64_t makeKernelHandle(uint64_t moduleId, uint32_t kernelIdx)
{
    return (moduleId << 32) | static_cast<uint64_t>(kernelIdx);
}

static bool decodeKernelHandle(uint64_t handle, uint64_t &moduleId, uint32_t &kernelIdx)
{
    moduleId = handle >> 32;
    kernelIdx = static_cast<uint32_t>(handle & 0xFFFFFFFF);
    return moduleId != 0;
}

extern "C" {

HcclResult HcclCcuModuleLoad(const void *blob, size_t size,
                             HcclCcuModule *module)
{
    if (!blob || !module) return HCCL_E_PARA;
    if (size < 64) return HCCL_E_PARA;

    LoadedModule *mod = ParseCcuobj(blob, size);
    if (!mod) return HCCL_E_NOT_SUPPORT;

    std::lock_guard<std::mutex> lock(g_moduleMutex);
    uint64_t id = g_nextModuleId++;
    g_modules[id] = mod;
    *module = id;
    return HCCL_SUCCESS;
}

HcclResult HcclCcuModuleUnload(HcclCcuModule module)
{
    std::lock_guard<std::mutex> lock(g_moduleMutex);
    auto it = g_modules.find(module);
    if (it == g_modules.end()) return HCCL_E_PARA;
    delete it->second;
    g_modules.erase(it);
    return HCCL_SUCCESS;
}

HcclResult HcclCcuKernelGet(HcclCcuModule module, const char *kernelName,
                            HcclCcuKernel *kernel)
{
    if (!kernelName || !kernel) return HCCL_E_PARA;

    std::lock_guard<std::mutex> lock(g_moduleMutex);
    auto it = g_modules.find(module);
    if (it == g_modules.end()) return HCCL_E_PARA;

    LoadedModule *mod = it->second;
    auto ki = mod->kernelIndex.find(kernelName);
    if (ki == mod->kernelIndex.end()) return HCCL_E_NOT_FOUND;

    *kernel = makeKernelHandle(module, static_cast<uint32_t>(ki->second));
    return HCCL_SUCCESS;
}

HcclResult HcclCcuKernelGetMicrocode(HcclCcuKernel kernel,
                                     const void **instrs,
                                     uint32_t *instrCount)
{
    if (!instrs || !instrCount) return HCCL_E_PARA;

    uint64_t moduleId;
    uint32_t kernelIdx;
    if (!decodeKernelHandle(kernel, moduleId, kernelIdx)) return HCCL_E_PARA;

    std::lock_guard<std::mutex> lock(g_moduleMutex);
    auto it = g_modules.find(moduleId);
    if (it == g_modules.end()) return HCCL_E_PARA;

    LoadedModule *mod = it->second;
    if (kernelIdx >= mod->kernels.size()) return HCCL_E_PARA;

    const LoadedKernel &lk = mod->kernels[kernelIdx];
    *instrs = lk.microcodePtr;
    *instrCount = lk.instrCount;
    return HCCL_SUCCESS;
}

HcclResult HcclCcuKernelGetResourceManifest(HcclCcuKernel kernel,
                                            uint32_t *varCount,
                                            uint32_t *eventCount,
                                            uint32_t *localAddrCount,
                                            uint32_t *remoteAddrCount)
{
    if (!varCount || !eventCount || !localAddrCount || !remoteAddrCount)
        return HCCL_E_PARA;

    uint64_t moduleId;
    uint32_t kernelIdx;
    if (!decodeKernelHandle(kernel, moduleId, kernelIdx)) return HCCL_E_PARA;

    std::lock_guard<std::mutex> lock(g_moduleMutex);
    auto it = g_modules.find(moduleId);
    if (it == g_modules.end()) return HCCL_E_PARA;

    LoadedModule *mod = it->second;
    if (kernelIdx >= mod->kernels.size()) return HCCL_E_PARA;

    const LoadedKernel &lk = mod->kernels[kernelIdx];
    *varCount = lk.varCount;
    *eventCount = lk.eventCount;
    *localAddrCount = lk.localAddrCount;
    *remoteAddrCount = lk.remoteAddrCount;
    return HCCL_SUCCESS;
}

HcclResult HcclCcuKernelLaunch(HcclCcuKernel kernel,
                               const uint64_t *channels,
                               uint32_t channelCount,
                               const uint64_t *taskArgs,
                               uint32_t taskArgCount)
{
    uint64_t moduleId;
    uint32_t kernelIdx;
    if (!decodeKernelHandle(kernel, moduleId, kernelIdx)) return HCCL_E_PARA;

    std::lock_guard<std::mutex> lock(g_moduleMutex);
    auto it = g_modules.find(moduleId);
    if (it == g_modules.end()) return HCCL_E_PARA;

    LoadedModule *mod = it->second;
    if (kernelIdx >= mod->kernels.size()) return HCCL_E_PARA;

    LoadedKernel &lk = mod->kernels[kernelIdx];

    // Validate argument counts against kernel signature.
    if (channelCount != lk.channelArgCount) {
        fprintf(stderr, "[CCU AOT] Launch: channelCount=%u != expected=%u\n",
                channelCount, lk.channelArgCount);
        return HCCL_E_PARA;
    }
    if (taskArgCount != lk.taskArgCount) {
        fprintf(stderr, "[CCU AOT] Launch: taskArgCount=%u != expected=%u\n",
                taskArgCount, lk.taskArgCount);
        return HCCL_E_PARA;
    }

    // RFC 0004: table-driven channel/notify relocation via the shared, vendored
    // applier (ccu/Writer/RelocApply.h — same code ccu_translator's adapter
    // uses). The .ccuobj RELOCATION table names each logical channel/notify
    // field; the applier replays them with zero opcode/offset knowledge (which
    // would silently drift if hand-maintained). We supply launch-time lookups:
    //   Channel:      logical 1-based index -> physical channel id (from channels[])
    //   NotifyCkeRmt/Loc: needs CcuUrmaChannel CKE lookup, not wired in this
    //                     v0.2 skeleton -> callbacks no-op + flag a warning.
    //   AddBase/AddBaseTok (resource pools): need physical pool bases from the
    //                     live resource repository, not in this skeleton's Launch
    //                     API -> applyChannelNotifyRelocs ignores them (Physical
    //                     only); applyResourceRelocs is the loader's future job.
    const size_t mcBytes = static_cast<size_t>(lk.instrCount) * 32;
    std::vector<uint8_t> patched(lk.microcodePtr, lk.microcodePtr + mcBytes);

    struct LookupCtx {
        const uint64_t *channels;
        uint32_t channelCount;
        bool notifyUnsupported;
    } lc{channels, channelCount, false};

    ::ccu::ccuobj::PhysLookups lk_cb;
    lk_cb.ctx = &lc;
    lk_cb.channel = [](void *ctx, uint16_t argIdx1) -> uint16_t {
        auto *c = static_cast<LookupCtx *>(ctx);
        // 1-based; 0 = event mode / no channel -> leave unchanged.
        if (argIdx1 > 0 && static_cast<uint32_t>(argIdx1 - 1) < c->channelCount)
            return static_cast<uint16_t>(c->channels[argIdx1 - 1]);
        return argIdx1;
    };
    lk_cb.notifyRmtCke = [](void *ctx, uint16_t v) -> uint16_t {
        static_cast<LookupCtx *>(ctx)->notifyUnsupported = true;
        return v;  // no-op until CcuUrmaChannel CKE lookup is wired
    };
    lk_cb.notifyLocCke = [](void *ctx, uint16_t v) -> uint16_t {
        static_cast<LookupCtx *>(ctx)->notifyUnsupported = true;
        return v;
    };
    ::ccu::ccuobj::applyChannelNotifyRelocs(patched.data(), lk.relocs.data(),
                                            lk.relocs.size(), lk_cb);
    if (lc.notifyUnsupported) {
        fprintf(stderr, "[CCU AOT] Launch: notify-CKE physical lookup not yet "
                "wired in this loader (needs CcuUrmaChannel) -- microcode left "
                "with logical notify indices\n");
    }

    // At this point, `patched` contains the hardware-ready microcode.
    // TODO: Submit to CCU hardware via device driver.
    // For now, cache the patched microcode so tests can verify relocation via
    // HcclCcuKernelGetPatchedMicrocode.
    (void)taskArgs; // taskArgs are loaded by LoadSqeArgsToXn in microcode
    lk.patchedMicrocode = std::move(patched);

    return HCCL_SUCCESS;
}

HcclResult HcclCcuKernelGetPatchedMicrocode(HcclCcuKernel kernel,
                                            const void **instrs,
                                            uint32_t *instrCount)
{
    if (!instrs || !instrCount) return HCCL_E_PARA;

    uint64_t moduleId;
    uint32_t kernelIdx;
    if (!decodeKernelHandle(kernel, moduleId, kernelIdx)) return HCCL_E_PARA;

    std::lock_guard<std::mutex> lock(g_moduleMutex);
    auto it = g_modules.find(moduleId);
    if (it == g_modules.end()) return HCCL_E_PARA;

    LoadedModule *mod = it->second;
    if (kernelIdx >= mod->kernels.size()) return HCCL_E_PARA;

    const LoadedKernel &lk = mod->kernels[kernelIdx];
    if (lk.patchedMicrocode.empty()) return HCCL_E_NOT_FOUND;  // Launch not called

    *instrs = lk.patchedMicrocode.data();
    *instrCount = static_cast<uint32_t>(lk.patchedMicrocode.size() / 32);
    return HCCL_SUCCESS;
}

} // extern "C"
