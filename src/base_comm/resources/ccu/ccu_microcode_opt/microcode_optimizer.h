/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: CCU V2 microcode backend optimizer — public entry.
 *
 * 设计稿 §2 / §6: 提供 Optimize(input) -> output 的统一入口, 内部依次调用
 * Pass 1 (InstructionScheduler) 与 Pass 2 (RegisterReallocator). 详细策略见 §5.
 *
 * 启用方式 (设计稿 §9, AskQuestion 决议):
 *   - 环境变量 CCU_MICROCODE_OPT_ENABLE = "1" / "true" / "ON" 时启用; 默认关闭.
 *
 * 优化档位 (启用后, 由下列环境变量进一步细分组合):
 *   - CCU_MICROCODE_OPT_SCHED    = "O1" / "O2" (默认 O2, 大小写不敏感)
 *       * O2: 基于 DAG + List Scheduling 的重排 + 填洞 + NOP 剥离 (当前默认).
 *       * O1: 保险档, 不重排, 仅在写后读不满足 latency 时补 NOP.
 *   - CCU_MICROCODE_OPT_REGALLOC = "0" / "off" / "false" (关闭寄存器 Bank 重命名)
 *                                = 其它值 / 未设置 (开启, 默认)
 *
 * 接入点: CcuRepTranslator::Translate() 在生成完 CcuInstrInfo 之后, LoadInstruction
 *         下发到硬件之前调用 OptimizeIfEnabled. 仅在 CCU 版本为 V2 时生效.
 *
 * 说明: V2 已废弃 GSA 寄存器 (地址由 Xn 承载), 优化器只处理 XN / MS / CKE.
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
    // pass1 = InstructionScheduler.Schedule; pass2 = RegisterReallocator.Reallocate;
    // total = Optimize() 从入口到返回的总耗时 (含 pinned/ranges 注入等杂项).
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
    // 适合 translator 一行接入. reserveXnId / reserveCkeId 用于把 translator 的公共保留
    // 寄存器保护为 pinned, 不参与 Bank 重命名.
    static CcuRep::CcuInstrInfo OptimizeIfEnabled(const CcuRep::CcuInstrInfo &input,
                                                  uint16_t reserveXnId,
                                                  uint16_t reserveCkeId);

private:
    // dfx / opt_log: 把"优化前指令序列 + 优化后指令序列 + 后→前指令下标映射 + 被
    // 剥离的输入 NOP 下标"一次性写入 HCCL_INFO, 供用户结合硬件 runlog 定位错误来源.
    // 载体走现有日志系统 (前缀 [CcuMicrocodeOpt][optlog]), 触发条件跟随 OptimizeIfEnabled
    // (即优化本身开启时自动产出, 不新增环境变量). 仅在 originIndex.size() 与 output
    // 指令数一致时执行; 若不一致 (理论上不应发生) 则打 WARN 并跳过.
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
