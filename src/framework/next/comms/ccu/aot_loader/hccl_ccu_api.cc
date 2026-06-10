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

    // RFC 0004: table-driven channel/notify relocation. The .ccuobj's
    // RELOCATION section tells us exactly which 16-bit field of which
    // instruction holds a logical channel/notify id and how to resolve it —
    // no hand-maintained opcode/offset knowledge (which silently drifts when
    // the compiler's field layout changes). We replay the Physical entries:
    //   Channel:      logical 1-based channel index -> physical channel id
    //   NotifyCkeRmt/Loc: notify CKE index -> physical CKE (needs CcuUrmaChannel,
    //                     not available in this v0.2 skeleton -> TODO + warn)
    //   AddBase/AddBaseTok (resource pools xn/gsa/cke/ms): need physical pool
    //                     bases from the live resource repository, not wired
    //                     into this skeleton's Launch API -> skipped here.
    const size_t mcBytes = static_cast<size_t>(lk.instrCount) * 32;
    std::vector<uint8_t> patched(lk.microcodePtr, lk.microcodePtr + mcBytes);

    bool notifyUnsupported = false;
    for (const auto &r : lk.relocs) {
        if (static_cast<ccuobj::RelocKind>(r.kind) != ccuobj::RelocKind::Physical)
            continue;  // resource-pool AddBase/AddBaseTok handled elsewhere
        if (r.instrIdx >= lk.instrCount) continue;
        uint8_t *field = patched.data() + static_cast<size_t>(r.instrIdx) * 32 + r.byteOff;
        uint16_t logical;
        std::memcpy(&logical, field, 2);
        switch (static_cast<ccuobj::RelocPool>(r.pool)) {
        case ccuobj::RelocPool::Channel: {
            // Writer uses 1-based channel numbering; 0 = event mode / no channel.
            if (logical > 0 && static_cast<uint32_t>(logical - 1) < channelCount) {
                uint16_t physical = static_cast<uint16_t>(channels[logical - 1]);
                std::memcpy(field, &physical, 2);
            }
            break;
        }
        case ccuobj::RelocPool::NotifyCkeRmt:
        case ccuobj::RelocPool::NotifyCkeLoc:
            notifyUnsupported = true;  // needs CcuUrmaChannel CKE lookup
            break;
        default:
            break;
        }
    }
    if (notifyUnsupported) {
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
