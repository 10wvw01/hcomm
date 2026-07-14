/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: Operand extraction utilities for CCU V2 microcode backend optimizer.
 *
 * 给定一条 V2 microcode, 返回它的读 / 写寄存器列表. 这是依赖分析 + 寄存器重分配
 * 的共同基础, 设计稿 §3.2 / §6 / §7.
 *
 * 说明: V2 中已无独立 GSA 寄存器 (地址由 Xn 承载), 因此 RegType 只保留 XN / MS / CKE.
 */

#ifndef CCU_MICROCODE_OPT_EXTRACT_OPERANDS_H
#define CCU_MICROCODE_OPT_EXTRACT_OPERANDS_H

#include <cstdint>
#include <vector>

#include "ccu_microcode_v1.h"

namespace hcomm {
namespace CcuOpt {

enum class RegType : uint8_t {
    XN  = 0,  // 64-bit 标量寄存器, 8 路 Bank, 主要优化对象
    MS  = 1,  // Memory Scratchpad
    CKE = 2,  // Completion / Kick Event
};

struct RegOperand {
    RegType  type;
    uint16_t regId;
    bool     isDef;  // true = write, false = read

    bool operator==(const RegOperand &o) const
    {
        return type == o.type && regId == o.regId && isDef == o.isDef;
    }
};

// 提取 V2 microcode 一条指令的所有寄存器操作数 (含读写角色).
// 对于未识别的 (type, code), 返回空集合 (调度器侧会保守把它视作"无依赖"的指令,
// 配合 barrier 表把这类指令默认按屏障处理).
std::vector<RegOperand> ExtractOperandsV2(const CcuRep::CcuInstr &instr);

} // namespace CcuOpt
} // namespace hcomm

#endif // CCU_MICROCODE_OPT_EXTRACT_OPERANDS_H
