/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "microcode_optimizer.h"

#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

#include "ccu_log.h"
#include "ccu_microcode_v1.h" // hcomm::CcuRep::CcuV2::ParseInstrV2, 供 opt_log 输出可读形式

namespace hcomm {
namespace CcuOpt {

namespace {

// 大小写不敏感读取环境变量, 返回全小写副本; nullptr 时返回空串.
inline std::string GetEnvLower(const char *key)
{
    const char *env = std::getenv(key);
    if (env == nullptr) return {};
    std::string s(env);
    for (auto &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline bool IsFalsyEnvValue(const std::string &lower)
{
    return lower == "0" || lower == "off" || lower == "false" || lower == "no";
}

inline bool IsTruthyEnvValue(const std::string &lower)
{
    return lower == "1" || lower == "on" || lower == "true" || lower == "yes";
}

} // namespace

MicrocodeOptimizer::MicrocodeOptimizer() = default;

bool MicrocodeOptimizer::IsEnabledByEnv()
{
    const char *env = std::getenv("CCU_MICROCODE_OPT_ENABLE");
    if (env == nullptr) return false;
    return std::strcmp(env, "1") == 0
        || std::strcmp(env, "true") == 0
        || std::strcmp(env, "TRUE") == 0
        || std::strcmp(env, "on") == 0
        || std::strcmp(env, "ON") == 0;
}

OptimizerOptions MicrocodeOptimizer::ParseOptionsFromEnv()
{
    OptimizerOptions opts{}; // 默认: O2 + regalloc 开.

    // 指令重排档位: O1 / O2 (大小写不敏感).
    std::string sched = GetEnvLower("CCU_MICROCODE_OPT_SCHED");
    if (!sched.empty()) {
        if (sched == "o1") {
            opts.schedLevel = SchedLevel::O1;
        } else if (sched == "o2") {
            opts.schedLevel = SchedLevel::O2;
        } else {
            HCCL_WARNING("[CcuMicrocodeOpt] Unknown CCU_MICROCODE_OPT_SCHED=\"%s\", "
                         "fall back to O2. Valid values: O1 / O2.",
                         sched.c_str());
        }
    }

    // 寄存器 Bank 重命名开关: 显式假值 -> 关; 其它 -> 保持默认(开).
    std::string reg = GetEnvLower("CCU_MICROCODE_OPT_REGALLOC");
    if (!reg.empty()) {
        if (IsFalsyEnvValue(reg)) {
            opts.enableRegRealloc = false;
        } else if (IsTruthyEnvValue(reg)) {
            opts.enableRegRealloc = true;
        } else {
            HCCL_WARNING("[CcuMicrocodeOpt] Unknown CCU_MICROCODE_OPT_REGALLOC=\"%s\", "
                         "fall back to ON. Valid: 0/off/false/no or 1/on/true/yes.",
                         reg.c_str());
        }
    }
    return opts;
}

CcuRep::CcuInstrInfo MicrocodeOptimizer::Optimize(const CcuRep::CcuInstrInfo &input)
{
    // schedOpts_.level 与 opts_.schedLevel 通过 SetOptions() 保持同步; 若调用方直接构造
    // MicrocodeOptimizer 而未调用 SetOptions, 二者均取默认 (O2), 兼容旧行为.
    schedOpts_.level = opts_.schedLevel;

    using Clock = std::chrono::steady_clock;
    auto usSince = [](Clock::time_point t0) -> uint64_t {
        return static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t0).count());
    };

    const auto totalStart = Clock::now();

    const auto pass1Start = Clock::now();
    InstructionScheduler sched(schedOpts_);
    CcuRep::CcuInstrInfo afterSched = sched.Schedule(input);
    stats_.sched = sched.Stats();
    stats_.pass1DurationUs = usSince(pass1Start);

    if (!opts_.enableRegRealloc) {
        // Pass 2 关闭: 直接返回 Pass 1 结果, 保持 stats_.realloc 为空 (0).
        stats_.pass2DurationUs = 0;
        stats_.totalDurationUs = usSince(totalStart);
        HCCL_INFO("[CcuMicrocodeOpt][timing] total=%lluus, pass1(sched)=%lluus, "
                  "pass2(regalloc)=skipped",
                  static_cast<unsigned long long>(stats_.totalDurationUs),
                  static_cast<unsigned long long>(stats_.pass1DurationUs));
        DumpOptLog(input, afterSched);
        return afterSched;
    }

    const auto pass2Start = Clock::now();
    RegisterReallocator reg;
    if (pinnedProvider_) {
        reg.SetPinnedRegs(pinnedProvider_->CollectPinnedRegs());
    }
    reg.SetAllocatedRanges(ranges_);
    CcuRep::CcuInstrInfo afterRealloc = reg.Reallocate(afterSched);
    stats_.realloc = reg.Stats();
    stats_.pass2DurationUs = usSince(pass2Start);

    stats_.totalDurationUs = usSince(totalStart);
    HCCL_INFO("[CcuMicrocodeOpt][timing] total=%lluus, pass1(sched)=%lluus, "
              "pass2(regalloc)=%lluus",
              static_cast<unsigned long long>(stats_.totalDurationUs),
              static_cast<unsigned long long>(stats_.pass1DurationUs),
              static_cast<unsigned long long>(stats_.pass2DurationUs));

    // Pass2 (RegisterReallocator) 不改变指令顺序和数量, 只重命名 Xn 寄存器, 因此
    // stats_.sched.originIndex 对最终 afterRealloc 依旧成立, 直接透传使用.
    DumpOptLog(input, afterRealloc);
    return afterRealloc;
}

void MicrocodeOptimizer::DumpOptLog(const CcuRep::CcuInstrInfo &input,
                                    const CcuRep::CcuInstrInfo &output) const
{
    // 触发条件: 跟随 OptimizeIfEnabled 的调用时机 (即优化开启). 这里再做一次一致性
    // 校验; 若映射长度和 output 指令数不一致, 说明调度器/寄存器分配器的 originIndex
    // 维护有缺口, 给出警告并降级输出 (只打两份序列, 不出映射), 避免误导用户.
    const auto &originIndex = stats_.sched.originIndex;
    const auto &stripped    = stats_.sched.strippedNopIndices;
    const bool  mapConsistent = originIndex.size() == output.instrVec.size();
    if (!mapConsistent) {
        HCCL_WARNING("[CcuMicrocodeOpt][optlog] origin index size mismatch: "
                     "originIndex=%zu, output=%zu; mapping will be omitted.",
                     originIndex.size(), output.instrVec.size());
    }

    const uint16_t inStart  = input.startInstrId;
    const uint16_t outStart = output.startInstrId;

    HCCL_INFO("[CcuMicrocodeOpt][optlog] === begin "
              "(inputInstrCount=%u, outputInstrCount=%u, "
              "missionStart before=%u after=%u) ===",
              input.instrCount, output.instrCount,
              input.missionStartInstrId, output.missionStartInstrId);

    // 输入序列 (用户视角的原始指令). 全局 id = startInstrId + local, 与硬件视角一致.
    for (uint16_t i = 0; i < input.instrVec.size(); ++i) {
        HCCL_INFO("[CcuMicrocodeOpt][optlog] input   [%3u] gid=%u: %s",
                  static_cast<unsigned>(i),
                  static_cast<unsigned>(inStart + i),
                  CcuRep::CcuV2::ParseInstrV2(input.instrVec.data() + i).c_str());
    }

    // 输出序列 + 后→前映射. runlog 里报"指令 gid=X 挂了", 用户在此段直接搜 gid=X 即可
    // 定位到 src 行, src=-1 表示是调度器新插入的 NOP -> 说明是重排引入的.
    for (uint16_t i = 0; i < output.instrVec.size(); ++i) {
        const char *srcTag = "NEW  (inserted by scheduler)";
        std::string srcBuf;
        if (mapConsistent) {
            int32_t src = originIndex[i];
            if (src >= 0) {
                std::ostringstream oss;
                oss << "src[" << src << "] gid=" << (inStart + static_cast<uint32_t>(src));
                srcBuf = oss.str();
                srcTag = srcBuf.c_str();
            }
        } else {
            srcTag = "N/A (mapping omitted)";
        }
        HCCL_INFO("[CcuMicrocodeOpt][optlog] output  [%3u] gid=%u <- %s : %s",
                  static_cast<unsigned>(i),
                  static_cast<unsigned>(outStart + i),
                  srcTag,
                  CcuRep::CcuV2::ParseInstrV2(output.instrVec.data() + i).c_str());
    }

    // 被剥离的输入 NOP (仅 O2 有可能非空); 用户如果发现自己写的 NOP "消失", 在此段回查.
    if (!stripped.empty()) {
        std::ostringstream oss;
        for (size_t k = 0; k < stripped.size(); ++k) {
            if (k > 0) oss << ", ";
            oss << stripped[k] << "(gid=" << (inStart + static_cast<uint32_t>(stripped[k])) << ")";
        }
        HCCL_INFO("[CcuMicrocodeOpt][optlog] stripped input NOPs (count=%zu): [%s]",
                  stripped.size(), oss.str().c_str());
    }

    HCCL_INFO("[CcuMicrocodeOpt][optlog] === end ===");
}

CcuRep::CcuInstrInfo MicrocodeOptimizer::OptimizeIfEnabled(const CcuRep::CcuInstrInfo &input,
                                                           uint16_t reserveXnId,
                                                           uint16_t reserveCkeId)
{
    if (!IsEnabledByEnv()) return input;
    OptimizerOptions envOpts = ParseOptionsFromEnv();
    HCCL_INFO("[CcuMicrocodeOpt] active options: sched=%s, regalloc=%s",
              envOpts.schedLevel == SchedLevel::O1 ? "O1" : "O2",
              envOpts.enableRegRealloc ? "on" : "off");

    MicrocodeOptimizer opt;
    opt.SetOptions(envOpts);
    opt.SetReserveXnId(reserveXnId);
    opt.SetPinnedRegProvider(std::make_shared<StubPinnedRegProvider>(reserveXnId, reserveCkeId));
    // 默认可用段 (真实可用段由 translator 调用 SetAllocatedRanges 覆盖).
    opt.SetAllocatedRanges({
        {RegType::XN, 0, 12288},
    });
    return opt.Optimize(input);
}

} // namespace CcuOpt
} // namespace hcomm
