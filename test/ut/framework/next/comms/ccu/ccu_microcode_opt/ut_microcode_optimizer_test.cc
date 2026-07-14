/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 *
 * 覆盖目标 (V2 microcode 后端优化):
 *   1) ExtractOperandsV2: 对若干典型 V2 指令正确返回 Def/Use 集合
 *   2) InstructionScheduler: NOP 剥离 / RAW 依赖识别 / 屏障保序 / 关键路径优先
 *   3) RegisterReallocator: 同指令 Bank 冲突消除 / pinned reg 保留
 */

#include "ccu_microcode_v1.h"
#include "ccu_log.h"
#include "async_sync_checker.h"
#include "extract_operands.h"
#include "instruction_scheduler.h"
#include "register_reallocator.h"
#include "microcode_optimizer.h"
#include "config/barrier_config.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <set>
#include <unordered_map>
#include <vector>

namespace hcomm {
namespace CcuOpt {
namespace {

using namespace hcomm::CcuRep;

class MicrocodeOptTest : public ::testing::Test {
protected:
    static CcuInstr MakeNop()
    {
        CcuInstr ins{};
        std::memset(&ins, 0, sizeof(ins));
        CcuV2::Nop(&ins);
        return ins;
    }
    static CcuInstr MakeLoadImdToX(uint16_t xnId, uint64_t imm)
    {
        CcuInstr ins{};
        std::memset(&ins, 0, sizeof(ins));
        CcuV2::LoadImdToXn(&ins, xnId, imm);
        return ins;
    }
    // Xd = Xn + Xm (parMode = 1)
    static CcuInstr MakeAdd(uint16_t xd, uint16_t xn, uint16_t xm)
    {
        CcuInstr ins{};
        std::memset(&ins, 0, sizeof(ins));
        CcuV2::Add(&ins, xd, xn, xm);
        return ins;
    }
    static CcuInstr MakeSetCKE(uint16_t setId, uint16_t waitId)
    {
        CcuInstr ins{};
        std::memset(&ins, 0, sizeof(ins));
        CcuV2::SetCKE(&ins, setId, 0xffff, waitId, 0, /*clearType*/ 1);
        return ins;
    }
    // Loop(startInstrId, endInstrIdInclusive, iterNum, offset, contextId).
    // 注意: endInstrId 是闭区间, 指向 body 的最后一条指令的全局 id (与发射器
    // ccu_ins_generater_v2.cc: `start + count - 1` 一致).
    static CcuInstr MakeLoop(uint16_t start, uint16_t endInclusive, uint16_t iterXn)
    {
        CcuInstr ins{};
        std::memset(&ins, 0, sizeof(ins));
        CcuV2::Loop(&ins, start, endInclusive, iterXn, 0, 0);
        return ins;
    }
    // 异步 LoadXFromMem: 定义 Xn[dstId], setCKEId 为 0 表示无显式同步锚点.
    static CcuInstr MakeLoadFromMem(uint16_t dstId, uint16_t srcId, uint16_t srcTokenId,
                                    uint16_t lenId, uint16_t setCKEId)
    {
        CcuInstr ins{};
        std::memset(&ins, 0, sizeof(ins));
        CcuV2::CacheConfig cc{0, 0};
        CcuV2::LoadXFromMem(&ins, dstId, srcId, srcTokenId, lenId, cc,
                            setCKEId, /*setCKEMask*/ setCKEId == 0 ? uint16_t{0} : uint16_t{0xffff});
        return ins;
    }
    static CcuInstr MakeFence()
    {
        CcuInstr ins{};
        std::memset(&ins, 0, sizeof(ins));
        CcuV2::Fence(&ins);
        return ins;
    }
    static CcuInstr MakeClearCKE(uint16_t clearId, uint16_t waitId)
    {
        CcuInstr ins{};
        std::memset(&ins, 0, sizeof(ins));
        CcuV2::ClearCKE(&ins, clearId, /*clearMask*/ 0xffff, waitId,
                        /*waitMask*/ waitId == 0 ? uint16_t{0} : uint16_t{0xffff},
                        /*clearType*/ 1);
        return ins;
    }
    // 统计 outVec 中非 NOP 的真实指令数.
    static size_t CountNonNop(const CcuInstrInfo &info)
    {
        size_t n = 0;
        for (const auto &ins : info.instrVec) {
            if (ins.header.type == InstrCodeV2::LOAD_TYPE
                && ins.header.code == InstrCodeV2::NOP_CODE) {
                continue;
            }
            n++;
        }
        return n;
    }
};

// ────────────── ExtractOperandsV2 ──────────────

TEST_F(MicrocodeOptTest, ExtractOperands_LoadImdToX)
{
    auto ins = MakeLoadImdToX(/*xn*/ 5, /*imm*/ 0x1234);
    auto ops = ExtractOperandsV2(ins);
    ASSERT_EQ(ops.size(), 1u);
    EXPECT_EQ(ops[0].type, RegType::XN);
    EXPECT_EQ(ops[0].regId, 5);
    EXPECT_TRUE(ops[0].isDef);
}

TEST_F(MicrocodeOptTest, ExtractOperands_Add)
{
    // xd = xn + xm (parMode = 1) => def xd; use xn, xm
    auto ins = MakeAdd(/*xd*/ 10, /*xn*/ 11, /*xm*/ 12);
    auto ops = ExtractOperandsV2(ins);
    bool foundDef = false, foundXn = false, foundXm = false;
    for (const auto &o : ops) {
        if (o.type != RegType::XN) continue;
        if (o.isDef && o.regId == 10) foundDef = true;
        if (!o.isDef && o.regId == 11) foundXn = true;
        if (!o.isDef && o.regId == 12) foundXm = true;
    }
    EXPECT_TRUE(foundDef);
    EXPECT_TRUE(foundXn);
    EXPECT_TRUE(foundXm);
}

TEST_F(MicrocodeOptTest, ExtractOperands_SetCKE_HasWaitAndSet)
{
    auto ins = MakeSetCKE(/*setId*/ 7, /*waitId*/ 3);
    auto ops = ExtractOperandsV2(ins);
    bool foundSet = false, foundWait = false;
    for (const auto &o : ops) {
        if (o.type != RegType::CKE) continue;
        if (o.isDef && o.regId == 7) foundSet = true;
        if (!o.isDef && o.regId == 3) foundWait = true;
    }
    EXPECT_TRUE(foundSet);
    EXPECT_TRUE(foundWait);
}

// clearType==1: 硬件 wait 到 waitCKEId 后会自动清零, 因此 waitCKEId 既是 use 也是 def.
// 依赖建图必须体现这一点, 否则后续对同一 CKE bit 的读/写会追溯到错误的 writer,
// 让 List Scheduler 得到不完整的 DAG.
TEST_F(MicrocodeOptTest, ExtractOperands_ClearCKE_ClearType1_AutoClearsWaitId)
{
    // MakeClearCKE 内部固定 clearType=1 (与 EventWait / NotifyWait 生产路径一致).
    // 生产路径下 clearCKEId==0, waitCKEId!=0: 仅 waitCKEId 参与依赖.
    auto ins = MakeClearCKE(/*clearId*/ 0, /*waitId*/ 5);
    auto ops = ExtractOperandsV2(ins);

    bool foundWaitUse  = false;
    bool foundWaitDef  = false;
    bool foundClearDef = false;
    for (const auto &o : ops) {
        if (o.type != RegType::CKE) continue;
        if (o.regId == 5 && !o.isDef) foundWaitUse = true;
        if (o.regId == 5 &&  o.isDef) foundWaitDef = true;
        if (o.regId == 0) foundClearDef = true;  // 应被 id==0 兜底丢弃
    }
    EXPECT_TRUE(foundWaitUse)  << "waitCKEId 应作为 use (阻塞读)";
    EXPECT_TRUE(foundWaitDef)  << "clearType=1 下 waitCKEId 应同时作为 def (自动清零)";
    EXPECT_FALSE(foundClearDef) << "clearCKEId==0 应被兜底丢弃, 不进入依赖图";
}

// 对称: SetCKE(clearType=1) 也具有"wait 完清零 waitCKEId"的语义.
// 覆盖 profiling 路径 SetCKE(setId=0, waitId=e.Id, clearType=1) 的建模正确性.
TEST_F(MicrocodeOptTest, ExtractOperands_SetCKE_ClearType1_AutoClearsWaitId)
{
    auto ins = MakeSetCKE(/*setId*/ 0, /*waitId*/ 5);  // MakeSetCKE 默认 clearType=1
    auto ops = ExtractOperandsV2(ins);

    bool foundWaitUse = false;
    bool foundWaitDef = false;
    bool foundSetDef  = false;
    for (const auto &o : ops) {
        if (o.type != RegType::CKE) continue;
        if (o.regId == 5 && !o.isDef) foundWaitUse = true;
        if (o.regId == 5 &&  o.isDef) foundWaitDef = true;
        if (o.regId == 0) foundSetDef = true;  // setCKEId==0 应被兜底丢弃
    }
    EXPECT_TRUE(foundWaitUse);
    EXPECT_TRUE(foundWaitDef);
    EXPECT_FALSE(foundSetDef);
}

// 反面用例: clearType==0 时 waitCKEId 只 wait 不清零, 仅作为 use.
// 用直接构造指令 (绕开 MakeClearCKE 默认 clearType=1) 覆盖该分支.
TEST_F(MicrocodeOptTest, ExtractOperands_ClearCKE_ClearType0_NoAutoClear)
{
    CcuInstr ins{};
    std::memset(&ins, 0, sizeof(ins));
    CcuV2::ClearCKE(&ins, /*clearId*/ 3, /*clearMask*/ 0xffff,
                    /*waitId*/ 5, /*waitMask*/ 0xffff, /*clearType*/ 0);
    auto ops = ExtractOperandsV2(ins);

    bool foundWaitUse = false;
    bool foundWaitDef = false;
    bool foundClearDef = false;
    for (const auto &o : ops) {
        if (o.type != RegType::CKE) continue;
        if (o.regId == 5 && !o.isDef) foundWaitUse = true;
        if (o.regId == 5 &&  o.isDef) foundWaitDef = true;
        if (o.regId == 3 &&  o.isDef) foundClearDef = true;
    }
    EXPECT_TRUE(foundWaitUse);
    EXPECT_FALSE(foundWaitDef) << "clearType=0 时不应把 waitCKEId 视为 def";
    EXPECT_TRUE(foundClearDef);
}

// 建模层验证 (对应用户提出的 SetCKE[1]/ClearCKE[1]/SetCKE[1]/ClearCKE[1] 序列):
// 直接在本 UT 里按 InstructionScheduler 的建图规则 (lastWriter / lastReaders) 重放
// ExtractOperandsV2 的 Def/Use, 观察相邻 SetCKE 之间 (ins1↔ins3) 到底是 WAR 边还是 WAW 边.
//
// 修复前: ClearCKE 只提供 use, 于是 lastReaders[CKE[1]] 在 ClearCKE 处累积,
//   下一条 SetCKE 的 def 会与之建立 WAR 边; 同时 SetCKE1 的 def 仍在 lastWriter 里,
//   ins3 (SetCKE) 又会额外建一条 WAW 边到 ins1 → ins3.
// 修复后: ClearCKE 通过 clearType=1 把自身写入 lastWriter, 于是 lastReaders 被清空,
//   ins3 只与最近的 writer (=ClearCKE) 建 WAW; 不再存在跨 ClearCKE 的 WAR 边.
//
// 换言之: 修复后的 DAG 边集合是 {1→2, 2→3, 3→4}, 修复前是 {1→2, 2→3 (WAR), 1→3 (WAW), 3→4},
// 后者多一条 1→3 的 "跨越 ClearCKE 的 WAW", 说明 ClearCKE 没有正确切断 SetCKE 之间的 def-def 链.
TEST_F(MicrocodeOptTest, ExtractOperands_ClearCKE_ClearType1_CutsPriorSetCkeWaw)
{
    // 按输入顺序构造 4 条: SetCKE(setId=1) / ClearCKE(waitId=1) / SetCKE(setId=1) / ClearCKE(waitId=1)
    std::vector<CcuInstr> seq;
    seq.push_back(MakeSetCKE(/*setId*/ 1, /*waitId*/ 0));
    seq.push_back(MakeClearCKE(/*clearId*/ 0, /*waitId*/ 1));
    seq.push_back(MakeSetCKE(/*setId*/ 1, /*waitId*/ 0));
    seq.push_back(MakeClearCKE(/*clearId*/ 0, /*waitId*/ 1));

    // 本地重放 lastWriter / lastReaders, 只关心 CKE[1] 上的 def-def 链.
    std::unordered_map<uint32_t, int> lastWriter;
    std::unordered_map<uint32_t, std::vector<int>> lastReaders;
    auto keyOf = [](RegType t, uint16_t id) {
        return (static_cast<uint32_t>(t) << 16) | static_cast<uint32_t>(id);
    };

    struct Edge { int from; int to; };
    std::vector<Edge> waw;
    std::vector<Edge> war;
    std::vector<Edge> raw;

    for (int i = 0; i < static_cast<int>(seq.size()); ++i) {
        auto ops = ExtractOperandsV2(seq[i]);
        for (const auto &op : ops) {
            if (op.isDef) continue;
            uint32_t k = keyOf(op.type, op.regId);
            auto it = lastWriter.find(k);
            if (it != lastWriter.end()) raw.push_back({it->second, i});
            lastReaders[k].push_back(i);
        }
        for (const auto &op : ops) {
            if (!op.isDef) continue;
            uint32_t k = keyOf(op.type, op.regId);
            auto rIt = lastReaders.find(k);
            if (rIt != lastReaders.end()) {
                for (int r : rIt->second) if (r != i) war.push_back({r, i});
                rIt->second.clear();
            }
            auto wIt = lastWriter.find(k);
            if (wIt != lastWriter.end() && wIt->second != i) waw.push_back({wIt->second, i});
            lastWriter[k] = i;
        }
    }

    auto hasEdge = [](const std::vector<Edge> &es, int f, int t) {
        for (const auto &e : es) if (e.from == f && e.to == t) return true;
        return false;
    };

    // 修复后必须成立: 不存在跨 ClearCKE (ins1) 的 WAW 从 SetCKE0 (ins0) 直连到 SetCKE2 (ins2).
    EXPECT_FALSE(hasEdge(waw, 0, 2))
        << "修复后 ClearCKE 的 def 应切断相邻 SetCKE 之间的 WAW 链: 不该出现 0→2 的 WAW";
    // 相邻两条 SetCKE 之间的 WAW 应改由 ClearCKE 承接: ins1→ins2.
    EXPECT_TRUE(hasEdge(waw, 1, 2))
        << "ClearCKE(clearType=1) 应把自身写入 lastWriter, 于是 ins1→ins2 是新的 WAW 前驱";
    // 同理: ins3→ins4 里 ins3=SetCKE, ins4=ClearCKE (使用+清 CKE[1]).
    EXPECT_TRUE(hasEdge(waw, 2, 3))
        << "ins3 的 def 应把 ins2 (最近的 def, 来自被切断的 ClearCKE) 作为 WAW 前驱";
}

TEST_F(MicrocodeOptTest, ExtractOperands_NopHasNoOperands)
{
    auto ins = MakeNop();
    auto ops = ExtractOperandsV2(ins);
    EXPECT_TRUE(ops.empty());
}

// ────────────── InstructionScheduler ──────────────

TEST_F(MicrocodeOptTest, Scheduler_StripsRedundantNopPlaceholders)
{
    // 4 条显式 Nop 指令 (无 Jmp), 应被剥离.
    CcuInstrInfo input{};
    input.startInstrId = 100;
    for (int i = 0; i < 4; ++i) {
        input.instrVec.push_back(MakeNop());
    }
    // 插一条真实指令
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 5, /*imm*/ 0x42));
    input.instrCount = static_cast<uint16_t>(input.instrVec.size());

    InstructionScheduler sched(InstructionSchedulerOptions{});
    auto out = sched.Schedule(input);

    EXPECT_EQ(sched.Stats().nopRemoved, 4u);
    EXPECT_LE(out.instrCount, 5u);
    bool foundReal = false;
    for (const auto &ins : out.instrVec) {
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::LOADIMDTOX_CODE
            && ins.v2.loadImdToX.xnId == 5) {
            foundReal = true;
            break;
        }
    }
    EXPECT_TRUE(foundReal);
}

TEST_F(MicrocodeOptTest, Scheduler_BarrierKeepsOrder)
{
    // [LoadImdToX xn1, SetCKE (屏障), LoadImdToX xn2] 的相对序应保持
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 1, 1));
    input.instrVec.push_back(MakeSetCKE(/*setId*/ 2, /*waitId*/ 1));
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 2, 2));
    input.instrCount = static_cast<uint16_t>(input.instrVec.size());

    InstructionScheduler sched(InstructionSchedulerOptions{});
    auto out = sched.Schedule(input);

    ASSERT_GE(out.instrVec.size(), 3u);
    int idxA = -1, idxBarrier = -1, idxC = -1;
    for (int i = 0; i < static_cast<int>(out.instrVec.size()); ++i) {
        const auto &ins = out.instrVec[i];
        if (ins.header.type == InstrCodeV2::CTRL_TYPE
            && ins.header.code == InstrCodeV2::SETCKBIT_CODE) {
            idxBarrier = i;
        }
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::LOADIMDTOX_CODE) {
            if (ins.v2.loadImdToX.xnId == 1 && ins.v2.loadImdToX.immediate == 1) idxA = i;
            if (ins.v2.loadImdToX.xnId == 2 && ins.v2.loadImdToX.immediate == 2) idxC = i;
        }
    }
    ASSERT_GE(idxA, 0);
    ASSERT_GE(idxBarrier, 0);
    ASSERT_GE(idxC, 0);
    EXPECT_LT(idxA, idxBarrier);
    EXPECT_LT(idxBarrier, idxC);
}

TEST_F(MicrocodeOptTest, Scheduler_FillsBubbleWithIndependentInstr)
{
    // 构造一对 RAW: [LoadImdToX xn1=1, LoadImdToX xn5=5, Add xd=2 = xn1 + xm5].
    // 在它们之间插入若干无依赖的 LoadImdToX xn10, xn11, xn12 — 调度器应能把它们"填洞".
    // LoadImdToX 的 latency 走 opLatency = 10 (config 默认).
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 1, 1));    // def xn1
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 5, 5));    // def xn5
    input.instrVec.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 5)); // use xn1, xn5 (RAW)
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 10, 10));
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 11, 11));
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 12, 12));
    input.instrCount = static_cast<uint16_t>(input.instrVec.size());

    InstructionScheduler sched(InstructionSchedulerOptions{});
    auto out = sched.Schedule(input);

    int realCount = 0;
    int idxAdd = -1;
    int countXn10 = 0, countXn11 = 0, countXn12 = 0;
    for (int i = 0; i < static_cast<int>(out.instrVec.size()); ++i) {
        const auto &ins = out.instrVec[i];
        // NOP: 显式 Nop 指令跳过
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::NOP_CODE) {
            continue;
        }
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::ADD_CODE
            && ins.v2.operate.xdId == 2) {
            idxAdd = i;
            realCount++;
        } else if (ins.header.type == InstrCodeV2::LOAD_TYPE
                   && ins.header.code == InstrCodeV2::LOADIMDTOX_CODE) {
            realCount++;
            if (ins.v2.loadImdToX.xnId == 10) countXn10++;
            if (ins.v2.loadImdToX.xnId == 11) countXn11++;
            if (ins.v2.loadImdToX.xnId == 12) countXn12++;
        }
    }
    EXPECT_EQ(realCount, 6);
    EXPECT_EQ(countXn10, 1);
    EXPECT_EQ(countXn11, 1);
    EXPECT_EQ(countXn12, 1);
    ASSERT_GE(idxAdd, 0);
    // 调度器应至少把 3 条无依赖的 LoadImdToX(xn=10/11/12) 提到 Add 之前 (填洞).
    EXPECT_GE(idxAdd, 5);
    // 由于 Add 依赖前面 LoadImdToX 写入的 xn1/xn5, 而 opLatency=10,
    // 所以 Add 必须出现在 cycle >= 10, 这意味着输出序列长度也 >= 10.
    EXPECT_GE(out.instrCount, 10u);
    EXPECT_GE(sched.Stats().nopInserted, 1u);
}

// ────────────── RegisterReallocator ──────────────

TEST_F(MicrocodeOptTest, RegRealloc_SameInstrOperandsGoToDifferentBanks)
{
    // Add xd=1, xn=9, xm=17 — 三个操作数全在 Bank 1 (1 % 8 = 1, 9 % 8 = 1, 17 % 8 = 1),
    // 重分配后任意两两操作数必须落到不同 Bank.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeAdd(/*xd*/ 1, /*xn*/ 9, /*xm*/ 17));
    input.instrCount = 1;

    RegisterReallocator ra;
    ra.SetAllocatedRanges({{RegType::XN, 0, 64}});
    ra.SetPinnedRegs({});

    auto out = ra.Reallocate(input);
    ASSERT_EQ(out.instrVec.size(), 1u);
    uint16_t xd = out.instrVec[0].v2.operate.xdId;
    uint16_t xn = out.instrVec[0].v2.operate.xnId;
    uint16_t xm = out.instrVec[0].v2.operate.xmId;

    EXPECT_NE(xd % 8, xn % 8);
    EXPECT_NE(xd % 8, xm % 8);
    EXPECT_NE(xn % 8, xm % 8);
}

TEST_F(MicrocodeOptTest, RegRealloc_PinnedRegistersAreNotRenamed)
{
    // 把 xnId=1 标记为 pinned. 输入 Add xd=1, xn=9, xm=17 后, xd=1 应保持 1, xn/xm 可被重命名.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeAdd(/*xd*/ 1, /*xn*/ 9, /*xm*/ 17));
    input.instrCount = 1;

    RegisterReallocator ra;
    ra.SetAllocatedRanges({{RegType::XN, 0, 64}});
    ra.SetPinnedRegs({{RegType::XN, 1, "pin.xd"}});

    auto out = ra.Reallocate(input);
    EXPECT_EQ(out.instrVec[0].v2.operate.xdId, 1);
}

TEST_F(MicrocodeOptTest, OptimizerEndToEnd_NopEliminationAndBankFixup)
{
    // 一段含显式 Nop + 同 Bank 冲突的混合输入, 整体跑一遍 Optimize 验证两端都生效.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeNop());                             // NOP
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 9, 9));           // 真实指令
    input.instrVec.push_back(MakeNop());                             // NOP
    input.instrVec.push_back(MakeAdd(/*xd*/ 1, /*xn*/ 9, /*xm*/ 17));// Bank 全 1
    input.instrVec.push_back(MakeNop());                             // NOP
    input.instrCount = static_cast<uint16_t>(input.instrVec.size());

    constexpr uint16_t RESERVE_XN = 0;
    MicrocodeOptimizer opt;
    opt.SetReserveXnId(RESERVE_XN);
    opt.SetPinnedRegProvider(std::make_shared<StubPinnedRegProvider>(RESERVE_XN, /*cke0*/ 0));
    opt.SetAllocatedRanges({{RegType::XN, 0, 64}});

    auto out = opt.Optimize(input);

    // 原始 3 条 Nop 至少被剥离 1 条 (依赖调度过程可能因 latency 再插回).
    EXPECT_GE(opt.Stats().sched.nopRemoved, 1u);

    // 找到 Add 指令并校验 Bank
    bool foundAdd = false;
    for (const auto &ins : out.instrVec) {
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::ADD_CODE) {
            foundAdd = true;
            uint16_t xd = ins.v2.operate.xdId;
            uint16_t xn = ins.v2.operate.xnId;
            uint16_t xm = ins.v2.operate.xmId;
            EXPECT_NE(xd % 8, xn % 8);
            EXPECT_NE(xd % 8, xm % 8);
            EXPECT_NE(xn % 8, xm % 8);
        }
    }
    EXPECT_TRUE(foundAdd);
}

TEST_F(MicrocodeOptTest, Scheduler_LoopBoundaryStaysIntact)
{
    // Loop 自身是屏障, 不允许跨越搬移. 验证 Loop 前后指令的相对顺序不被打破.
    // 布局: [body[0]=X5, body[1]=X6, Loop(start=0, endInclusive=1), afterLoop=X8]
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 5, 5));   // body[0]
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 6, 6));   // body[1] (最后一条 body)
    input.instrVec.push_back(MakeLoop(/*start*/ 0, /*endInclusive*/ 1, /*iter*/ 7));  // Loop (屏障)
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 8, 8));   // loop 之后
    input.instrCount = 4;

    InstructionScheduler sched(InstructionSchedulerOptions{});
    auto out = sched.Schedule(input);

    int idxLoop = -1, idxAfter = -1;
    for (int i = 0; i < static_cast<int>(out.instrVec.size()); ++i) {
        const auto &ins = out.instrVec[i];
        if (ins.header.type == InstrCodeV2::CTRL_TYPE
            && ins.header.code == InstrCodeV2::LOOP_CODE) {
            idxLoop = i;
        }
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::LOADIMDTOX_CODE
            && ins.v2.loadImdToX.xnId == 8) {
            idxAfter = i;
        }
    }
    ASSERT_GE(idxLoop, 0);
    ASSERT_GE(idxAfter, 0);
    EXPECT_LT(idxLoop, idxAfter);
}

TEST_F(MicrocodeOptTest, Scheduler_LoopBodyIsSealed_OutsiderCannotEnter)
{
    // 布局 (所有 X* 之间无 RAW/WAR/WAW 依赖, 完全独立):
    //   [0] LoadImdToX(X10)    <- body 之前的外部指令
    //   [1] LoadImdToX(X5)     <- body[0]
    //   [2] LoadImdToX(X6)     <- body[1]
    //   [3] LoadImdToX(X7)     <- body[2] (最后一条 body)
    //   [4] Loop(start=1, endInclusive=3, iter=X20)
    //   [5] LoadImdToX(X11)    <- body 之后的外部指令
    // 要求: 优化后, X10 必须仍位于 body 之前 (不能被塞进 body); X11 必须仍位于 body 之后.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 10, 100));
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/  5, 5));
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/  6, 6));
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/  7, 7));
    input.instrVec.push_back(MakeLoop(/*start*/ 1, /*endInclusive*/ 3, /*iter*/ 20));
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 11, 111));
    input.instrCount = 6;

    InstructionScheduler sched(InstructionSchedulerOptions{});
    auto out = sched.Schedule(input);

    // 在输出序列里查找关键位置
    int idxOutsiderPre = -1;   // X10
    int idxOutsiderPost = -1;  // X11
    int idxLoop = -1;
    int bodyLo = -1;
    int bodyHi = -1;
    for (int i = 0; i < static_cast<int>(out.instrVec.size()); ++i) {
        const auto &ins = out.instrVec[i];
        if (ins.header.type == InstrCodeV2::CTRL_TYPE
            && ins.header.code == InstrCodeV2::LOOP_CODE) {
            idxLoop = i;
            continue;
        }
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::LOADIMDTOX_CODE) {
            uint16_t xn = ins.v2.loadImdToX.xnId;
            if (xn == 10) idxOutsiderPre = i;
            if (xn == 11) idxOutsiderPost = i;
            if (xn == 5 || xn == 6 || xn == 7) {
                if (bodyLo < 0 || i < bodyLo) bodyLo = i;
                if (i > bodyHi) bodyHi = i;
            }
        }
    }
    ASSERT_GE(idxOutsiderPre, 0);
    ASSERT_GE(idxOutsiderPost, 0);
    ASSERT_GE(idxLoop, 0);
    ASSERT_GE(bodyLo, 0);
    ASSERT_GE(bodyHi, 0);

    // 外部指令绝不进入 body 区间; body 指令绝不越出.
    EXPECT_LT(idxOutsiderPre, bodyLo)  << "X10 (body 前) 不能被塞入 body";
    EXPECT_GT(idxOutsiderPost, bodyHi) << "X11 (body 后) 不能被塞入 body";
    EXPECT_LT(idxOutsiderPre, idxLoop);
    EXPECT_LT(bodyHi, idxLoop);
    EXPECT_GT(idxOutsiderPost, idxLoop);

    // Loop 的 startInstrId/endInstrId 应指向输出中 body 的第一条/最后一条.
    const auto &loopIns = out.instrVec[idxLoop];
    uint16_t newStart = loopIns.v2.loop.startInstrId;
    uint16_t newEnd   = loopIns.v2.loop.endInstrId;
    // 全局 id = startInstrId + local idx, 输入 startInstrId = 0, 所以直接就是 local idx.
    EXPECT_EQ(newStart, static_cast<uint16_t>(bodyLo));
    EXPECT_EQ(newEnd,   static_cast<uint16_t>(bodyHi));
    // body 区间必须是连续的 (中间不夹外部指令): body 大小 = bodyHi - bodyLo + 1 = 3.
    EXPECT_EQ(bodyHi - bodyLo + 1, 3);
}

TEST_F(MicrocodeOptTest, Scheduler_LoopBody_RemapTracksRealBounds_AfterInternalReorder)
{
    // 构造 body 内部真正会被重排的场景:
    //   [0] LoadImdToX(X10)  <- body[0] = A, 无后继, CPL = 0
    //   [1] LoadImdToX(X11)  <- body[1] = B, 后继 C 依赖 X11 => CPL = opLatency
    //   [2] Add(Xd=X20, X11 + X6) <- body[2] = C, RAW 依赖 B, CPL = 0
    //   [3] Loop(start=0, endInclusive=2, iter=20)
    // list scheduler 按 max CPL 优先, 会把 B 提前, A 被挤到后面. body 输出布局大约为
    //   [B, A, NOP*..., C]. 老的 memcmp remap 会把 startInstrId 指到 A 的新位置 (=1),
    //   而真正的 body 首条是 B (=0). 新的 outBodyId remap 应给出 startInstrId = 0.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 10, 10));                  // A
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 11, 11));                  // B
    input.instrVec.push_back(MakeAdd(/*xd*/ 20, /*xn=X11*/ 11, /*xm*/ 6));    // C (RAW 依赖 B)
    input.instrVec.push_back(MakeLoop(/*start*/ 0, /*endInclusive*/ 2, /*iter*/ 20));
    input.instrCount = 4;

    InstructionScheduler sched(InstructionSchedulerOptions{});
    auto out = sched.Schedule(input);

    // 找出 body 内三条真实指令在输出中的位置及 Loop 位置
    int posA = -1, posB = -1, posC = -1, idxLoop = -1;
    for (int i = 0; i < static_cast<int>(out.instrVec.size()); ++i) {
        const auto &ins = out.instrVec[i];
        if (ins.header.type == InstrCodeV2::CTRL_TYPE
            && ins.header.code == InstrCodeV2::LOOP_CODE) {
            idxLoop = i;
        } else if (ins.header.type == InstrCodeV2::LOAD_TYPE
                   && ins.header.code == InstrCodeV2::LOADIMDTOX_CODE) {
            if (ins.v2.loadImdToX.xnId == 10) posA = i;
            if (ins.v2.loadImdToX.xnId == 11) posB = i;
        } else if (ins.header.type == InstrCodeV2::LOAD_TYPE
                   && ins.header.code == InstrCodeV2::ADD_CODE) {
            posC = i;
        }
    }
    ASSERT_GE(posA, 0);
    ASSERT_GE(posB, 0);
    ASSERT_GE(posC, 0);
    ASSERT_GE(idxLoop, 0);

    // 前置断言: body 内确实发生了重排 (B 被排到 A 之前), 否则这个用例失去检验意义.
    ASSERT_LT(posB, posA) << "调度器未按预期把 B 排到 A 之前, 本用例假设失效";

    // C 是 body 最后一条 (原始 body 末尾); A/B 都在 C 之前.
    ASSERT_LT(posA, posC);
    ASSERT_LT(posB, posC);

    // 计算 body 在 out 中的实际首末位置
    int bodyLo = std::min({posA, posB, posC});
    int bodyHi = std::max({posA, posB, posC});

    // 关键断言: Loop.startInstrId / endInstrId 必须指向 body 的实际首末, 而不是"原首末指令
    // 各自的新位置". 具体到本用例: startInstrId 必须 == posB (=bodyLo), 不能是 posA.
    const auto &loopIns = out.instrVec[idxLoop];
    uint16_t newStart = loopIns.v2.loop.startInstrId;
    uint16_t newEnd   = loopIns.v2.loop.endInstrId;
    EXPECT_EQ(newStart, static_cast<uint16_t>(bodyLo))
        << "Loop.startInstrId 应指向 body 的实际首条 (=B), 而不是原首条 A 的新位置";
    EXPECT_EQ(newEnd, static_cast<uint16_t>(bodyHi))
        << "Loop.endInstrId 应指向 body 的实际末条 (=C)";

    // body 与 Loop 相对顺序: body 三条 + 中间 NOP 都在 Loop 之前.
    EXPECT_LT(bodyHi, idxLoop);
}

// ────────────── Scheduler O1 (保险档) ──────────────

TEST_F(MicrocodeOptTest, SchedulerO1_NoReorder_KeepsOriginalOrderAndNops)
{
    // O1 不做任何重排, 也不剥离显式 NOP.
    // 输入: [NOP, LoadImdToX(X1), NOP, LoadImdToX(X2), NOP], 期望输出前 5 条与输入一一对应
    // (可能末尾还追加 latency NOP, 但相对顺序不变).
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeNop());
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 1, 1));
    input.instrVec.push_back(MakeNop());
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 2, 2));
    input.instrVec.push_back(MakeNop());
    input.instrCount = static_cast<uint16_t>(input.instrVec.size());

    InstructionSchedulerOptions o{};
    o.level = SchedLevel::O1;
    InstructionScheduler sched(o);
    auto out = sched.Schedule(input);

    // O1 不剥离 NOP
    EXPECT_EQ(sched.Stats().nopRemoved, 0u);

    ASSERT_GE(out.instrVec.size(), 5u);
    EXPECT_EQ(out.instrVec[0].header.type, InstrCodeV2::LOAD_TYPE);
    EXPECT_EQ(out.instrVec[0].header.code, InstrCodeV2::NOP_CODE);
    EXPECT_EQ(out.instrVec[1].header.code, InstrCodeV2::LOADIMDTOX_CODE);
    EXPECT_EQ(out.instrVec[1].v2.loadImdToX.xnId, 1);
    EXPECT_EQ(out.instrVec[2].header.code, InstrCodeV2::NOP_CODE);
    EXPECT_EQ(out.instrVec[3].header.code, InstrCodeV2::LOADIMDTOX_CODE);
    EXPECT_EQ(out.instrVec[3].v2.loadImdToX.xnId, 2);
    EXPECT_EQ(out.instrVec[4].header.code, InstrCodeV2::NOP_CODE);
}

TEST_F(MicrocodeOptTest, SchedulerO1_InsertsNopsToResolveRawHazard)
{
    // [LoadImdToX(X1), Add(Xd=X2, X1, X5)]: 后一条读 X1 存在 RAW, 需要 opLatency=10 个 cycle 才能读.
    // O1 应在两者之间插入 (10 - 1) = 9 个 NOP (前一条自身占用 1 个 cycle).
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 1, 1));
    input.instrVec.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 5));
    input.instrCount = 2;

    InstructionSchedulerOptions o{};
    o.level = SchedLevel::O1;
    InstructionScheduler sched(o);
    auto out = sched.Schedule(input);

    // 找到 Add 的位置
    int idxLoad = -1, idxAdd = -1;
    for (int i = 0; i < static_cast<int>(out.instrVec.size()); ++i) {
        const auto &ins = out.instrVec[i];
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::LOADIMDTOX_CODE
            && ins.v2.loadImdToX.xnId == 1) {
            idxLoad = i;
        }
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::ADD_CODE
            && ins.v2.operate.xdId == 2) {
            idxAdd = i;
        }
    }
    ASSERT_EQ(idxLoad, 0);
    ASSERT_GE(idxAdd, 10);
    EXPECT_EQ(sched.Stats().nopInserted, 9u);
}

TEST_F(MicrocodeOptTest, SchedulerO1_LoopRefsRemappedAfterNopInsertion)
{
    // body 里包含一次 RAW, O1 会在 body 内部插入 NOP, Loop.startInstrId / endInstrId 需同步平移.
    // 布局:
    //   [0] LoadImdToX(X5)           <- body[0]
    //   [1] Add(Xd=X6, X5, X7)       <- body[1] (读 X5, RAW)
    //   [2] LoopGroup(...)           <- 引用 loop 全局 id = 3
    //   [3] Loop(start=0, end=1, iter=X20)
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 5, 5));
    input.instrVec.push_back(MakeAdd(/*xd*/ 6, /*xn*/ 5, /*xm*/ 7));
    // 构造 LoopGroup 指向下一个 Loop
    {
        CcuInstr lg{};
        std::memset(&lg, 0, sizeof(lg));
        lg.header = CcuRep::InstrHeader(InstrCodeV2::CTRL_TYPE, InstrCodeV2::LOOPGROUP_CODE);
        lg.v2.loopGroup.startLoopInstrId = 3; // 指向下面的 Loop
        input.instrVec.push_back(lg);
    }
    input.instrVec.push_back(MakeLoop(/*start*/ 0, /*endInclusive*/ 1, /*iter*/ 20));
    input.instrCount = 4;

    InstructionSchedulerOptions o{};
    o.level = SchedLevel::O1;
    InstructionScheduler sched(o);
    auto out = sched.Schedule(input);

    // 找到 Loop / LoopGroup 在 out 中的位置
    int idxLoop = -1, idxLg = -1, idxBody0 = -1, idxBody1 = -1;
    for (int i = 0; i < static_cast<int>(out.instrVec.size()); ++i) {
        const auto &ins = out.instrVec[i];
        if (ins.header.type == InstrCodeV2::CTRL_TYPE
            && ins.header.code == InstrCodeV2::LOOP_CODE) {
            idxLoop = i;
        }
        if (ins.header.type == InstrCodeV2::CTRL_TYPE
            && ins.header.code == InstrCodeV2::LOOPGROUP_CODE) {
            idxLg = i;
        }
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::LOADIMDTOX_CODE
            && ins.v2.loadImdToX.xnId == 5) {
            idxBody0 = i;
        }
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::ADD_CODE
            && ins.v2.operate.xdId == 6) {
            idxBody1 = i;
        }
    }
    ASSERT_GE(idxLoop, 0);
    ASSERT_GE(idxLg, 0);
    ASSERT_EQ(idxBody0, 0);
    ASSERT_GE(idxBody1, 10);  // 至少插了 9 个 NOP

    const auto &loopIns = out.instrVec[idxLoop];
    EXPECT_EQ(loopIns.v2.loop.startInstrId, static_cast<uint16_t>(idxBody0));
    EXPECT_EQ(loopIns.v2.loop.endInstrId,   static_cast<uint16_t>(idxBody1));

    const auto &lgIns = out.instrVec[idxLg];
    EXPECT_EQ(lgIns.v2.loopGroup.startLoopInstrId, static_cast<uint16_t>(idxLoop));
}

// ────────────── OptimizerOptions / RegRealloc 关闭档 ──────────────

TEST_F(MicrocodeOptTest, Optimizer_RegAllocDisabled_LeavesXnIdsUntouched)
{
    // 明确关闭 Pass 2 后, Bank 冲突的 xn 编号应保持原样, 不被 RegisterReallocator 改写.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeAdd(/*xd*/ 1, /*xn*/ 9, /*xm*/ 17));  // 三者同 Bank 1
    input.instrCount = 1;

    OptimizerOptions o{};
    o.schedLevel       = SchedLevel::O1;   // 单条指令不涉及 RAW, O1 不会加 NOP
    o.enableRegRealloc = false;

    MicrocodeOptimizer opt;
    opt.SetOptions(o);
    opt.SetAllocatedRanges({{RegType::XN, 0, 64}});

    auto out = opt.Optimize(input);
    ASSERT_GE(out.instrVec.size(), 1u);

    // 找到 Add 指令
    const CcuInstr *add = nullptr;
    for (const auto &ins : out.instrVec) {
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::ADD_CODE) {
            add = &ins;
            break;
        }
    }
    ASSERT_NE(add, nullptr);
    EXPECT_EQ(add->v2.operate.xdId, 1);
    EXPECT_EQ(add->v2.operate.xnId, 9);
    EXPECT_EQ(add->v2.operate.xmId, 17);
    // Pass 2 被跳过 -> realloc 统计保持全 0.
    EXPECT_EQ(opt.Stats().realloc.xnVariables, 0u);
    EXPECT_EQ(opt.Stats().realloc.xnRemapped,  0u);
}

TEST_F(MicrocodeOptTest, ParseOptionsFromEnv_DefaultsWhenUnset)
{
    ::unsetenv("CCU_MICROCODE_OPT_SCHED");
    ::unsetenv("CCU_MICROCODE_OPT_REGALLOC");
    OptimizerOptions o = MicrocodeOptimizer::ParseOptionsFromEnv();
    EXPECT_EQ(o.schedLevel, SchedLevel::O2);
    EXPECT_TRUE(o.enableRegRealloc);
}

TEST_F(MicrocodeOptTest, ParseOptionsFromEnv_O1AndRegAllocOff)
{
    ::setenv("CCU_MICROCODE_OPT_SCHED", "O1", /*overwrite*/ 1);
    ::setenv("CCU_MICROCODE_OPT_REGALLOC", "off", /*overwrite*/ 1);
    OptimizerOptions o = MicrocodeOptimizer::ParseOptionsFromEnv();
    EXPECT_EQ(o.schedLevel, SchedLevel::O1);
    EXPECT_FALSE(o.enableRegRealloc);
    ::unsetenv("CCU_MICROCODE_OPT_SCHED");
    ::unsetenv("CCU_MICROCODE_OPT_REGALLOC");
}

TEST_F(MicrocodeOptTest, ParseOptionsFromEnv_CaseInsensitiveO2AndTrue)
{
    ::setenv("CCU_MICROCODE_OPT_SCHED", "o2", /*overwrite*/ 1);
    ::setenv("CCU_MICROCODE_OPT_REGALLOC", "TRUE", /*overwrite*/ 1);
    OptimizerOptions o = MicrocodeOptimizer::ParseOptionsFromEnv();
    EXPECT_EQ(o.schedLevel, SchedLevel::O2);
    EXPECT_TRUE(o.enableRegRealloc);
    ::unsetenv("CCU_MICROCODE_OPT_SCHED");
    ::unsetenv("CCU_MICROCODE_OPT_REGALLOC");
}

// ────────────── AsyncSyncChecker 集成 (setCKE / Fence 覆盖 async RAW) ──────────────
//
// Load / Store / Trans / Reduce 走启发式 latency, 只有当调用方在异步生产者与消费者之间
// 显式加了 CKE 同步 (SetCKE / ClearCKE 匹配 setCKEId, 或 Fence 全排空) 时, 硬件才保证
// RAW 一致. AsyncSyncChecker 在 DAG 构建阶段:
//   * 已同步的 RAW 边 latency 折算为 0 → 调度器不再为它守 pipeline (不插 NOP);
//   * 未同步的 RAW 边保留启发式 latency, 同时汇总为风险经 HCCL_WARNING 上报.

TEST_F(MicrocodeOptTest, AsyncSyncChecker_UnsyncedLoadKeepsHeuristicNops)
{
    // Load(xd=1) 未指定 setCKEId + Add(xn=1) 存在 RAW.
    // 用较小的 loadLatency 保持 UT 简洁, 语义等价于默认 300.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadFromMem(/*dst*/ 1, /*src*/ 20, /*srcTok*/ 21,
                                             /*len*/ 22, /*setCKEId*/ 0));
    input.instrVec.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 3));
    input.instrCount = 2;

    InstructionSchedulerOptions opts{};
    opts.latencyCfg.loadLatency = 5;
    InstructionScheduler sched(opts);
    auto out = sched.Schedule(input);

    // 未同步 → 调度器必须按 loadLatency=5 补 NOP: Load @0, NOP*4, Add @5. 总长 >= 6.
    EXPECT_EQ(CountNonNop(out), 2u);
    EXPECT_GE(out.instrCount, 6u);
    EXPECT_GE(sched.Stats().nopInserted, 4u);
}

TEST_F(MicrocodeOptTest, AsyncSyncChecker_SyncedViaSetCKE_ElidesLatencyNops)
{
    // Load(xd=1, setCKEId=7) → SetCKE(waitId=7) → Add(xn=1). 显式同步覆盖 Load→Add 的 RAW,
    // 硬件在 SetCKE 处等待 CKE bit 7 就绪, 无需 NOP 填 latency.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadFromMem(/*dst*/ 1, /*src*/ 20, /*srcTok*/ 21,
                                             /*len*/ 22, /*setCKEId*/ 7));
    input.instrVec.push_back(MakeSetCKE(/*setId*/ 8, /*waitId*/ 7));
    input.instrVec.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 3));
    input.instrCount = 3;

    InstructionSchedulerOptions opts{};
    opts.latencyCfg.loadLatency = 5;
    InstructionScheduler sched(opts);
    auto out = sched.Schedule(input);

    // 已同步 → 3 条指令按序发射, 无 latency NOP.
    EXPECT_EQ(CountNonNop(out), 3u);
    EXPECT_EQ(out.instrCount, 3u);
    EXPECT_EQ(sched.Stats().nopInserted, 0u);
    // 相对顺序保持: Load -> SetCKE -> Add.
    int idxLoad = -1, idxSet = -1, idxAdd = -1;
    for (int i = 0; i < static_cast<int>(out.instrVec.size()); ++i) {
        const auto &ins = out.instrVec[i];
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::LOAD_CODE) idxLoad = i;
        if (ins.header.type == InstrCodeV2::CTRL_TYPE
            && ins.header.code == InstrCodeV2::SETCKBIT_CODE) idxSet = i;
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::ADD_CODE) idxAdd = i;
    }
    ASSERT_GE(idxLoad, 0);
    ASSERT_GE(idxSet, 0);
    ASSERT_GE(idxAdd, 0);
    EXPECT_LT(idxLoad, idxSet);
    EXPECT_LT(idxSet, idxAdd);
}

TEST_F(MicrocodeOptTest, AsyncSyncChecker_SyncedAsyncKeepsHighPriority)
{
    // 关键性质: 已被显式同步覆盖的 async RAW 边, 其边 latency 折算为 0 (不再守 pipeline),
    // 但 CPL 优先级仍应保留 rawLat, 让 async writer 被 List Scheduling 优先发射 —— 硬件
    // 的 async 完成时间才能与后续独立指令并行覆盖.
    //
    // 注意场景选择: async writer 带 setCKEId 会被 IsImplicitCkeBarrierV2 视为隐式屏障,
    // 屏障自身位置不变, 原序保序边直接决定它的相对位置, 优先级完全无关. 只有当 async
    // writer 不带 setCKEId (依赖 Fence 全排空) 时, 它才可能与其他非屏障指令一起竞争
    // List Scheduling 优先级, 从而验证 priority-latency 的效果.
    //
    // 构造: 独立指令 D 原序在 async Load A 之前, 两者同 BB, Fence 作为同步锚点.
    //   * 若 A 的 CPL 折算为 0, A 与 D 都是 cpl=0 → 按原序 D 先发 → A 延后;
    //   * 若 A 的 CPL 保留 rawLat, A.cpl > D.cpl → A 先发, 硬件 async 与 D 并行覆盖.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 100, 0x1));                       // D
    input.instrVec.push_back(MakeLoadFromMem(/*dst*/ 1, /*src*/ 20, /*srcTok*/ 21,
                                             /*len*/ 22, /*setCKEId*/ 0));           // A (async, no CKE)
    input.instrVec.push_back(MakeFence());                                           // Fence 同步锚点
    input.instrVec.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 3));                 // C 读 A 的结果
    input.instrCount = 4;

    InstructionSchedulerOptions opts{};
    opts.latencyCfg.loadLatency = 5;
    InstructionScheduler sched(opts);
    auto out = sched.Schedule(input);

    int idxA = -1, idxD = -1;
    for (int i = 0; i < static_cast<int>(out.instrVec.size()); ++i) {
        const auto &ins = out.instrVec[i];
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::LOAD_CODE
            && ins.v2.load.xdId == 1) idxA = i;
        if (ins.header.type == InstrCodeV2::LOAD_TYPE
            && ins.header.code == InstrCodeV2::LOADIMDTOX_CODE
            && ins.v2.loadImdToX.xnId == 100) idxD = i;
    }
    ASSERT_GE(idxA, 0);
    ASSERT_GE(idxD, 0);
    EXPECT_LT(idxA, idxD);
    // Fence 覆盖后不应再补 latency NOP.
    EXPECT_EQ(sched.Stats().nopInserted, 0u);
}

TEST_F(MicrocodeOptTest, AsyncSyncChecker_SyncedViaClearCKE_ElidesLatencyNops)
{
    // Load(xd=1, setCKEId=9) → ClearCKE(clearId=9, waitId=9) → Add(xn=1).
    // ClearCKE.waitCKEId=9 与 Load.setCKEId=9 匹配, 覆盖 RAW.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadFromMem(/*dst*/ 1, /*src*/ 20, /*srcTok*/ 21,
                                             /*len*/ 22, /*setCKEId*/ 9));
    input.instrVec.push_back(MakeClearCKE(/*clearId*/ 9, /*waitId*/ 9));
    input.instrVec.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 3));
    input.instrCount = 3;

    InstructionSchedulerOptions opts{};
    opts.latencyCfg.loadLatency = 5;
    InstructionScheduler sched(opts);
    auto out = sched.Schedule(input);

    EXPECT_EQ(CountNonNop(out), 3u);
    EXPECT_EQ(out.instrCount, 3u);
    EXPECT_EQ(sched.Stats().nopInserted, 0u);
}

TEST_F(MicrocodeOptTest, AsyncSyncChecker_UnrelatedCkeIdStillTriggersRisk)
{
    // Load 未指定 setCKEId (=0), 但序列里存在一条 SetCKE(waitId=7): 与 Load 完全无关,
    // 不应视为覆盖. 应保留 NOP (SetCKE 作为屏障消耗 1 cycle, 故 loadLatency-2 条 NOP).
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadFromMem(/*dst*/ 1, /*src*/ 20, /*srcTok*/ 21,
                                             /*len*/ 22, /*setCKEId*/ 0));
    input.instrVec.push_back(MakeSetCKE(/*setId*/ 8, /*waitId*/ 7));
    input.instrVec.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 3));
    input.instrCount = 3;

    InstructionSchedulerOptions opts{};
    opts.latencyCfg.loadLatency = 5;
    InstructionScheduler sched(opts);
    auto out = sched.Schedule(input);

    EXPECT_EQ(CountNonNop(out), 3u);
    EXPECT_GT(sched.Stats().nopInserted, 0u);
}

TEST_F(MicrocodeOptTest, AsyncSyncChecker_SyncedViaFence_ElidesLatencyNops)
{
    // Fence 覆盖所有 CKE, 即使 Load 未指定 setCKEId 也算已同步.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadFromMem(/*dst*/ 1, /*src*/ 20, /*srcTok*/ 21,
                                             /*len*/ 22, /*setCKEId*/ 0));
    input.instrVec.push_back(MakeFence());
    input.instrVec.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 3));
    input.instrCount = 3;

    InstructionSchedulerOptions opts{};
    opts.latencyCfg.loadLatency = 5;
    InstructionScheduler sched(opts);
    auto out = sched.Schedule(input);

    EXPECT_EQ(CountNonNop(out), 3u);
    EXPECT_EQ(out.instrCount, 3u);
    EXPECT_EQ(sched.Stats().nopInserted, 0u);
}

TEST_F(MicrocodeOptTest, AsyncSyncChecker_O1_UnsyncedKeepsHeuristicNops)
{
    // O1 档同样接入 checker. 未同步的 Load→Add 仍按 loadLatency 补 NOP.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadFromMem(/*dst*/ 1, /*src*/ 20, /*srcTok*/ 21,
                                             /*len*/ 22, /*setCKEId*/ 0));
    input.instrVec.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 3));
    input.instrCount = 2;

    InstructionSchedulerOptions opts{};
    opts.level = SchedLevel::O1;
    opts.latencyCfg.loadLatency = 5;
    InstructionScheduler sched(opts);
    auto out = sched.Schedule(input);

    EXPECT_EQ(CountNonNop(out), 2u);
    EXPECT_GE(sched.Stats().nopInserted, 4u);
}

TEST_F(MicrocodeOptTest, AsyncSyncChecker_O1_SyncedViaSetCKE_ElidesLatencyNops)
{
    // O1 档下, 显式同步覆盖时 checker 也应把 effLat 归 0, 不再插 NOP.
    CcuInstrInfo input{};
    input.startInstrId = 0;
    input.instrVec.push_back(MakeLoadFromMem(/*dst*/ 1, /*src*/ 20, /*srcTok*/ 21,
                                             /*len*/ 22, /*setCKEId*/ 7));
    input.instrVec.push_back(MakeSetCKE(/*setId*/ 8, /*waitId*/ 7));
    input.instrVec.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 3));
    input.instrCount = 3;

    InstructionSchedulerOptions opts{};
    opts.level = SchedLevel::O1;
    opts.latencyCfg.loadLatency = 5;
    InstructionScheduler sched(opts);
    auto out = sched.Schedule(input);

    EXPECT_EQ(CountNonNop(out), 3u);
    EXPECT_EQ(out.instrCount, 3u);
    EXPECT_EQ(sched.Stats().nopInserted, 0u);
}

// ────────────── AsyncSyncChecker 直接单测 (不经调度器) ──────────────

TEST_F(MicrocodeOptTest, AsyncSyncChecker_ClassifyAsyncV2)
{
    EXPECT_EQ(ClassifyAsyncV2(MakeLoadFromMem(1, 2, 3, 4, 0)), AsyncKind::kLoad);
    EXPECT_EQ(ClassifyAsyncV2(MakeAdd(1, 2, 3)),               AsyncKind::kNone);
    EXPECT_EQ(ClassifyAsyncV2(MakeLoadImdToX(1, 0x1)),         AsyncKind::kNone);
    EXPECT_EQ(ClassifyAsyncV2(MakeSetCKE(1, 0)),               AsyncKind::kNone);
    EXPECT_EQ(ClassifyAsyncV2(MakeFence()),                    AsyncKind::kNone);
}

TEST_F(MicrocodeOptTest, AsyncSyncChecker_RisksAccumulatedAndDedup)
{
    // Load(setCKEId=0) → Add (RAW xn=1) → Sub (RAW xn=1). 一个 writer, 两个 reader,
    // 应各自登记一条 risk (writer-reader 对不同).
    std::vector<CcuInstr> seq;
    seq.push_back(MakeLoadFromMem(/*dst*/ 1, /*src*/ 20, /*srcTok*/ 21, /*len*/ 22, /*setCKEId*/ 0));
    seq.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 3));
    seq.push_back(MakeAdd(/*xd*/ 4, /*xn*/ 1, /*xm*/ 5));

    AsyncSyncChecker checker(seq);
    EXPECT_EQ(checker.CheckAndAdjust(0, 1, 300u), 300u);
    EXPECT_EQ(checker.CheckAndAdjust(0, 1, 300u), 300u); // 重复调用不重复计入 risks
    EXPECT_EQ(checker.CheckAndAdjust(0, 2, 300u), 300u);
    EXPECT_EQ(checker.Risks().size(), 2u);
    EXPECT_EQ(checker.Risks()[0].writerIdx, 0);
    EXPECT_EQ(checker.Risks()[0].readerIdx, 1);
    EXPECT_EQ(checker.Risks()[0].kind, AsyncKind::kLoad);
    EXPECT_EQ(checker.Risks()[0].writerSetCKEId, 0);
}

TEST_F(MicrocodeOptTest, AsyncSyncChecker_NonAsyncWriterIsSkipped)
{
    // LoadImdToX 属于 opLatency 类别, 不参与 checker; 应原样返回 rawLatency, 且不计入 risks.
    std::vector<CcuInstr> seq;
    seq.push_back(MakeLoadImdToX(/*xn*/ 1, 0x1));
    seq.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 3));

    AsyncSyncChecker checker(seq);
    EXPECT_EQ(checker.CheckAndAdjust(0, 1, 10u), 10u);
    EXPECT_TRUE(checker.Risks().empty());
}

// ────────────── O1 vs O2 microcode dump (脚本对比用) ──────────────
//
// 本 case 不做 EXPECT_*, 仅把 O1/O2 两档下同一输入的优化结果通过 HCCL_INFO 打出来,
// 供 run_ut.sh 脚本抽取并做 diff. 输入构造要点:
//   - RAW hazard 链 (Add 读 xn1/xn5, 需要 opLatency=10 个 cycle)
//   - 若干无依赖 LoadImdToX, 用于 O2 "填洞", O1 只会插 NOP
// 这样 O1 会插满一串 NOP, O2 会重排, 两者输出会明显不同.
TEST_F(MicrocodeOptTest, DumpO1AndO2ForCompare)
{
    auto buildInput = []() {
        CcuInstrInfo input{};
        input.startInstrId = 0;
        input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 1, 1));
        input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 5, 5));
        input.instrVec.push_back(MakeAdd(/*xd*/ 2, /*xn*/ 1, /*xm*/ 5));
        input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 10, 10));
        input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 11, 11));
        input.instrVec.push_back(MakeLoadImdToX(/*xn*/ 12, 12));
        input.instrCount = static_cast<uint16_t>(input.instrVec.size());
        return input;
    };

    auto dumpFn = [](const char *tag, const CcuInstrInfo &info) {
        HCCL_INFO("Optimized CcuInstrInfo %s: startInstrId = %u, instrCount = %u, "
                  "missionStartInstrId = %u, missionInstrCount = %u",
                  tag, info.startInstrId, info.instrCount,
                  info.missionStartInstrId, info.missionInstrCount);
        for (uint16_t idx = 0; idx < info.instrVec.size(); idx++) {
            HCCL_INFO("%s opt %d: %s", tag,
                      info.startInstrId + idx,
                      CcuV2::ParseInstrV2(info.instrVec.data() + idx).c_str());
        }
    };

    for (auto level : {SchedLevel::O1, SchedLevel::O2}) {
        OptimizerOptions o{};
        o.schedLevel       = level;
        o.enableRegRealloc = false; // 只看 sched 差异, 关掉 regalloc 避免额外噪声
        MicrocodeOptimizer opt;
        opt.SetOptions(o);
        opt.SetAllocatedRanges({{RegType::XN, 0, 64}});
        auto out = opt.Optimize(buildInput());
        dumpFn(level == SchedLevel::O1 ? "O1" : "O2", out);
    }
}

}  // namespace
}  // namespace CcuOpt
}  // namespace hcomm
