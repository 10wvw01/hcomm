/*
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * Licensed under CANN Open Software License v2.0. See LICENSE for details.
 */

/**
 * @file parity_test.cc
 * @brief CCU AOT parity test — verifies .ccuobj fixtures load correctly
 *        and their microcode/manifest match expected values.
 *
 * This test exercises the HcclCcuModule* API against pre-compiled .ccuobj
 * fixtures from the ccu_translator repo. If fixtures are missing (no CI
 * injection), tests are SKIPPED (not failed).
 *
 * Usage:
 *   HCOMM_CCU_AOT_FIXTURES_DIR=/path/to/fixtures ./parity_test
 *
 * Or place .ccuobj files in test/ut/framework/ccu_aot/fixtures/.
 */

#include <cstdio>
#include <cstring>
#include <cstdlib>

#include "hccl/hccl_ccu.h"
#include "parity_test_util.h"

using namespace hcomm::ccu::test;

// Simple test framework (no GTest dependency for now).
static int g_passed = 0;
static int g_failed = 0;
static int g_skipped = 0;

#define TEST_ASSERT(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "  FAIL: %s (line %d)\n", msg, __LINE__); \
        g_failed++; \
        return; \
    } \
} while (0)

#define TEST_SKIP(msg) do { \
    fprintf(stderr, "  SKIP: %s\n", msg); \
    g_skipped++; \
    return; \
} while (0)

// Test: load a .ccuobj fixture and verify basic properties.
static void TestLoadFixture(const std::string &fixturePath,
                            const char *expectedKernelName,
                            uint32_t expectedInstrCount,
                            uint32_t expectedVarCount,
                            uint32_t expectedEventCount,
                            uint32_t expectedLocalAddrCount,
                            uint32_t expectedRemoteAddrCount)
{
    fprintf(stderr, "TEST: LoadFixture(%s)\n", fixturePath.c_str());

    auto blob = ReadFile(fixturePath);
    if (blob.empty()) {
        TEST_SKIP("fixture file not found (CI injection required)");
    }

    // Load module.
    HcclCcuModule module = 0;
    HcclResult rc = HcclCcuModuleLoad(blob.data(), blob.size(), &module);
    TEST_ASSERT(rc == HCCL_SUCCESS, "HcclCcuModuleLoad failed");
    TEST_ASSERT(module != 0, "module handle is zero");

    // Get kernel.
    HcclCcuKernel kernel = 0;
    rc = HcclCcuKernelGet(module, expectedKernelName, &kernel);
    TEST_ASSERT(rc == HCCL_SUCCESS, "HcclCcuKernelGet failed");
    TEST_ASSERT(kernel != 0, "kernel handle is zero");

    // Verify microcode.
    const void *instrs = nullptr;
    uint32_t instrCount = 0;
    rc = HcclCcuKernelGetMicrocode(kernel, &instrs, &instrCount);
    TEST_ASSERT(rc == HCCL_SUCCESS, "HcclCcuKernelGetMicrocode failed");
    TEST_ASSERT(instrs != nullptr, "microcode pointer is null");
    TEST_ASSERT(instrCount == expectedInstrCount,
                "instrCount mismatch");

    // Verify resource manifest.
    uint32_t varCount = 0, eventCount = 0, localAddrCount = 0, remoteAddrCount = 0;
    rc = HcclCcuKernelGetResourceManifest(kernel, &varCount, &eventCount,
                                          &localAddrCount, &remoteAddrCount);
    TEST_ASSERT(rc == HCCL_SUCCESS, "HcclCcuKernelGetResourceManifest failed");
    TEST_ASSERT(varCount == expectedVarCount, "varCount mismatch");
    TEST_ASSERT(eventCount == expectedEventCount, "eventCount mismatch");
    TEST_ASSERT(localAddrCount == expectedLocalAddrCount, "localAddrCount mismatch");
    TEST_ASSERT(remoteAddrCount == expectedRemoteAddrCount, "remoteAddrCount mismatch");

    // Unload.
    rc = HcclCcuModuleUnload(module);
    TEST_ASSERT(rc == HCCL_SUCCESS, "HcclCcuModuleUnload failed");

    fprintf(stderr, "  PASS\n");
    g_passed++;
}

// Test: error paths.
static void TestErrorPaths()
{
    fprintf(stderr, "TEST: ErrorPaths\n");

    HcclCcuModule module = 0;

    // NULL blob.
    HcclResult rc = HcclCcuModuleLoad(nullptr, 100, &module);
    TEST_ASSERT(rc == HCCL_E_PARA, "NULL blob should return HCCL_E_PARA");

    // Too small.
    uint8_t tiny[32] = {};
    rc = HcclCcuModuleLoad(tiny, sizeof(tiny), &module);
    TEST_ASSERT(rc == HCCL_E_PARA, "tiny blob should return HCCL_E_PARA");

    // Bad magic.
    uint8_t bad[64] = {};
    rc = HcclCcuModuleLoad(bad, sizeof(bad), &module);
    TEST_ASSERT(rc == HCCL_E_NOT_SUPPORT, "bad magic should return HCCL_E_NOT_SUPPORT");

    // Invalid module handle.
    rc = HcclCcuModuleUnload(99999);
    TEST_ASSERT(rc == HCCL_E_PARA, "invalid module should return HCCL_E_PARA");

    // Kernel not found.
    // (need a valid module first — skip if no fixture available)

    fprintf(stderr, "  PASS\n");
    g_passed++;
}

// Test: Launch validation (dry-run).
static void TestLaunchValidation(const std::string &fixturePath,
                                 const char *kernelName,
                                 uint32_t channelCount,
                                 uint32_t taskArgCount)
{
    fprintf(stderr, "TEST: LaunchValidation(%s)\n", fixturePath.c_str());

    auto blob = ReadFile(fixturePath);
    if (blob.empty()) {
        TEST_SKIP("fixture file not found");
    }

    HcclCcuModule module = 0;
    HcclResult rc = HcclCcuModuleLoad(blob.data(), blob.size(), &module);
    TEST_ASSERT(rc == HCCL_SUCCESS, "load failed");

    HcclCcuKernel kernel = 0;
    rc = HcclCcuKernelGet(module, kernelName, &kernel);
    TEST_ASSERT(rc == HCCL_SUCCESS, "get failed");

    // Correct arg counts → success. Use a distinctive physical channel id so
    // we can verify table-driven relocation actually patched it (RFC 0004
    // Step 5). Writer uses 1-based logical channel numbering; channels[0] is
    // the physical id for logical channel 1.
    const uint16_t kPhysCh = 0x2A;
    std::vector<uint64_t> channels(channelCount, kPhysCh);
    std::vector<uint64_t> args(taskArgCount, 42);
    rc = HcclCcuKernelLaunch(kernel, channels.data(), channelCount,
                             args.data(), taskArgCount);
    TEST_ASSERT(rc == HCCL_SUCCESS, "launch with correct args should succeed");

    // RFC 0004 Step 5: verify the loader replayed the RELOCATION table —
    // every logical channelId (1-based) should now hold the physical id.
    // (notify-CKE Physical entries are left logical in this skeleton loader,
    // so we only check Channel-pool fields, which is what the microcode's
    // channelId byte holds.)
    if (channelCount > 0) {
        const void *patched = nullptr;
        uint32_t pn = 0;
        rc = HcclCcuKernelGetPatchedMicrocode(kernel, &patched, &pn);
        TEST_ASSERT(rc == HCCL_SUCCESS, "GetPatchedMicrocode failed");
        const uint8_t *pb = static_cast<const uint8_t *>(patched);
        // Scan SyncCKE (code 0xb, channelId@8) and Trans WriteNb/ReadNb
        // (code 0x9/0x8, channelId@12) for the physical value. At least one
        // channel field must have been patched.
        bool sawPhysical = false;
        for (uint32_t i = 0; i < pn; ++i) {
            const uint8_t *instr = pb + i * 32;
            uint16_t hdr; std::memcpy(&hdr, instr, 2);
            uint16_t code = hdr & 0x7FF, type = (hdr >> 11) & 0xF;
            if (type != 2) continue;
            // channelId byte offset is ABSOLUTE from instruction start (the 2B
            // header is included), matching the RELOCATION table's byteOff:
            // SyncCKE channelId @8, Trans WriteNb/ReadNb channelId @12.
            uint16_t chOff = (code == 0xb) ? 8 : ((code == 0x8 || code == 0x9) ? 12 : 0);
            if (!chOff) continue;
            uint16_t ch; std::memcpy(&ch, instr + chOff, 2);
            if (ch == kPhysCh) sawPhysical = true;
        }
        TEST_ASSERT(sawPhysical,
                    "no channelId patched to physical id (table-driven reloc failed)");
    }

    // Wrong channel count → HCCL_E_PARA.
    if (channelCount > 0) {
        rc = HcclCcuKernelLaunch(kernel, channels.data(), channelCount - 1,
                                 args.data(), taskArgCount);
        TEST_ASSERT(rc == HCCL_E_PARA, "wrong channelCount should fail");
    }

    // Wrong task arg count → HCCL_E_PARA.
    if (taskArgCount > 0) {
        rc = HcclCcuKernelLaunch(kernel, channels.data(), channelCount,
                                 args.data(), taskArgCount - 1);
        TEST_ASSERT(rc == HCCL_E_PARA, "wrong taskArgCount should fail");
    }

    rc = HcclCcuModuleUnload(module);
    TEST_ASSERT(rc == HCCL_SUCCESS, "unload failed");

    fprintf(stderr, "  PASS\n");
    g_passed++;
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;

    std::string fixtureDir = FindFixtureDir();
    fprintf(stderr, "Fixture directory: %s\n", fixtureDir.c_str());

    // Error path tests (always run, no fixtures needed).
    TestErrorPaths();

    // Fixture-based tests. Expected values track ccu_translator's current
    // lowering output (regenerated for abiRev=3 / RFC 0004 Step 5).
    // AllReduce mesh1d one-shot.
    TestLoadFixture(
        fixtureDir + "/ccu_kernel_all_reduce_mesh1d_one_shot.n2.ccuobj",
        "allreduce_mesh1d_oneshot_2",
        17, 1, 2, 3, 1);

    TestLoadFixture(
        fixtureDir + "/ccu_kernel_all_reduce_mesh1d_one_shot.n4.ccuobj",
        "allreduce_mesh1d_oneshot_4",
        37, 1, 4, 5, 3);

    // AllGather mesh1d.
    TestLoadFixture(
        fixtureDir + "/ccu_kernel_all_gather_mesh1d.n2.ccuobj",
        "allgather_mesh1d_2",
        14, 1, 3, 2, 1);

    TestLoadFixture(
        fixtureDir + "/ccu_kernel_all_gather_mesh1d.n4.ccuobj",
        "allgather_mesh1d_4",
        26, 1, 5, 2, 3);

    // ReduceScatter mesh1d.
    TestLoadFixture(
        fixtureDir + "/ccu_kernel_reduce_scatter_mesh1d.n2.ccuobj",
        "reducescatter_mesh1d_2",
        18, 1, 3, 3, 1);

    TestLoadFixture(
        fixtureDir + "/ccu_kernel_reduce_scatter_mesh1d.n4.ccuobj",
        "reducescatter_mesh1d_4",
        38, 1, 5, 5, 3);

    // Operator demo (RFC 0003).
    TestLoadFixture(
        fixtureDir + "/ccu_kernel_operator_demo.ccuobj",
        "operator_demo",
        20, 7, 0, 0, 0);

    // Launch validation tests.
    TestLaunchValidation(
        fixtureDir + "/ccu_kernel_all_reduce_mesh1d_one_shot.n2.ccuobj",
        "allreduce_mesh1d_oneshot_2",
        1,   // 1 channel formal
        3);  // 3 task args (len, rank_id, rank_size)

    TestLaunchValidation(
        fixtureDir + "/ccu_kernel_all_gather_mesh1d.n2.ccuobj",
        "allgather_mesh1d_2",
        1,   // 1 channel
        4);  // 4 task args (len, rank_id, rank_size, slot_size)

    fprintf(stderr, "\n=== Results: %d passed, %d failed, %d skipped ===\n",
            g_passed, g_failed, g_skipped);
    return g_failed > 0 ? 1 : 0;
}
