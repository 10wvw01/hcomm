/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef CCU_MICROCODE_OPT_LOOP_ANALYZER_H
#define CCU_MICROCODE_OPT_LOOP_ANALYZER_H

#include <cstdint>
#include <vector>

#include "ccu_microcode_v1.h"
#include "extract_operands.h"

namespace hcomm {
namespace CcuOpt {

struct LoopRegion {
    uint16_t startInstrIdx;   // microcode[] 中 body 起点下标 (相对当前 instrVec, 已减去 startInstrId)
    uint16_t endInstrIdx;     // half-open: [start, end); 由 Loop.endInstrId (闭区间, 末尾一条 body) + 1 得到
    uint16_t iterCountReg;    // LoopInstr.xmId (iterNum), 整段 body 视作隐式 use
    std::vector<uint16_t> referencedBy;  // 引用本 body 的 Loop/LoopGroup 指令下标列表
};

class LoopAnalyzer {
public:
    // instrVec: 优化器看到的指令序列;
    // startInstrId: 该序列对应的全局指令 id 起点 (用于把 LoopInstr.startInstrId / endInstrId
    //               这种"全局 id" 转换回 instrVec 中的相对下标).
    void Analyze(const std::vector<CcuRep::CcuInstr> &instrVec, uint16_t startInstrId);

    bool                IsInLoopBody(uint16_t instrIdx) const;
    const LoopRegion *  EnclosingLoop(uint16_t instrIdx) const; // 最多 1 个 (无嵌套)
    const std::vector<LoopRegion> & Regions() const { return regions_; }

    // Body 内被写的所有 Xn / MS / CKE
    std::vector<RegOperand> DefsIn(const LoopRegion &lp,
                                   const std::vector<CcuRep::CcuInstr> &instrVec) const;
    std::vector<RegOperand> UsesIn(const LoopRegion &lp,
                                   const std::vector<CcuRep::CcuInstr> &instrVec) const;

private:
    std::vector<LoopRegion> regions_;
    std::vector<int32_t>    enclosingLoopIdx_; // [instrIdx] -> loopRegion 下标, -1 表示不在 body
};

} // namespace CcuOpt
} // namespace hcomm

#endif // CCU_MICROCODE_OPT_LOOP_ANALYZER_H
