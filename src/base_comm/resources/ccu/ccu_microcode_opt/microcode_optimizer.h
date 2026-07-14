/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef CCU_MICROCODE_OPT_MICROCODE_OPTIMIZER_H
#define CCU_MICROCODE_OPT_MICROCODE_OPTIMIZER_H

#include <memory>
#include <vector>

#include "ccu_instr_info_v1.h"
#include "instruction_scheduler.h"
#include "register_reallocator.h"

namespace hcomm {
namespace CcuOpt {

struct OptimizerStats {
    SchedulerStats   sched{};
    ReallocatorStats realloc{};
    // 后端优化各阶段耗时 (单位: 微秒 us), 由 Optimize() 填充; 未跑到的阶段保持 0.
    uint64_t pass1DurationUs = 0;
    uint64_t pass2DurationUs = 0;
    uint64_t totalDurationUs = 0;
};

// 外层优化器"档位组合": 指令重排档位 + 是否启用寄存器 Bank 重命名.
struct OptimizerOptions {
    SchedLevel schedLevel        = SchedLevel::O2; // O1 / O2, 默认 O2
    bool       enableRegRealloc  = true;           // true = 跑 Pass 2, false = 跳过
};

class MicrocodeOptimizer {
public:
    MicrocodeOptimizer();

    void SetPinnedRegProvider(std::shared_ptr<PinnedRegProvider> p) { pinnedProvider_ = std::move(p); }
    void SetAllocatedRanges(std::vector<AllocatedRegRange> ranges) { ranges_ = std::move(ranges); }
    void SetReserveXnId(uint16_t xnId) { schedOpts_.reserveXnId = xnId; }
    // 档位设置 (schedLevel 会同步到 InstructionSchedulerOptions::level).
    void SetOptions(const OptimizerOptions &opts)
    {
        opts_ = opts;
        schedOpts_.level = opts.schedLevel;
    }
    const OptimizerOptions &Options() const { return opts_; }

    CcuRep::CcuInstrInfo Optimize(const CcuRep::CcuInstrInfo &input);

    const OptimizerStats &Stats() const { return stats_; }

    // 全局开关 (读取环境变量 CCU_MICROCODE_OPT_ENABLE)
    static bool IsEnabledByEnv();

    // 从环境变量 CCU_MICROCODE_OPT_SCHED / CCU_MICROCODE_OPT_REGALLOC 解析档位组合.
    // 未设置或值无法识别时回落到默认档 (O2 + 开启 regalloc), 并打印一条 WARN 日志.
    static OptimizerOptions ParseOptionsFromEnv();

    // 便捷入口: 若开关关闭则原样返回, 否则用默认 stub 配置跑一遍.
    static CcuRep::CcuInstrInfo OptimizeIfEnabled(const CcuRep::CcuInstrInfo &input,
                                                  uint16_t reserveXnId,
                                                  uint16_t reserveCkeId);

private:
    // dfx / opt_log: 把"优化前指令序列 + 优化后指令序列 + 后→前指令下标映射 + 被
    // 剥离的输入 NOP 下标"一次性写入 HCCL_INFO, 供用户结合硬件 runlog 定位错误来源.
    void DumpOptLog(const CcuRep::CcuInstrInfo &input,
                    const CcuRep::CcuInstrInfo &output) const;

    InstructionSchedulerOptions       schedOpts_;
    OptimizerOptions                  opts_;
    std::shared_ptr<PinnedRegProvider> pinnedProvider_;
    std::vector<AllocatedRegRange>    ranges_;
    OptimizerStats                    stats_{};
};

// 首版打桩: 仅保护 translator 公共的 2 个保留寄存器 (var[0]/signal[0]).
// V2 无 GSA, 故不注入 GSA pinned reg.
class StubPinnedRegProvider : public PinnedRegProvider {
public:
    StubPinnedRegProvider(uint16_t xn0, uint16_t cke0)
        : xn0_(xn0), cke0_(cke0) {}
    std::vector<PinnedReg> CollectPinnedRegs() const override
    {
        return {
            {RegType::XN,  xn0_,  "stub.var0"},
            {RegType::CKE, cke0_, "stub.signal0"},
        };
    }
private:
    uint16_t xn0_;
    uint16_t cke0_;
};

} // namespace CcuOpt
} // namespace hcomm

#endif // CCU_MICROCODE_OPT_MICROCODE_OPTIMIZER_H
