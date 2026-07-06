/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
// hcomm_test 入口：CLI 解析 + Runner（过滤/执行/汇总）。true=PASS（修正 C2）。
#include "hcomm_test_framework.h"

#include <getopt.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>

static void PrintUsage(const char *prog)
{
    std::printf(
        "Usage: %s --cluster_info <path|json> --rank N [--peers P] [--size B]\n"
        "                    [--test name] [--engine N] [--timeout S] [--tag t]\n"
        "                    [--list] [--help]\n"
        "  --cluster_info/-c  ranktable 路径或 JSON（或 RANK_TABLE_FILE env）\n"
        "  --rank/-r          rank id（或 RANK_ID env，仅 --rank 未指定时回退）\n"
        "  --peers/-p         channel 数（默认 1）\n"
        "  --size/-s          msg 字节（默认 1024）\n"
        "  --test/-t          指定用例名（不传跑全部）\n"
        "  --engine/-e        CommEngine 值（0=CPU 1=CPU_TS 2=AICPU 3=AICPU_TS 4=AIV 5=CCU）\n"
        "  --timeout/-T       单用例超时秒（默认 60）\n"
        "  --tag/-g           标签过滤（逗号分隔，用例 tags 含任一即选中）\n"
        "  --list/-l          列出全部用例并退出\n"
        "  hccl_vm 模式自动检测（HCCL_VM_INSTALL_ROOT 或 LD_PRELOAD 含 hccl_proxy 时启用）\n",
        prog);
}

static bool DetectHcclVm()
{
    const char *installRoot = std::getenv("HCCL_VM_INSTALL_ROOT");
    if (installRoot != nullptr && installRoot[0] != '\0') {
        return true;
    }
    const char *preload = std::getenv("LD_PRELOAD");
    if (preload != nullptr && std::strstr(preload, "hccl_proxy") != nullptr) {
        return true;
    }
    return false;
}

int main(int argc, char **argv)
{
    hcomm_test::Config cfg;
    cfg.mockMode = (MOCK_HCOMM != 0);
    cfg.hcclVmMode = DetectHcclVm();  // 自动检测 hccl-vm 环境
    bool rankGiven = false;

    static struct option longOpts[] = {
        {"cluster_info", required_argument, 0, 'c'},
        {"rank", required_argument, 0, 'r'},
        {"peers", required_argument, 0, 'p'},
        {"size", required_argument, 0, 's'},
        {"test", required_argument, 0, 't'},
        {"engine", required_argument, 0, 'e'},
        {"timeout", required_argument, 0, 'T'},
        {"tag", required_argument, 0, 'g'},
        {"list", no_argument, 0, 'l'},
        {"help", no_argument, 0, 'h'},
        {0, 0, 0, 0}};

    int opt;
    while ((opt = getopt_long(argc, argv, "c:r:p:s:t:e:T:g:lh", longOpts, nullptr)) != -1) {
        switch (opt) {
            case 'c': cfg.clusterInfoPath = optarg; break;
            case 'r': cfg.rank = static_cast<uint32_t>(std::atoi(optarg)); rankGiven = true; break;
            case 'p': cfg.peers = static_cast<uint32_t>(std::atoi(optarg)); break;
            case 's': cfg.size = static_cast<uint64_t>(std::atoll(optarg)); break;
            case 't': cfg.testFilter = optarg; break;
            case 'e': cfg.engine = std::atoi(optarg); break;
            case 'T': cfg.timeout = static_cast<uint32_t>(std::atoi(optarg)); break;
            case 'g': cfg.tagFilter = optarg; break;
            case 'l': cfg.listOnly = true; break;
            case 'h': PrintUsage(argv[0]); return 0;
            default: PrintUsage(argv[0]); return 1;
        }
    }

    if (cfg.clusterInfoPath.empty()) {
        const char *rt = std::getenv("RANK_TABLE_FILE");
        if (rt != nullptr) {
            cfg.clusterInfoPath = rt;
        }
    }
    // RANK_ID 仅在 --rank 未显式指定时回退（修正检视意见：环境变量不应无条件覆盖 CLI）
    if (!rankGiven) {
        const char *rid = std::getenv("RANK_ID");
        if (rid != nullptr) {
            cfg.rank = static_cast<uint32_t>(std::atoi(rid));
        }
    }

    if (cfg.listOnly) {
        std::printf("=== hcomm_test cases (mock=%d hccl_vm=%d) ===\n", cfg.mockMode ? 1 : 0, cfg.hcclVmMode ? 1 : 0);
        for (auto &e : hcomm_test::Registry::Instance().All()) {
            std::printf("  %-28s [%s/%s] minRanks=%u skipHcclVm=%d tags=%s\n", e.meta.name.c_str(),
                        e.meta.group.c_str(), e.meta.subGroup.c_str(), e.meta.minRanks, e.meta.skipOnHcclVm ? 1 : 0,
                        e.meta.tags.c_str());
        }
        return 0;
    }

    if (cfg.clusterInfoPath.empty()) {
        std::fprintf(stderr, "Error: --cluster_info required (or set RANK_TABLE_FILE env)\n");
        return 1;
    }

    auto selected = hcomm_test::Registry::Instance().Select(cfg);
    if (selected.empty()) {
        std::fprintf(stderr, "Error: no case selected (filter=%s tag=%s)\n", cfg.testFilter.c_str(),
                     cfg.tagFilter.c_str());
        return 1;
    }

    uint32_t pass = 0;
    uint32_t fail = 0;
    for (auto &e : selected) {
        bool ok = false;
        try {
            ok = e.func(cfg);
        } catch (const std::exception &ex) {
            std::fprintf(stderr, "[case %s] exception: %s\n", e.meta.name.c_str(), ex.what());
            ok = false;
        }
        std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", e.meta.name.c_str());
        if (ok) {
            pass++;
        } else {
            fail++;
        }
    }
    std::printf("=== Summary: %u pass, %u fail, %u total ===\n", pass, fail, pass + fail);
    return fail == 0 ? 0 : 1;
}
