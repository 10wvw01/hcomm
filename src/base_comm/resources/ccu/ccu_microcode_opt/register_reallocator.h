/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: Pass 2 — Register reallocator (Xn Bank conflict avoidance) for V2 microcode.
 *
 * 算法: 建干涉图 (仅同指令 Bank 约束) -> 贪心着色 -> 回填. 详见设计稿 §4.
 *
 * 首版策略 (与 AskQuestion 决议一致):
 *   - 只对 Xn 寄存器做 Bank 重映射, MS / CKE 完全跳过 (V2 已无 GSA).
 *   - "同一指令任意两 Xn 操作数 不同 Bank" 的保守规则 (§4.2.5 选项 1).
 *   - 跨指令活跃的寄存器不会互相 Bank Conflict, 因此不建 liveness 干涉边;
 *     "两 vReg 不共享同一物理 Xn" 由 bankPool 分配时 erase-and-forget 天然保证.
 *   - Pinned reg 由调用方通过 PinnedRegProvider 注入 (固定颜色 = 原 Bank).
 *   - 可用 Xn 编号段由 AllocatedRegRange 注入.
 *   - 当 allocRange 内某 Bank 池子空 / 着色失败时, 退化为不重命名该 vReg (统计为 fallback).
 *
 * Half-Bank 约束 (新增, 见设计稿 §4.2.6):
 *   - 硬件一个 cycle 只能同时访问 low-half (bank 0-7) 或 high-half (bank 8-15).
 *     若一条指令同时使用两 half 的 Xn 操作数, 也会造成 bank 冲突.
 *   - 由于同指令 vReg 必须同 half, 通过 Union-Find 把"同指令出现过"传递闭包
 *     成若干等价类 (half-group), 每个类整体只能落在一个 half.
 *   - Pinned vReg 固定其类的 half; 无 pinned 的自由类按 bankPool 两 half 剩余
 *     容量贪心 (类 size 从大到小) 分配, 尽量均衡不挤占大类.
 *   - 若一个类内同时含有 low/high 两 half 的 pinned (输入本身就冲突), 记录
 *     halfBankConflicts, 该类退化为不施加 half 约束 (仍保留旧的同 bank 规则).
 */

#ifndef CCU_MICROCODE_OPT_REGISTER_REALLOCATOR_H
#define CCU_MICROCODE_OPT_REGISTER_REALLOCATOR_H

#include <cstdint>
#include <memory>
#include <set>
#include <unordered_map>
#include <vector>

#include "ccu_instr_info_v1.h"
#include "extract_operands.h"

namespace hcomm {
namespace CcuOpt {

struct PinnedReg {
    RegType  type;
    uint16_t regId;
    const char *origin{nullptr}; // 仅日志用
};

class PinnedRegProvider {
public:
    virtual ~PinnedRegProvider() = default;
    virtual std::vector<PinnedReg> CollectPinnedRegs() const = 0;
};

struct AllocatedRegRange {
    RegType  type;
    uint16_t baseId;
    uint16_t count;
};

struct ReallocatorStats {
    uint32_t xnVariables       = 0; // 出现过的 Xn vReg 数
    uint32_t xnRemapped        = 0; // 被重命名的 Xn 数
    uint32_t bankConflicts     = 0; // 着色阶段的"退化路径"命中次数 (同 bank 约束)
    uint32_t fallbackNoRemap   = 0; // 池子空 -> 退化保留原编号的次数
    uint32_t halfBankConflicts = 0; // 输入即含跨 half pinned 的等价类数 (硬件层无解)
};

class RegisterReallocator {
public:
    void SetPinnedRegs(std::vector<PinnedReg> pinned) { pinned_ = std::move(pinned); }
    void SetAllocatedRanges(std::vector<AllocatedRegRange> ranges) { ranges_ = std::move(ranges); }

    CcuRep::CcuInstrInfo Reallocate(const CcuRep::CcuInstrInfo &input);

    const ReallocatorStats &Stats() const { return stats_; }

private:
    std::vector<PinnedReg>         pinned_;
    std::vector<AllocatedRegRange> ranges_;
    ReallocatorStats               stats_{};
};

} // namespace CcuOpt
} // namespace hcomm

#endif // CCU_MICROCODE_OPT_REGISTER_REALLOCATOR_H
