/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
// 多 rank 文件屏障（修正 C6，替代 sleep）。POSIX 实现，环境无关。
// -----------------------------------------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <unistd.h>
#include <string>
#include <thread>
#include <chrono>

namespace hcomm_test {

class Barrier {
public:
    Barrier(const std::string &tag, uint32_t rank, uint32_t world)
        : dir_("/tmp/hcomm_test_barrier_" + tag), rank_(rank), world_(world)
    {
        ::mkdir(dir_.c_str(), 0777);
        ::chmod(dir_.c_str(), 0777);
        marker_ = dir_ + "/r" + std::to_string(rank_);
        // touch marker
        FILE *f = std::fopen(marker_.c_str(), "w");
        if (f != nullptr) {
            std::fclose(f);
        }
    }

    bool Wait(uint32_t timeoutSec)
    {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSec);
        while (std::chrono::steady_clock::now() < deadline) {
            if (CountMarkers() >= world_) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        return false;
    }

    void Cleanup()
    {
        for (uint32_t i = 0; i < world_; i++) {
            ::remove((dir_ + "/r" + std::to_string(i)).c_str());
        }
        ::remove(dir_.c_str());
    }

private:
    uint32_t CountMarkers() const
    {
        DIR *d = ::opendir(dir_.c_str());
        if (d == nullptr) {
            return 0;
        }
        uint32_t cnt = 0;
        struct dirent *ent = nullptr;
        while ((ent = ::readdir(d)) != nullptr) {
            if (ent->d_name[0] == '.') {
                continue;
            }
            cnt++;
        }
        ::closedir(d);
        return cnt;
    }

    std::string dir_;
    std::string marker_;
    uint32_t rank_;
    uint32_t world_;
};

}  // namespace hcomm_test
