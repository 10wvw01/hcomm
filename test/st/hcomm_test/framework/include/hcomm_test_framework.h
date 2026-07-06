// -----------------------------------------------------------------------------------------------------------
// Copyright (c) 2026 Huawei Technologies Co., Ltd.
// This program is free software, you can redistribute it and/or modify it under the terms and conditions of
// CANN Open Software License Agreement Version 2.0 (the "License").
// Please refer to the License for details. You may not use this file except in compliance with the License.
// THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
// INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
// See LICENSE in the root of the software repository for the full text of the License.
// -----------------------------------------------------------------------------------------------------------
// hcomm_test 框架核心：Config / Registry / TestBase / Expect。header-only。
// -----------------------------------------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "hcomm_test_api.h"

#if !MOCK_HCOMM
#include "acl/acl.h"
#endif

namespace hcomm_test {

// ============================ Config ============================
struct Config {
    std::string clusterInfoPath;
    uint32_t rank = 0;
    uint32_t peers = 1;
    uint64_t size = 1024;
    std::string testFilter;
    std::string tagFilter;
    int engine = (int)COMM_ENGINE_CPU_TS;
    uint32_t timeout = 60;
    bool listOnly = false;
    bool hcclVmMode = false;
    bool mockMode = false;
};

// ============================ Expect 断言（true=成功） ============================
inline bool ExpectOk(int ret, const char *file, int line, const char *expr)
{
    if (ret != 0) {
        std::fprintf(stderr, "[EXPECT] %s:%d %s => ret=%d (expect SUCCESS)\n", file, line, expr, ret);
        return false;
    }
    return true;
}
#define EXPECT_OK(ret) hcomm_test::ExpectOk((ret), __FILE__, __LINE__, #ret)
#define EXPECT_TRUE(cond) do { if(!(cond)) { std::fprintf(stderr, "[EXPECT] %s:%d %s => false\n", __FILE__, __LINE__, #cond); return false; } } while(0)

// ============================ Registry ============================
struct TestCaseMeta {
    std::string name;
    std::string group;
    std::string subGroup;
    std::string tags;  // 逗号分隔，如 "smoke,multi_rank"
    uint32_t minRanks = 1;
    uint32_t timeoutSec = 60;
    bool requireRealNpu = false;
    bool skipOnHcclVm = false;
};

using TestFunc = std::function<bool(const Config &)>;  // true = PASS（修正 C2）

struct RegistryEntry {
    TestCaseMeta meta;
    TestFunc func;
};

class Registry {
public:
    static Registry &Instance()
    {
        static Registry r;
        return r;
    }
    void Register(const RegistryEntry &e) { entries_[e.meta.name] = e; }
    std::vector<RegistryEntry> All() const
    {
        std::vector<RegistryEntry> out;
        for (auto &kv : entries_) {
            out.push_back(kv.second);
        }
        return out;
    }
    std::vector<RegistryEntry> Select(const Config &cfg) const
    {
        std::vector<RegistryEntry> out;
        // 解析 tagFilter（逗号分隔），任一 tag 命中即选中
        std::vector<std::string> wantTags;
        if (!cfg.tagFilter.empty()) {
            std::string cur;
            for (char ch : cfg.tagFilter) {
                if (ch == ',') { if (!cur.empty()) wantTags.push_back(cur); cur.clear(); }
                else { cur.push_back(ch); }
            }
            if (!cur.empty()) { wantTags.push_back(cur); }
        }
        for (auto &kv : entries_) {
            const auto &e = kv.second;
            if (!cfg.testFilter.empty() && cfg.testFilter != e.meta.name) {
                continue;
            }
            if (cfg.hcclVmMode && e.meta.skipOnHcclVm) {
                continue;
            }
            if (cfg.mockMode && e.meta.requireRealNpu) {
                continue;
            }
            // tag 过滤：用例 tags 含 wantTags 中任一即命中
            if (!wantTags.empty()) {
                bool hit = false;
                for (auto &t : wantTags) {
                    if (TagContains(e.meta.tags, t)) { hit = true; break; }
                }
                if (!hit) { continue; }
            }
            out.push_back(e);
        }
        return out;
    }

private:
    static bool TagContains(const std::string &tags, const std::string &t)
    {
        // tags 为逗号分隔字符串，匹配完整 token
        std::string cur;
        for (char ch : tags) {
            if (ch == ',') {
                if (cur == t) { return true; }
                cur.clear();
            } else { cur.push_back(ch); }
        }
        return cur == t;
    }

private:
    std::map<std::string, RegistryEntry> entries_;
};

#define REGISTER_HCOMM_TEST(name, group, subGroup, tags, minRanks, timeoutSec, fn)                              \
    static bool HCOMM_TEST_REG_##name = []() {                                                                  \
        ::hcomm_test::Registry::Instance().Register(                                                            \
            { {#name, group, subGroup, tags, minRanks, timeoutSec, false, false}, fn });                        \
        return true;                                                                                            \
    }()

// skipOnHcclVm=true：用于直接调 base_comm Hcomm* 原语的用例（hccl_vm 不劫持 Hcomm*，O1 待验证）
#define REGISTER_HCOMM_TEST_VM(name, group, subGroup, tags, minRanks, timeoutSec, fn)                           \
    static bool HCOMM_TEST_REG_##name = []() {                                                                  \
        ::hcomm_test::Registry::Instance().Register(                                                            \
            { {#name, group, subGroup, tags, minRanks, timeoutSec, false, true}, fn });                         \
        return true;                                                                                            \
    }()

// ============================ TestBase ============================
// 具体工具类（组合式资源生命周期）。用例为自由函数，实例化 TestBase 调用其 public 方法。
class TestBase {
public:
    explicit TestBase(const Config &cfg) : cfg_(cfg) {}
    ~TestBase() = default;

    const Config &Cfg() const { return cfg_; }

    bool InitAcl()
    {
#if !MOCK_HCOMM
        if (aclInit(nullptr) != ACL_SUCCESS) {
            std::fprintf(stderr, "[TestBase] aclInit failed\n");
            return false;
        }
        if (aclrtSetDevice(cfg_.rank) != ACL_SUCCESS) {
            std::fprintf(stderr, "[TestBase] aclrtSetDevice(%u) failed\n", cfg_.rank);
            return false;
        }
#endif
        return true;
    }

    void FiniAcl()
    {
#if !MOCK_HCOMM
        (void)aclFinalize();
#endif
    }

    HcclComm InitComm()
    {
        HcclCommConfig config;
        HcclCommConfigInit(&config);
        config.hcclBufferSize = 64;
        const char *name = "hcomm_test_comm";
        std::snprintf(config.hcclCommName, sizeof(config.hcclCommName), "%s", name);
        HcclComm comm = nullptr;
        HcclResult ret = HcclCommInitClusterInfoConfig(cfg_.clusterInfoPath.c_str(), cfg_.rank, &config, &comm);
        if (!EXPECT_OK(ret)) {
            return nullptr;
        }
        return comm;
    }

    void DestroyComm(HcclComm comm)
    {
        if (comm != nullptr) {
            (void)HcclCommDestroy(comm);
        }
    }

    ThreadHandle AllocThread(HcclComm comm, int engine, uint32_t threadNum, uint32_t notifyNum)  // 修正 C3
    {
        ThreadHandle th = 0;
        HcclResult ret = HcclThreadAcquire(comm, static_cast<CommEngine>(engine), threadNum, notifyNum, &th);
        if (!EXPECT_OK(ret)) {
            return 0;
        }
        return th;
    }

#if MOCK_HCOMM
    NotifyHandle *AllocNotify(HcclComm comm, int engine, int type, uint32_t num)
    {
        NotifyHandle *list = nullptr;
        HcclResult ret = HcclAllocNotify(comm, static_cast<CommEngine>(engine), static_cast<NotifyType>(type), num, &list);
        if (!EXPECT_OK(ret)) {
            return nullptr;
        }
        return list;
    }

    void FreeNotify(HcclComm comm, uint32_t num, NotifyHandle *list)
    {
        if (list != nullptr) {
            (void)HcommFreeNotify(comm, num, list);
        }
    }
#endif

    bool SetupChannelPair(HcclComm comm, int engine, uint32_t peers, ChannelHandle *channels)
    {
        std::vector<HcclChannelDesc> descs(peers);
        HcclChannelDescInit(descs.data(), peers);
        for (uint32_t i = 0; i < peers; i++) {
            descs[i].remoteRank = (cfg_.rank == 0) ? 1 : 0;  // 2p: 0<->1
            descs[i].notifyNum = 3;
            descs[i].memHandles = nullptr;
        }
        HcclResult ret = HcclChannelAcquire(comm, static_cast<CommEngine>(engine), descs.data(), peers, channels);
        return EXPECT_OK(ret);
    }

private:
    const Config &cfg_;
};

}  // namespace hcomm_test
