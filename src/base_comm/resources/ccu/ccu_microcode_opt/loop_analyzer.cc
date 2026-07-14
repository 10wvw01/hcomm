/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "loop_analyzer.h"

#include "config/barrier_config.h"

namespace hcomm {
namespace CcuOpt {

void LoopAnalyzer::Analyze(const std::vector<CcuRep::CcuInstr> &instrVec, uint16_t startInstrId)
{
    using namespace InstrCodeV2;
    regions_.clear();
    enclosingLoopIdx_.assign(instrVec.size(), -1);

    for (uint16_t i = 0; i < instrVec.size(); ++i) {
        const auto &instr = instrVec[i];
        if (instr.header.type != CTRL_TYPE) continue;
        if (instr.header.code != LOOP_CODE) continue;

        // LoopInstr.startInstrId / endInstrId 是"全局指令 id" (endInstrId 为闭区间, 指向 body 最后一条),
        // 减去 startInstrId 得相对下标, 并把 end 转成半开区间以便 [start, end) 遍历.
        int32_t gStart = static_cast<int32_t>(instr.v2.loop.startInstrId) - static_cast<int32_t>(startInstrId);
        int32_t gEnd   = static_cast<int32_t>(instr.v2.loop.endInstrId)   - static_cast<int32_t>(startInstrId) + 1;
        if (gStart < 0 || gEnd <= gStart) continue;
        if (static_cast<size_t>(gEnd) > instrVec.size()) continue;

        // 复用 (合并) 已有 region: 多条 Loop 引用同一段 body
        int32_t hit = -1;
        for (size_t r = 0; r < regions_.size(); ++r) {
            if (regions_[r].startInstrIdx == static_cast<uint16_t>(gStart)
                && regions_[r].endInstrIdx == static_cast<uint16_t>(gEnd)) {
                hit = static_cast<int32_t>(r);
                break;
            }
        }
        if (hit < 0) {
            LoopRegion lp{};
            lp.startInstrIdx = static_cast<uint16_t>(gStart);
            lp.endInstrIdx   = static_cast<uint16_t>(gEnd);
            lp.iterCountReg  = instr.v2.loop.xmId;
            lp.referencedBy.push_back(i);
            regions_.push_back(std::move(lp));
            hit = static_cast<int32_t>(regions_.size()) - 1;
        } else {
            regions_[hit].referencedBy.push_back(i);
        }
    }

    // LoopGroup 包含的 Loop 已经各自作为 LoopInstr 出现, 这里无需额外处理.
    // (LoopGroup 自身仍由 IsAlwaysBarrierV2 视作屏障)

    for (size_t r = 0; r < regions_.size(); ++r) {
        const auto &lp = regions_[r];
        for (uint16_t i = lp.startInstrIdx; i < lp.endInstrIdx && i < instrVec.size(); ++i) {
            enclosingLoopIdx_[i] = static_cast<int32_t>(r);
        }
    }
}

bool LoopAnalyzer::IsInLoopBody(uint16_t instrIdx) const
{
    return instrIdx < enclosingLoopIdx_.size() && enclosingLoopIdx_[instrIdx] >= 0;
}

const LoopRegion *LoopAnalyzer::EnclosingLoop(uint16_t instrIdx) const
{
    if (instrIdx >= enclosingLoopIdx_.size()) return nullptr;
    int32_t r = enclosingLoopIdx_[instrIdx];
    if (r < 0) return nullptr;
    return &regions_[static_cast<size_t>(r)];
}

std::vector<RegOperand> LoopAnalyzer::DefsIn(const LoopRegion &lp,
                                             const std::vector<CcuRep::CcuInstr> &instrVec) const
{
    std::vector<RegOperand> out;
    for (uint16_t i = lp.startInstrIdx; i < lp.endInstrIdx && i < instrVec.size(); ++i) {
        auto ops = ExtractOperandsV2(instrVec[i]);
        for (const auto &op : ops) {
            if (op.isDef) out.push_back(op);
        }
    }
    return out;
}

std::vector<RegOperand> LoopAnalyzer::UsesIn(const LoopRegion &lp,
                                             const std::vector<CcuRep::CcuInstr> &instrVec) const
{
    std::vector<RegOperand> out;
    for (uint16_t i = lp.startInstrIdx; i < lp.endInstrIdx && i < instrVec.size(); ++i) {
        auto ops = ExtractOperandsV2(instrVec[i]);
        for (const auto &op : ops) {
            if (!op.isDef) out.push_back(op);
        }
    }
    return out;
}

} // namespace CcuOpt
} // namespace hcomm
