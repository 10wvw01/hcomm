/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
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
    uint32_t nopRemoved     = 0;  // 输入序列里被剥离的 NOP 数
    uint32_t nopInserted    = 0;  // 调度过程因 latency 阻塞而新插入的 NOP 数
    uint32_t instrReordered = 0;  // 与输入顺序不同的真实指令数 (粗略指标)
    uint32_t basicBlocks    = 0;  // 屏障切分得到的 BB 个数

    // originIndex[i] = 调度后第 i 条指令对应的输入本地下标; -1 表示新插入的填充 NOP.
    // strippedNopIndices = O2 阶段被剥离的输入 NOP 的本地下标 (O1 不剥离, 恒为空).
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
    uint16_t reserveXnId = UINT16_MAX;
};

class InstructionScheduler {
public:
    explicit InstructionScheduler(InstructionSchedulerOptions opts = {}) : opts_(opts) {}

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
