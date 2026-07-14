/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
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
