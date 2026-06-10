/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under
 * the terms and conditions of CANN Open Software License Agreement Version 2.0
 * (the "License"). Please refer to the License for details. You may not use
 * this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
 * EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
 * MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the
 * License.
 */

/**
 * @file hccl_ccu.h
 * @brief Public C API for loading and launching AOT-compiled CCU kernels.
 *
 * This header provides the new AOT path (RFC 0001 § 3). Users compile their
 * `__attribute__((ccu_kernel))` C/C++ source with `ccu-cc` to produce a
 * `.ccuobj` binary, then use these APIs to load and launch it at runtime.
 *
 * The old path (`HcclCcuKernelRegister/RegisterFinish/Launch` in
 * `pkg_inc/hcomm/ccu/hccl_ccu_res.h`) remains available and orthogonal.
 */

#ifndef HCCL_CCU_H
#define HCCL_CCU_H

#include <stddef.h>
#include <stdint.h>
#include "hccl_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Opaque handle to a loaded .ccuobj module. */
typedef uint64_t HcclCcuModule;

/** Opaque handle to a kernel within a loaded module. */
typedef uint64_t HcclCcuKernel;

/**
 * @brief Load a .ccuobj binary blob into the runtime.
 *
 * Validates the file header (magic, version, abiRev), parses the section
 * table, and pre-allocates resources described in RESOURCE_MANIFEST.
 *
 * @param blob   Pointer to the .ccuobj binary in memory.
 * @param size   Size of the blob in bytes.
 * @param module [out] On success, receives the module handle.
 * @return HCCL_SUCCESS on success.
 *         HCCL_E_PARA if blob is NULL or size < 64.
 *         HCCL_E_NOT_SUPPORT if magic/version/abiRev mismatch.
 *         HCCL_E_INTERNAL on parse failure.
 */
HcclResult HcclCcuModuleLoad(const void *blob, size_t size,
                             HcclCcuModule *module);

/**
 * @brief Unload a previously loaded module and free associated resources.
 *
 * @param module The module handle returned by HcclCcuModuleLoad.
 * @return HCCL_SUCCESS on success.
 *         HCCL_E_PARA if module is invalid.
 */
HcclResult HcclCcuModuleUnload(HcclCcuModule module);

/**
 * @brief Look up a kernel by name within a loaded module.
 *
 * @param module     The module handle.
 * @param kernelName NUL-terminated kernel name (as declared in source).
 * @param kernel     [out] On success, receives the kernel handle.
 * @return HCCL_SUCCESS on success.
 *         HCCL_E_PARA if module is invalid or kernelName is NULL.
 *         HCCL_E_NOT_FOUND if no kernel with that name exists.
 */
HcclResult HcclCcuKernelGet(HcclCcuModule module, const char *kernelName,
                            HcclCcuKernel *kernel);

/**
 * @brief Query the microcode instruction array for a loaded kernel.
 *
 * Returns a pointer to the raw CcuInstr[] within the loaded module's memory.
 * The pointer is valid until HcclCcuModuleUnload is called.
 *
 * @param kernel    The kernel handle.
 * @param instrs    [out] Pointer to the CcuInstr array.
 * @param instrCount [out] Number of instructions.
 * @return HCCL_SUCCESS on success.
 *         HCCL_E_PARA if kernel is invalid or out params are NULL.
 */
HcclResult HcclCcuKernelGetMicrocode(HcclCcuKernel kernel,
                                     const void **instrs,
                                     uint32_t *instrCount);

/**
 * @brief Query the resource manifest for a loaded kernel.
 *
 * @param kernel         The kernel handle.
 * @param varCount       [out] Number of Xn variables.
 * @param eventCount     [out] Number of completion events.
 * @param localAddrCount [out] Number of local addresses.
 * @param remoteAddrCount [out] Number of remote addresses.
 * @return HCCL_SUCCESS on success.
 */
HcclResult HcclCcuKernelGetResourceManifest(HcclCcuKernel kernel,
                                            uint32_t *varCount,
                                            uint32_t *eventCount,
                                            uint32_t *localAddrCount,
                                            uint32_t *remoteAddrCount);

/**
 * @brief Launch a kernel with the given channel bindings and task arguments.
 *
 * This function:
 *   1. Copies the kernel's microcode to a mutable buffer.
 *   2. Patches logical channel/CKE IDs to physical IDs using the provided
 *      channel bindings (via ArgSignature relocation).
 *   3. Sets Xn register initial values from taskArgs[].
 *   4. Submits the patched microcode for execution.
 *
 * NOTE: v0.1 implementation is a dry-run — it validates parameters and
 * performs patching but does not submit to hardware. Use GetPatchedMicrocode
 * to inspect the result for testing.
 *
 * @param kernel        The kernel handle.
 * @param channels      Array of physical channel descriptors. Length must
 *                      match the kernel's channelArgCount.
 * @param channelCount  Number of channels provided.
 * @param taskArgs      Array of uint64_t initial values for Xn task-arg
 *                      registers. Length must match taskArgCount.
 * @param taskArgCount  Number of task args provided.
 * @return HCCL_SUCCESS on success.
 *         HCCL_E_PARA if counts don't match kernel's signature.
 */
HcclResult HcclCcuKernelLaunch(HcclCcuKernel kernel,
                               const uint64_t *channels,
                               uint32_t channelCount,
                               const uint64_t *taskArgs,
                               uint32_t taskArgCount);

/**
 * @brief Retrieve the microcode patched by the most recent HcclCcuKernelLaunch.
 *
 * v0.2 testing aid: HcclCcuKernelLaunch does not yet submit to hardware, so the
 * relocated (channel-patched) microcode is cached on the kernel. This returns
 * a pointer to that buffer for byte-level verification (e.g. parity tests
 * checking that logical channel ids were replaced with physical ones).
 *
 * @param kernel     The kernel handle.
 * @param instrs     [out] Pointer to the patched CcuInstr array (valid until
 *                   the next Launch on this kernel or module unload).
 * @param instrCount [out] Number of instructions.
 * @return HCCL_SUCCESS on success.
 *         HCCL_E_PARA if kernel/out params are invalid.
 *         HCCL_E_NOT_FOUND if Launch has not been called on this kernel.
 */
HcclResult HcclCcuKernelGetPatchedMicrocode(HcclCcuKernel kernel,
                                            const void **instrs,
                                            uint32_t *instrCount);

#ifdef __cplusplus
}
#endif

#endif /* HCCL_CCU_H */
