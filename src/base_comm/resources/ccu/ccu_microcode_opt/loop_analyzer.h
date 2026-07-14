/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: Loop region analyzer for CCU V2 microcode backend optimizer.
 *
 * 识别 microcode 中 LoopInstr / LoopGroupInstr 引用的 body 区间, 并提供:
 *  - IsInLoopBody / EnclosingLoop  (供调度器判断屏障)
 *  - LiveAcrossIter (设计稿 §4.4.3) 信息  (供寄存器重分配做活跃区间修正)
 *
 * A6 硬件不支持 loop 嵌套, 所有 loop region 互不相交 (设计稿 §4.4.1).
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
