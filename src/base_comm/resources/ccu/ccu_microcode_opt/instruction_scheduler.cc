/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "instruction_scheduler.h"

#include <algorithm>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

#include "securec.h"

#include "ccu_log.h"

#include "async_sync_checker.h"
#include "config/barrier_config.h"
#include "loop_analyzer.h"

namespace hcomm {
namespace CcuOpt {

namespace {

inline uint32_t RegKey(const RegOperand &op)
{
    return (static_cast<uint32_t>(op.type) << 16) | static_cast<uint32_t>(op.regId);  // 左移16位
}

inline CcuRep::CcuInstr MakeNop()
{
    CcuRep::CcuInstr ni{};
    (void)memset_s(&ni, sizeof(ni), 0, sizeof(ni));
    ni.header = CcuRep::InstrHeader(InstrCodeV2::LOAD_TYPE, InstrCodeV2::NOP_CODE);
    return ni;
}

struct SchedNode {
    uint16_t origIdx;     // 在 "kept" 序列 (剥离 NOP 后) 中的下标
    bool     isBarrier;
    std::vector<RegOperand> defs;
    std::vector<RegOperand> uses;
    std::vector<uint16_t>   preds;  // 入边来源节点下标 (在 kept 序列内)
    std::vector<uint16_t>   succs;
    std::vector<uint32_t>   predLatencies;
    std::vector<uint32_t>   predPriorityLatencies;
    int64_t   cpl    = 0;   // critical path length (反向最长加权路径, 用 predPriorityLatencies)
    int64_t   sched  = -1;  // 已调度的 cycle, -1 = 未调度
    uint16_t  inDeg  = 0;
};

} // namespace

bool InstructionScheduler::IsNopPlaceholder(const CcuRep::CcuInstr &instr) const
{
    return instr.header.type == InstrCodeV2::LOAD_TYPE
        && instr.header.code == InstrCodeV2::NOP_CODE;
}

bool InstructionScheduler::ShouldKeepNopAsLabel(const CcuRep::CcuInstr &instr,
                                                const std::vector<CcuRep::CcuInstr> &instrVec) const
{
    if (!IsNopPlaceholder(instr)) return false;
    for (const auto &cur : instrVec) {
        if (cur.header.type == InstrCodeV2::CTRL_TYPE
            && cur.header.code == InstrCodeV2::JMP_CODE) {
            return true;
        }
    }
    return false;
}

CcuRep::CcuInstrInfo InstructionScheduler::Schedule(const CcuRep::CcuInstrInfo &input)
{
    if (opts_.level == SchedLevel::O1) {
        return ScheduleO1(input);
    }
    return ScheduleO2(input);
}

CcuRep::CcuInstrInfo InstructionScheduler::ScheduleO2(const CcuRep::CcuInstrInfo &input)
{
    using namespace InstrCodeV2;
    stats_ = {};

    const auto &origVec = input.instrVec;
    const uint16_t startId = input.startInstrId;

    // 剥离纯 NOP 占位 (保留 JumpLabel), 记录原始下标
    std::vector<CcuRep::CcuInstr> kept;
    std::vector<uint16_t>         keptOrigIdx;          // 在原 instrVec 中的下标
    std::vector<bool>             keptIsLabel;          // true = NOP 但被识别为 label, 不可重排
    kept.reserve(origVec.size());
    keptOrigIdx.reserve(origVec.size());
    keptIsLabel.reserve(origVec.size());

    for (uint16_t i = 0; i < origVec.size(); ++i) {
        const auto &ins = origVec[i];
        if (IsNopPlaceholder(ins)) {
            if (ShouldKeepNopAsLabel(ins, origVec)) {
                kept.push_back(ins);
                keptOrigIdx.push_back(i);
                keptIsLabel.push_back(true);
            } else {
                stats_.nopRemoved++;
                // 记录被剥离的输入 NOP 原始下标, 用户在 opt_log 中比对时可查回.
                stats_.strippedNopIndices.push_back(i);
            }
        } else {
            kept.push_back(ins);
            keptOrigIdx.push_back(i);
            keptIsLabel.push_back(false);
        }
    }

    // 标记屏障
    std::vector<bool> isBarrier(kept.size(), false);
    for (size_t i = 0; i < kept.size(); ++i) {
        if (keptIsLabel[i]) {
            isBarrier[i] = true; // JumpLabel 不可重排
            continue;
        }
        if (IsSchedulingBarrierV2(kept[i])) {
            isBarrier[i] = true;
        }
    }

    // Loop body 边界"缝" + body 归属打标
    std::vector<bool>    seamBefore(kept.size() + 1, false);
    std::vector<int32_t> keptBodyId(kept.size(), -1);
    std::vector<int32_t> origToKept(origVec.size(), -1);
    for (uint16_t k = 0; k < kept.size(); ++k) {
        origToKept[keptOrigIdx[k]] = static_cast<int32_t>(k);
    }
    LoopAnalyzer analyzer;
    analyzer.Analyze(origVec, startId);
    const auto &regions = analyzer.Regions();
    for (size_t r = 0; r < regions.size(); ++r) {
        const auto &lp = regions[r];
        // body 在 orig 中的第一条 kept 位置
        int32_t firstKept = -1;
        for (uint16_t o = lp.startInstrIdx; o < lp.endInstrIdx && o < origVec.size(); ++o) {
            if (origToKept[o] >= 0) { firstKept = origToKept[o]; break; }
        }
        if (firstKept < 0) continue; // body 完全被剥离 (极端场景)
        seamBefore[firstKept] = true;

        // body 结束后第一条非 body 的 kept 位置 (即 kept 中 body 的"exclusive end")
        int32_t afterBodyKept = static_cast<int32_t>(kept.size());
        for (uint16_t o = lp.endInstrIdx; o < origVec.size(); ++o) {
            if (origToKept[o] >= 0) { afterBodyKept = origToKept[o]; break; }
        }
        if (afterBodyKept <= static_cast<int32_t>(kept.size())) {
            seamBefore[afterBodyKept] = true;
        }

        // 打 body 归属: kept 中落在 body 内的每一条都标为 r.
        for (uint16_t o = lp.startInstrIdx; o < lp.endInstrIdx && o < origVec.size(); ++o) {
            if (origToKept[o] >= 0) {
                keptBodyId[origToKept[o]] = static_cast<int32_t>(r);
            }
        }
    }

    // 构建 DAG (跨屏障维护 lastWriter / lastReaders)
    const size_t N = kept.size();
    std::vector<SchedNode> nodes(N);
    for (size_t i = 0; i < N; ++i) {
        nodes[i].origIdx   = static_cast<uint16_t>(i);
        nodes[i].isBarrier = isBarrier[i];
        auto ops = ExtractOperandsV2(kept[i]);
        for (const auto &op : ops) {
            if (op.isDef) nodes[i].defs.push_back(op);
            else          nodes[i].uses.push_back(op);
        }
    }

    std::unordered_map<uint32_t, uint16_t> lastWriter;
    std::unordered_map<uint32_t, std::vector<uint16_t>> lastReaders;
    AsyncSyncChecker asyncChecker(kept);

    // 建/合并一条边. 默认 priorityLat == latency (即普通边: WAR / WAW / 屏障保序 / 非 async RAW).
    auto addEdge = [&](uint16_t from, uint16_t to, uint32_t latency) {
        if (from == to) return;
        // 去重: 同一对 (from, to) 多次出现取最大 latency (两份都取 max)
        for (size_t k = 0; k < nodes[to].preds.size(); ++k) {
            if (nodes[to].preds[k] == from) {
                if (nodes[to].predLatencies[k] < latency) {
                    nodes[to].predLatencies[k] = latency;
                }
                if (nodes[to].predPriorityLatencies[k] < latency) {
                    nodes[to].predPriorityLatencies[k] = latency;
                }
                return;
            }
        }
        nodes[to].preds.push_back(from);
        nodes[to].predLatencies.push_back(latency);
        nodes[to].predPriorityLatencies.push_back(latency);
        nodes[from].succs.push_back(to);
    };

    // 单独提升 (from, to) 边的 predPriorityLatencies. 前置: 该边必须已由 addEdge 建立.
    // 用于给"已被显式同步覆盖的 async RAW 边"保留 wall-clock CPL 优先级
    auto bumpPredPriorityLatency = [&](uint16_t from, uint16_t to, uint32_t priorityLat) {
        if (from == to) return;
        for (size_t k = 0; k < nodes[to].preds.size(); ++k) {
            if (nodes[to].preds[k] == from) {
                if (nodes[to].predPriorityLatencies[k] < priorityLat) {
                    nodes[to].predPriorityLatencies[k] = priorityLat;
                }
                return;
            }
        }
    };

    for (uint16_t i = 0; i < N; ++i) {
        for (const auto &u : nodes[i].uses) {
            uint32_t k = RegKey(u);
            auto it = lastWriter.find(k);
            if (it != lastWriter.end()) {
                uint32_t rawLat = GetRawLatencyV2(kept[it->second], opts_.latencyCfg);
                uint32_t effLat = asyncChecker.CheckAndAdjust(it->second, i, rawLat);
                addEdge(it->second, i, effLat);
                bumpPredPriorityLatency(it->second, i, rawLat);
            }
            lastReaders[k].push_back(i);
        }
        for (const auto &d : nodes[i].defs) {
            uint32_t k = RegKey(d);
            // WAR: 之前的 reader -> 当前 def
            auto rIt = lastReaders.find(k);
            if (rIt != lastReaders.end()) {
                for (uint16_t r : rIt->second) {
                    addEdge(r, i, 0);
                }
                rIt->second.clear();
            }
            // WAW: 之前的 writer -> 当前 def
            auto wIt = lastWriter.find(k);
            if (wIt != lastWriter.end()) {
                addEdge(wIt->second, i, 0);
            }
            lastWriter[k] = i;
        }
    }

    asyncChecker.LogRisks("InstructionScheduler[O2]");

    // 屏障保序: 给相邻的两条屏障之间加一条隐式序边.
    int32_t prevBarrier = -1;
    for (uint16_t i = 0; i < N; ++i) {
        if (!isBarrier[i]) continue;
        if (prevBarrier >= 0) {
            addEdge(static_cast<uint16_t>(prevBarrier), i, 0);
        }
        prevBarrier = i;
    }
    // 屏障与其相邻 BB 的指令: 之前 BB 的指令都必须在屏障之前发射, 之后 BB 的指令在屏障之后.
    int32_t curBarrier = -1;
    for (uint16_t i = 0; i < N; ++i) {
        if (isBarrier[i]) {
            curBarrier = i;
            continue;
        }
        if (curBarrier >= 0) {
            addEdge(static_cast<uint16_t>(curBarrier), i, 0);
        }
    }
    // 之前 BB 的指令必须在下一个屏障之前发射: 用反向扫描
    int32_t nextBarrier = -1;
    for (int32_t i = static_cast<int32_t>(N) - 1; i >= 0; --i) {
        if (isBarrier[i]) {
            nextBarrier = i;
            continue;
        }
        if (nextBarrier >= 0) {
            addEdge(static_cast<uint16_t>(i), static_cast<uint16_t>(nextBarrier), 0);
        }
    }

    // 计算反向关键路径 (CPL)
    for (uint16_t i = 0; i < N; ++i) {
        nodes[i].inDeg = static_cast<uint16_t>(nodes[i].preds.size());
    }
    // 反向关键路径: 用 predPriorityLatencies (wall-clock 语义), 而非物理 pipeline阻塞的 predLatencies. 
    for (int32_t i = static_cast<int32_t>(N) - 1; i >= 0; --i) {
        int64_t maxSuccCpl = 0;
        for (uint16_t s : nodes[i].succs) {
            uint32_t lat = 0;
            for (size_t k = 0; k < nodes[s].preds.size(); ++k) {
                if (nodes[s].preds[k] == i) { lat = nodes[s].predPriorityLatencies[k]; break; }
            }
            int64_t cand = nodes[s].cpl + static_cast<int64_t>(lat);
            if (cand > maxSuccCpl) maxSuccCpl = cand;
        }
        nodes[i].cpl = maxSuccCpl;
    }

    // List Scheduling
    std::vector<CcuRep::CcuInstr> outVec;
    outVec.reserve(N + 8);  // 额外准备8个元素
    // 与 outVec 对齐, 记录每条输出的 body_id (-1 表示不在任何 body 内).
    std::vector<int32_t> outBodyId;
    outBodyId.reserve(N + 8);  // 额外准备8个元素
    // kept 下标 -> 在 outVec 中的最终位置 (barrier 定位 / mission 修正用).
    std::vector<int32_t> keptToOut(N, -1);
    int64_t cycle = 0;

    auto canIssue = [&](uint16_t v) -> bool {
        if (nodes[v].sched != -1) return false;
        if (nodes[v].inDeg != 0)  return false;
        for (size_t k = 0; k < nodes[v].preds.size(); ++k) {
            uint16_t p = nodes[v].preds[k];
            uint32_t lat = nodes[v].predLatencies[k];
            if (lat == 0) continue;
            if (nodes[p].sched < 0) return false;
            if (cycle - nodes[p].sched < static_cast<int64_t>(lat)) return false;
        }
        return true;
    };

    auto issue = [&](uint16_t v) {
        nodes[v].sched = cycle;
        keptToOut[v]   = static_cast<int32_t>(outVec.size());
        outVec.push_back(kept[v]);
        outBodyId.push_back(keptBodyId[v]);
        // opt_log 映射: 输出位置 -> 原始 input 本地下标 (keptOrigIdx 已记录 kept -> input).
        stats_.originIndex.push_back(static_cast<int32_t>(keptOrigIdx[v]));
        cycle++;
        for (uint16_t s : nodes[v].succs) {
            nodes[s].inDeg--;
        }
    };

    // 插入 latency 填充 NOP, 并把它归属到当前上下文所在的 body (若有).
    auto insertNop = [&](int32_t bodyId) {
        outVec.push_back(MakeNop());
        outBodyId.push_back(bodyId);
        // 新插入的 NOP 在输入序列中无对应源, 用 -1 标记以便 opt_log 呈现为 NEW.
        stats_.originIndex.push_back(-1);
        stats_.nopInserted++;
        cycle++;
    };

    // 找到当前非屏障 BB 段的右端: 遇到 barrier 或 seamBefore 即停 (段内不含 barrier).
    auto findBbEnd = [&](size_t start) -> size_t {
        size_t e = start + 1;
        while (e < N && !isBarrier[e] && !seamBefore[e]) e++;
        return e;
    };

    size_t i = 0;
    while (i < N) {
        if (isBarrier[i]) {
            size_t fillLo = i;
            while (fillLo > 0) {
                if (isBarrier[fillLo - 1]) break;
                if (seamBefore[fillLo])    break;
                fillLo--;
            }
            while (true) {
                if (canIssue(static_cast<uint16_t>(i))) break;
                if (nodes[i].inDeg != 0) {
                    std::ostringstream oss;
                    oss << "unscheduled preds of barrier kept[" << i << "]:";
                    for (size_t k = 0; k < nodes[i].preds.size(); ++k) {
                        uint16_t p = nodes[i].preds[k];
                        if (nodes[p].sched < 0) {
                            oss << " " << p;
                        }
                    }
                    HCCL_ERROR("[InstructionScheduler][%s] invariant violated: "
                        "barrier kept[%u] has inDeg=%u at issue time (fillLo=%zu, cycle=%lld). "
                        "This indicates a DAG-construction or BB-scheduling bug. %s",
                        __func__,
                        static_cast<unsigned>(i),
                        static_cast<unsigned>(nodes[i].inDeg),
                        fillLo,
                        static_cast<long long>(cycle),
                        oss.str().c_str());
                    throw std::runtime_error(
                        "InstructionScheduler: barrier reached with unfulfilled topological "
                        "predecessors; see HCCL_ERROR above for details.");
                }
                // inDeg == 0 且 canIssue == false: 纯 latency 未满足, 插 NOP 消耗 cycle.
                // NOP 归属与 barrier 相同 (barrier 的 body_id 决定它在 body 内外).
                insertNop(keptBodyId[i]);
            }
            issue(static_cast<uint16_t>(i));
            stats_.basicBlocks++;
            i++;
            continue;
        }

        size_t bbStart = i;
        size_t bbEnd   = findBbEnd(i);

        while (true) {
            bool anyLeft = false;
            for (size_t k = bbStart; k < bbEnd; ++k) {
                if (nodes[k].sched == -1) { anyLeft = true; break; }
            }
            if (!anyLeft) break;

            int32_t pick = -1;
            int64_t bestCpl = std::numeric_limits<int64_t>::min();
            for (size_t k = bbStart; k < bbEnd; ++k) {
                if (nodes[k].sched != -1) continue;
                if (nodes[k].inDeg != 0)  continue;
                bool ok = true;
                for (size_t e = 0; e < nodes[k].preds.size(); ++e) {
                    uint16_t p = nodes[k].preds[e];
                    uint32_t lat = nodes[k].predLatencies[e];
                    if (lat == 0) continue;
                    if (nodes[p].sched < 0 || cycle - nodes[p].sched < static_cast<int64_t>(lat)) {
                        ok = false; break;
                    }
                }
                if (!ok) continue;
                if (nodes[k].cpl > bestCpl) {
                    bestCpl = nodes[k].cpl;
                    pick = static_cast<int32_t>(k);
                }
            }

            if (pick >= 0) {
                issue(static_cast<uint16_t>(pick));
            } else {
                bool hasReady = false;
                for (size_t k = bbStart; k < bbEnd; ++k) {
                    if (nodes[k].sched == -1 && nodes[k].inDeg == 0) { hasReady = true; break; }
                }
                if (hasReady) {
                    // 非屏障 BB 内的 NOP: 归属和当前 BB 一致 (seam 保证 BB 内 body_id 唯一).
                    insertNop(keptBodyId[bbStart]);
                } else {
                    break;
                }
            }
        }
        stats_.basicBlocks++;
        i = bbEnd;
    }

    // 构造输出 CcuInstrInfo, 同时修正 missionStartInstrId / Loop refs
    CcuRep::CcuInstrInfo out;
    out.instrVec     = std::move(outVec);
    out.startInstrId = startId;
    out.instrCount   = static_cast<uint16_t>(out.instrVec.size());

    // 原 origIdx -> out 位置的精确映射
    auto origToOutPos = [&](uint16_t origIdx) -> int32_t {
        if (origIdx >= origToKept.size()) return -1;
        int32_t k = origToKept[origIdx];
        if (k < 0) return -1;
        return keptToOut[k];
    };

    if (input.missionStartInstrId >= startId && input.missionStartInstrId < startId + input.instrCount) {
        uint16_t missionLocal = static_cast<uint16_t>(input.missionStartInstrId - startId);
        if (missionLocal == 0) {
            out.missionStartInstrId = startId;
        } else {
            int32_t prevPos = origToOutPos(static_cast<uint16_t>(missionLocal - 1));
            if (prevPos >= 0) {
                out.missionStartInstrId = static_cast<uint16_t>(startId + prevPos + 1);
            } else {
                out.missionStartInstrId = input.missionStartInstrId;
            }
        }
        if (static_cast<uint32_t>(out.missionStartInstrId) < static_cast<uint32_t>(startId)
            + static_cast<uint32_t>(out.instrCount)) {
            out.missionInstrCount = static_cast<uint16_t>(startId + out.instrCount - out.missionStartInstrId);
        } else {
            out.missionInstrCount = 0;
        }
    } else {
        out.missionStartInstrId = input.missionStartInstrId;
        out.missionInstrCount   = input.missionInstrCount;
    }

    // Loop / LoopGroup 的 startInstrId / endInstrId 修正
    std::vector<int32_t> regionOutFirst(regions.size(), -1);
    std::vector<int32_t> regionOutLast(regions.size(), -1);
    for (size_t p = 0; p < outBodyId.size(); ++p) {
        int32_t r = outBodyId[p];
        if (r < 0) continue;
        if (regionOutFirst[r] < 0) regionOutFirst[r] = static_cast<int32_t>(p);
        regionOutLast[r] = static_cast<int32_t>(p);
    }

    // 逐条 Loop 指令 (通过 regions.referencedBy 获取原下标) 修正它自身在 out 中的两个字段.
    for (size_t r = 0; r < regions.size(); ++r) {
        if (regionOutFirst[r] < 0) continue; // 该 body 在 out 中不存在 (被剥离干净)
        uint16_t newStart = static_cast<uint16_t>(startId + regionOutFirst[r]);
        uint16_t newEnd   = static_cast<uint16_t>(startId + regionOutLast[r]);
        for (uint16_t origLoopIdx : regions[r].referencedBy) {
            int32_t outPos = origToOutPos(origLoopIdx);
            if (outPos < 0) continue;
            auto &ins = out.instrVec[outPos];
            if (ins.header.type == CTRL_TYPE && ins.header.code == LOOP_CODE) {
                ins.v2.loop.startInstrId = newStart;
                ins.v2.loop.endInstrId   = newEnd;
            }
        }
    }

    // LoopGroup: 遍历 out 中的 LoopGroup 指令, 把 startLoopInstrId (指向首 Loop 的原全局 id)
    // 映射到该 Loop 在 out 中的新位置.
    for (uint16_t origIdx = 0; origIdx < origVec.size(); ++origIdx) {
        const auto &origIns = origVec[origIdx];
        if (origIns.header.type != CTRL_TYPE || origIns.header.code != LOOPGROUP_CODE) continue;
        int32_t outPos = origToOutPos(origIdx);
        if (outPos < 0) continue;
        auto &outIns = out.instrVec[outPos];
        uint16_t origStartLoopId = origIns.v2.loopGroup.startLoopInstrId;
        if (origStartLoopId < startId || origStartLoopId >= startId + origVec.size()) continue;
        int32_t newPos = origToOutPos(static_cast<uint16_t>(origStartLoopId - startId));
        if (newPos < 0) continue;
        outIns.v2.loopGroup.startLoopInstrId = static_cast<uint16_t>(startId + newPos);
    }

    return out;
}
// O1 保险档: 完全不重排 / 不剥离, 仅在扫描到写后读不满足 RAW latency 时,
// 在读指令之前补足 NOP. 语义上等价于"在原序上做一次 latency 检查 + 微调",
// 不会改变任何非 NOP 指令的相对顺序, 因此 barrier / Loop / JumpLabel 天然保留.
CcuRep::CcuInstrInfo InstructionScheduler::ScheduleO1(const CcuRep::CcuInstrInfo &input)
{
    using namespace InstrCodeV2;
    stats_ = {};

    const auto &origVec = input.instrVec;
    const uint16_t startId = input.startInstrId;
    const size_t N = origVec.size();

    std::vector<CcuRep::CcuInstr> outVec;
    outVec.reserve(N);
    std::vector<int32_t> origToOut(N, -1);

    struct WriterInfo { int64_t cycle; uint16_t origIdx; };
    std::unordered_map<uint32_t, WriterInfo> lastWriter;

    // 与 O2 相同的显式同步覆盖检查. O1 不剥离 / 不重排, checker 直接建立在 origVec 上.
    AsyncSyncChecker asyncChecker(origVec);

    int64_t cycle = 0;
    auto emitNop = [&]() {
        outVec.push_back(MakeNop());
        // 新插入的 NOP 在输入序列中无对应源, 用 -1 标记 (与 O2 语义一致).
        stats_.originIndex.push_back(-1);
        stats_.nopInserted++;
        cycle++;
    };

    for (uint16_t i = 0; i < N; ++i) {
        const auto &ins = origVec[i];
        auto ops = ExtractOperandsV2(ins);

        // 汇总本指令的最小发射周期: 每个 use 都要求 cycle >= writerCycle + latency.
        int64_t earliestIssueCycle = cycle;
        for (const auto &op : ops) {
            if (op.isDef) continue;
            uint32_t key = RegKey(op);
            auto it = lastWriter.find(key);
            if (it == lastWriter.end()) continue;
            uint32_t rawLat = GetRawLatencyV2(origVec[it->second.origIdx], opts_.latencyCfg);
            uint32_t effLat = asyncChecker.CheckAndAdjust(it->second.origIdx, i, rawLat);
            int64_t needed = it->second.cycle + static_cast<int64_t>(effLat);
            if (needed > earliestIssueCycle) earliestIssueCycle = needed;
        }
        while (cycle < earliestIssueCycle) {
            emitNop();
        }

        origToOut[i] = static_cast<int32_t>(outVec.size());
        outVec.push_back(ins);
        // O1 顺序保持, 输出位置直接对应输入本地下标 i.
        stats_.originIndex.push_back(static_cast<int32_t>(i));
        int64_t issueCycle = cycle;
        cycle++;

        for (const auto &op : ops) {
            if (!op.isDef) continue;
            uint32_t key = RegKey(op);
            lastWriter[key] = WriterInfo{issueCycle, i};
        }
    }

    asyncChecker.LogRisks("InstructionScheduler[O1]");

    // O1 不做 BB 切分, 用 1 作为占位 (仅统计意义, 表示"整个序列"作为 1 段).
    stats_.basicBlocks = N > 0 ? 1 : 0;

    CcuRep::CcuInstrInfo out;
    out.instrVec     = std::move(outVec);
    out.startInstrId = startId;
    out.instrCount   = static_cast<uint16_t>(out.instrVec.size());

    auto remapGlobal = [&](uint16_t gid) -> uint16_t {
        // gid 是"startId + local" 编码的全局 id, 越界或未映射则原样返回.
        if (gid < startId) return gid;
        uint32_t local = static_cast<uint32_t>(gid) - static_cast<uint32_t>(startId);
        if (local >= origToOut.size()) return gid;
        int32_t np = origToOut[local];
        if (np < 0) return gid;
        return static_cast<uint16_t>(startId + np);
    };

    // missionStartInstrId 修正: 若 mission 起点原本在本序列范围内, 映射到新的位置;
    // missionInstrCount 用序列尾部长度重新推导.
    if (input.missionStartInstrId >= startId
        && static_cast<uint32_t>(input.missionStartInstrId) < static_cast<uint32_t>(startId) + N) {
        out.missionStartInstrId = remapGlobal(input.missionStartInstrId);
        if (static_cast<uint32_t>(out.missionStartInstrId) < static_cast<uint32_t>(startId)
            + static_cast<uint32_t>(out.instrCount)) {
            out.missionInstrCount = static_cast<uint16_t>(
                startId + out.instrCount - out.missionStartInstrId);
        } else {
            out.missionInstrCount = 0;
        }
    } else {
        out.missionStartInstrId = input.missionStartInstrId;
        out.missionInstrCount   = input.missionInstrCount;
    }

    // 逐条修正 Loop / LoopGroup 引用的原全局 id.
    for (uint16_t origIdx = 0; origIdx < N; ++origIdx) {
        const auto &origIns = origVec[origIdx];
        int32_t outPos = origToOut[origIdx];
        if (outPos < 0) continue;
        auto &outIns = out.instrVec[outPos];
        if (origIns.header.type == CTRL_TYPE && origIns.header.code == LOOP_CODE) {
            outIns.v2.loop.startInstrId = remapGlobal(origIns.v2.loop.startInstrId);
            outIns.v2.loop.endInstrId   = remapGlobal(origIns.v2.loop.endInstrId);
        } else if (origIns.header.type == CTRL_TYPE && origIns.header.code == LOOPGROUP_CODE) {
            outIns.v2.loopGroup.startLoopInstrId =
                remapGlobal(origIns.v2.loopGroup.startLoopInstrId);
        }
    }

    return out;
}

} // namespace CcuOpt
} // namespace hcomm
