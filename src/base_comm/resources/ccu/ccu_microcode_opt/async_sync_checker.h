/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef CCU_MICROCODE_OPT_ASYNC_SYNC_CHECKER_H
#define CCU_MICROCODE_OPT_ASYNC_SYNC_CHECKER_H

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "ccu_microcode_v1.h"

namespace hcomm {
namespace CcuOpt {

enum class AsyncKind : uint8_t {
    kNone   = 0,
    kLoad   = 1,
    kStore  = 2,
    kTrans  = 3,
    kReduce = 4,
};

const char *AsyncKindName(AsyncKind k);

// V2 指令是否属于"启发式 latency 建模"的异步类别 (对硬件而言写回时机不确定).
AsyncKind ClassifyAsyncV2(const CcuRep::CcuInstr &instr);
inline bool IsHeuristicAsyncV2(const CcuRep::CcuInstr &instr) {
    return ClassifyAsyncV2(instr) != AsyncKind::kNone;
}

struct AsyncSyncRisk {
    uint16_t  writerIdx;
    uint16_t  readerIdx;
    AsyncKind kind;
    uint16_t  writerSetCKEId; // 0 = writer 自己就没有 setCKEId (无法锚定, 严重信号)
};

class AsyncSyncChecker {
public:
    explicit AsyncSyncChecker(const std::vector<CcuRep::CcuInstr> &instrVec);

    uint32_t CheckAndAdjust(uint16_t writerIdx, uint16_t readerIdx,
                            uint32_t rawLatencyIfUnsynced);

    const std::vector<AsyncSyncRisk> &Risks() const { return risks_; }

    void LogRisks(const char *contextTag) const;

private:
    // 判定 (writerIdx, readerIdx) 之间是否存在能覆盖 setCKEId=x 的显式同步指令.
    bool IsCovered(uint16_t writerIdx, uint16_t readerIdx, uint16_t setCKEId) const;

    const std::vector<CcuRep::CcuInstr> &instrVec_;
    std::unordered_map<uint16_t, std::vector<uint16_t>> syncByCke_;
    std::vector<uint16_t> fenceIdx_;
    std::vector<AsyncSyncRisk> risks_;
    std::unordered_set<uint32_t> seen_;
};

} // namespace CcuOpt
} // namespace hcomm

#endif // CCU_MICROCODE_OPT_ASYNC_SYNC_CHECKER_H
