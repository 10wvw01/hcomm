/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: Async-instruction explicit-sync checker for CCU V2 microcode backend optimizer.
 *
 * 背景 (设计稿 §3.2 与 raw_latency_config.h):
 *   Load / Store / Trans / Reduce 这几类指令会异步移交外部硬件处理, 其真正写回时机不确定.
 *   当前后端优化用 RawLatencyConfig 中的 (loadLatency=300, storeLatency=300, transLatency=10000,
 *   reduceLatency=10000) 做启发式 latency 建模 — 值只是"经验保守估计", 若硬件比启发值更慢
 *   就会读到脏数据.
 *
 * 唯一可靠的做法是显式同步:
 *   * 异步生产者 A 带 setCKEId=X (X ≠ 0) → A 完成后置对应 CKE bit;
 *   * 消费者 B 之前存在一条 SetCKE / ClearCKE 带 waitCKEId=X, 或存在一条 Fence (全 pipeline
 *     排空), 硬件保证 A 一定完成才执行 B.
 *
 * 本 checker 沿输入 microcode 序列, 对每条 RAW 边 (writer -> reader):
 *   * writer 属于启发式 async 类别且 (writer, reader) 之间无覆盖它的显式同步  → 收集为"风险",
 *     调度器仍按启发式 latency 补 NOP (保守但不安全 — 会经 HCCL_WARNING 提醒调用方补同步);
 *   * writer 已被显式同步覆盖  → 该边有效 latency 视为 0, 调度器无需为其补 NOP.
 *     (因为同步指令本身会阻塞硬件保证 A 完成, NOP 反而是浪费.)
 *   * writer 不属于启发式 async 类别 → 不参与检查, 原样返回 raw latency.
 *
 * 使用姿势 (在 InstructionScheduler 内部):
 *   AsyncSyncChecker checker(sequence);         // sequence 为 kept (O2) 或 origVec (O1)
 *   for each RAW edge (writerIdx -> readerIdx):
 *       uint32_t effLat = checker.CheckAndAdjust(writerIdx, readerIdx, rawLat);
 *       addEdge(writer, reader, effLat);
 *   checker.LogRisks("InstructionScheduler[O2]");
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

// 与 RawLatencyConfig 中的 loadLatency / storeLatency / transLatency / reduceLatency 一一对应.
// 若指令不属于任何一种启发式类别, 返回 kNone (opLatency / ctrlLatency 是确定型, 不参与检查).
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

// 一条"缺失显式同步"的高风险 RAW 边. writerIdx / readerIdx 是在被检查序列
// (AsyncSyncChecker 构造入参的那个 instrVec) 中的下标.
struct AsyncSyncRisk {
    uint16_t  writerIdx;
    uint16_t  readerIdx;
    AsyncKind kind;
    uint16_t  writerSetCKEId; // 0 = writer 自己就没有 setCKEId (无法锚定, 严重信号)
};

class AsyncSyncChecker {
public:
    explicit AsyncSyncChecker(const std::vector<CcuRep::CcuInstr> &instrVec);

    // 若 writer 属于启发式 async 且 (writer, reader) 之间没有能覆盖它的显式同步:
    //   * 按 (writerIdx, readerIdx) 去重收集一次风险;
    //   * 返回 rawLatencyIfUnsynced (让调度器仍按启发式补 NOP, 保守但不改变原有安全语义).
    // 若已被显式同步覆盖 → 返回 0 (调度器无需为该边守 pipeline; 硬件同步会阻塞保证一致).
    // 若 writer 不属于启发式 async → 原样返回 rawLatencyIfUnsynced.
    uint32_t CheckAndAdjust(uint16_t writerIdx, uint16_t readerIdx,
                            uint32_t rawLatencyIfUnsynced);

    const std::vector<AsyncSyncRisk> &Risks() const { return risks_; }

    // 若 Risks() 非空, 通过 HCCL_WARNING 打印一段带上下文标签的摘要 (最多列出前 8 条),
    // 帮助定位缺失同步的具体指令. 若 Risks() 为空, 不输出.
    void LogRisks(const char *contextTag) const;

private:
    // 判定 (writerIdx, readerIdx) 之间是否存在能覆盖 setCKEId=x 的显式同步指令.
    bool IsCovered(uint16_t writerIdx, uint16_t readerIdx, uint16_t setCKEId) const;

    const std::vector<CcuRep::CcuInstr> &instrVec_;
    // syncByCke_[x] = 升序位置数组: 该位置的指令等待 CKE bit x (来自 SetCKE / ClearCKE
    // 的 waitCKEId). x = 0 不进入表 (0 表示"未使用").
    std::unordered_map<uint16_t, std::vector<uint16_t>> syncByCke_;
    // fenceIdx_ = 升序 Fence 位置数组 (Fence 覆盖所有 CKE bit).
    std::vector<uint16_t> fenceIdx_;
    std::vector<AsyncSyncRisk> risks_;
    // 去重键 = (writerIdx << 16) | readerIdx.
    std::unordered_set<uint32_t> seen_;
};

} // namespace CcuOpt
} // namespace hcomm

#endif // CCU_MICROCODE_OPT_ASYNC_SYNC_CHECKER_H
