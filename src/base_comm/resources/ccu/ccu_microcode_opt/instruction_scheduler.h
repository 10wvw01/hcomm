/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: Pass 1 — Instruction scheduler (DAG + List Scheduling) for V2 microcode.
 *
 * 在 microcode 序列上按 basic block (屏障切分) 做依赖图 + 关键路径优先调度,
 * 在满足 RAW latency 约束下消除 pipeline bubble (优先用其它指令填洞,
 * 实在填不上才插 NOP). 详细算法见设计稿 §3.
 */

#ifndef CCU_MICROCODE_OPT_INSTRUCTION_SCHEDULER_H
#define CCU_MICROCODE_OPT_INSTRUCTION_SCHEDULER_H

#include <cstdint>
#include <vector>

#include "ccu_instr_info_v1.h"
#include "config/raw_latency_config.h"
#include "extract_operands.h"

namespace hcomm {
namespace CcuOpt {

struct SchedulerStats {
    uint32_t nopRemoved     = 0;  // 输入序列里被剥离的 NOP 数 (设计稿 §3.6)
    uint32_t nopInserted    = 0;  // 调度过程因 latency 阻塞而新插入的 NOP 数
    uint32_t instrReordered = 0;  // 与输入顺序不同的真实指令数 (粗略指标)
    uint32_t basicBlocks    = 0;  // 屏障切分得到的 BB 个数

    // dfx / opt_log 支持字段 (设计稿 opt_log §): 用于让用户结合硬件 runlog 反查错误来源.
    //
    // originIndex: 长度 == 输出 instrVec 大小; originIndex[i] 表示"调度后第 i 条指令"
    //   对应"输入 instrVec 的本地下标 (未叠加 startInstrId)". 值 = -1 表示这条是调度器
    //   新插入的填充 NOP, 输入序列里没有对应源. RegisterReallocator 不改指令顺序,
    //   因此 Pass2 直接透传本字段.
    //
    // strippedNopIndices: O2 阶段 1 剥离掉的输入 NOP 的本地下标. 用户在 opt_log 里看到
    //   "自己写的一个 Nop 消失了"时可通过这里对回原下标 (O1 不剥离, 恒为空).
    std::vector<int32_t>  originIndex{};
    std::vector<uint16_t> strippedNopIndices{};
};

// 指令调度算法档位.
//  * O2: 基于 DAG + List Scheduling 的重排, 会跨 BB 内部按关键路径优先重排 + 填洞 + 剥离
//        冗余 NOP. 收益高但代码路径复杂 (当前默认).
//  * O1: 保险档, 完全不重排 / 不剥离, 只在扫描过程中检测 RAW 冲突, 在写后读满足前
//        沿原序补足 NOP. 用作 O2 出问题时的兜底回退, 也用于调试对比.
enum class SchedLevel : uint8_t {
    O1 = 1,
    O2 = 2,
};

struct InstructionSchedulerOptions {
    RawLatencyConfig latencyCfg{};
    // 调度档位, 默认 O2 (与旧行为一致).
    SchedLevel level = SchedLevel::O2;
    // V2 有独立 Nop 指令 (LOAD_TYPE, code 0x9), 直接以此识别 NOP 占位.
    // reserveXnId 保留为未来扩展 (例如识别形如 LoadImdToX(reserveXn, 0) 的隐式占位),
    // 当前仅用于 MakeNop 时选择占位寄存器 (Nop 结构体不带 xnId, 此参数暂时保留占位).
    uint16_t reserveXnId = UINT16_MAX;
};

class InstructionScheduler {
public:
    explicit InstructionScheduler(InstructionSchedulerOptions opts = {}) : opts_(opts) {}

    // 输入: 原始 CcuInstrInfo (V2 microcode).
    // 输出: 优化后 CcuInstrInfo (instrVec 已重排 + NOP 已最小化).
    //
    // 重要: instrCount / startInstrId / missionStartInstrId 等字段会按调度结果重新计算;
    // 但 missionStartInstrId 跟随调度后的真实下标做修正比较复杂, 当前实现要求 missionStartInstrId
    // 不在任何被打散的 BB 内部 (它通常由 CommonProcess 之后产生, 而 CommonProcess 中的 SetCKE
    // 已被列为屏障, 因此 mission 段起点会被强行保留).
    CcuRep::CcuInstrInfo Schedule(const CcuRep::CcuInstrInfo &input);

    const SchedulerStats &Stats() const { return stats_; }

private:
    InstructionSchedulerOptions opts_;
    SchedulerStats              stats_{};

    // 判断一条指令是否为 V2 显式 Nop (LOAD_TYPE + NOP_CODE 0x9).
    bool IsNopPlaceholder(const CcuRep::CcuInstr &instr) const;
    // 判断这条 NOP 是否为 JumpLabel (不能被剥离).
    // 当前启发式: 序列中存在任何 Jmp 指令时, 保守地保留所有 NOP placeholder.
    bool ShouldKeepNopAsLabel(const CcuRep::CcuInstr &instr,
                              const std::vector<CcuRep::CcuInstr> &instrVec) const;

    // O2 (DAG + List Scheduling) 实现, 现有算法主体.
    CcuRep::CcuInstrInfo ScheduleO2(const CcuRep::CcuInstrInfo &input);
    // O1 (保险档) 实现: 仅顺序扫描 + 在写后读不满足 latency 时补 NOP.
    CcuRep::CcuInstrInfo ScheduleO1(const CcuRep::CcuInstrInfo &input);
};

} // namespace CcuOpt
} // namespace hcomm

#endif // CCU_MICROCODE_OPT_INSTRUCTION_SCHEDULER_H
