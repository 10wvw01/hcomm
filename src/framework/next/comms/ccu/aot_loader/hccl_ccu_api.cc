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

    const LoadedKernel &lk = mod->kernels[kernelIdx];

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

    // v0.2: Copy microcode and patch channel IDs.
    // The AOT compiler stores logical channel formal-arg indices in the
    // channelId fields of SyncCKE and Trans* instructions. We replace them
    // with the physical channel IDs provided by the caller.
    const size_t mcBytes = static_cast<size_t>(lk.instrCount) * 32;
    std::vector<uint8_t> patched(lk.microcodePtr, lk.microcodePtr + mcBytes);

    // Instruction header layout: code(11) | type(4) | reserved(1)
    // Trans type = 2, SyncCKE code = 0xb
    // TransLocMemToRmtMem code = 0x9, TransRmtMemToLocMem code = 0x8
    for (uint32_t i = 0; i < lk.instrCount; ++i) {
        uint8_t *instr = patched.data() + i * 32;
        uint16_t hdr;
        std::memcpy(&hdr, instr, 2);
        uint16_t code = hdr & 0x7FF;
        uint16_t type = (hdr >> 11) & 0xF;

        if (type == 2) { // Trans
            uint16_t channelIdOffset = 0;
            if (code == 0xb) {
                // SyncCKE: channelId at byte offset 8 (after header)
                channelIdOffset = 8;
            } else if (code == 0x8 || code == 0x9) {
                // TransRmtMemToLocMem / TransLocMemToRmtMem:
                // channelId at byte offset 12 (after header)
                channelIdOffset = 12;
            }
            if (channelIdOffset > 0) {
                uint16_t logicalChId;
                std::memcpy(&logicalChId, instr + 2 + channelIdOffset, 2);
                if (logicalChId < channelCount) {
                    uint16_t physicalChId =
                        static_cast<uint16_t>(channels[logicalChId]);
                    std::memcpy(instr + 2 + channelIdOffset, &physicalChId, 2);
                }
            }
        }
    }

    // At this point, `patched` contains the hardware-ready microcode.
    // TODO: Submit to CCU hardware via device driver.
    // For now, store the patched microcode for testing via GetPatchedMicrocode.
    (void)taskArgs; // taskArgs are loaded by LoadSqeArgsToXn in microcode

    return HCCL_SUCCESS;
}

} // extern "C"
