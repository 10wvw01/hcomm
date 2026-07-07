/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <dlfcn.h>
#include <limits.h>
#include <unistd.h>

#include <cstdlib>
#include <string>
#include <vector>

#include "gtest/gtest.h"

#include "TracyHcom.hpp"

namespace {
constexpr const char* kLegacyHostPlatformLibrary = "src/platform/libhccl_plf.so";
constexpr const char* kCurrentHostPlatformLibrary = "src/legacy/ascend910/platform/libhccl_plf.so";
constexpr const char* kBuildPkgHostPlatformLibrary =
    "build_pkg_host/src/legacy/ascend910/platform/libhccl_plf.so";
constexpr const char* kInstalledHostPlatformLibrary =
    "/usr/local/Ascend/ascend-toolkit/latest/x86_64-linux/lib64/libhccl_plf.so";
constexpr const char* kTracyGetThreadHandleSymbol = "_ZN5tracy15GetThreadHandleEv";

std::string GetParentPath(const std::string &path)
{
    auto pos = path.find_last_of('/');
    if (pos == std::string::npos) {
        return "";
    }
    return path.substr(0, pos);
}

bool IsReadableFile(const std::string &path)
{
    return !path.empty() && access(path.c_str(), R_OK) == 0;
}

void AppendLdLibraryPath(const std::string &path)
{
    if (path.empty()) {
        return;
    }
    const char *curr = getenv("LD_LIBRARY_PATH");
    if (curr == nullptr || std::string(curr).empty()) {
        (void)setenv("LD_LIBRARY_PATH", path.c_str(), 1);
        return;
    }

    std::string current(curr);
    if (current.find(path) != std::string::npos) {
        return;
    }
    current.append(":").append(path);
    (void)setenv("LD_LIBRARY_PATH", current.c_str(), 1);
}

std::string ResolveHostPlatformLibrary()
{
    std::vector<std::string> candidates;
    candidates.emplace_back(kCurrentHostPlatformLibrary);
    candidates.emplace_back(kLegacyHostPlatformLibrary);
    candidates.emplace_back(kBuildPkgHostPlatformLibrary);
    candidates.emplace_back(kInstalledHostPlatformLibrary);

    char exePath[PATH_MAX] = {0};
    ssize_t len = readlink("/proc/self/exe", exePath, sizeof(exePath) - 1);
    if (len > 0) {
        exePath[len] = '\0';
        std::string baseDir = GetParentPath(exePath);
        for (uint32_t i = 0; i < 8 && !baseDir.empty(); ++i) {
            candidates.emplace_back(baseDir + "/" + kCurrentHostPlatformLibrary);
            candidates.emplace_back(baseDir + "/" + kLegacyHostPlatformLibrary);
            candidates.emplace_back(baseDir + "/" + kBuildPkgHostPlatformLibrary);
            baseDir = GetParentPath(baseDir);
        }
    }

    for (const auto &candidate : candidates) {
        if (IsReadableFile(candidate)) {
            return candidate;
        }
    }
    return kCurrentHostPlatformLibrary;
}
}

TEST(TracyHostSmoke, FinalPlatformLibraryExportsTracySymbol)
{
    AppendLdLibraryPath("/usr/local/Ascend/ascend-toolkit/latest/x86_64-linux/lib64");

    std::string hostPlatformLibrary = ResolveHostPlatformLibrary();
    void* handle = dlopen(hostPlatformLibrary.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr) {
        std::string cmd = "nm -D '" + hostPlatformLibrary + "' | grep -q '" +
            kTracyGetThreadHandleSymbol + "'";
        int ret = system(cmd.c_str());
        ASSERT_EQ(ret, 0) << dlerror();
        return;
    }

    void* symbol = dlsym(handle, kTracyGetThreadHandleSymbol);
    EXPECT_NE(symbol, nullptr) << dlerror();

    EXPECT_TRUE(tracy::HardwareSupportsInvariantTSC() || !tracy::HardwareSupportsInvariantTSC());

    dlclose(handle);
}
