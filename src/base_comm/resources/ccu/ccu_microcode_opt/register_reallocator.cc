/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: Pass 2 — Register reallocator implementation for V2 microcode.
 */

#include "register_reallocator.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_set>

#include "config/barrier_config.h"

namespace hcomm {
namespace CcuOpt {

namespace {
constexpr uint16_t BANK_NUM  = 16;
constexpr uint8_t  HALF_SIZE = 8;                // 每个 half 覆盖的连续 bank 数
constexpr uint8_t  HALF_NUM  = BANK_NUM / HALF_SIZE;
constexpr uint8_t  HALF_UNSET = 0xFF;            // 表示"该等价类未强制 half (自由或输入冲突)"

inline uint8_t BankOf(uint16_t xnId) { return static_cast<uint8_t>(xnId % BANK_NUM); }
inline uint8_t HalfOfBank(uint8_t bank) { return bank / HALF_SIZE; }
inline uint8_t HalfOf(uint16_t xnId) { return HalfOfBank(BankOf(xnId)); }

inline uint16_t MapOrKeep(const std::unordered_map<uint16_t, uint16_t> &mp, uint16_t v)
{
    auto it = mp.find(v);
    return it == mp.end() ? v : it->second;
}

// 直接修改一条 V2 microcode 中所有 Xn 字段, 通过 mapping 重命名.
// 注意: 对 bit-field 字段 (ClearX.xnId/xmId 都是 15 bit) 必须走 read-modify-write.
void RewriteXnFields(CcuRep::CcuInstr &ins, const std::unordered_map<uint16_t, uint16_t> &mp)
{
    using namespace InstrCodeV2;
    auto map = [&](uint16_t &field) { field = MapOrKeep(mp, field); };

    switch (ins.header.type) {
        case LOAD_TYPE:
            switch (ins.header.code) {
                case LOADSQEARGSTOX_CODE:
                    map(ins.v2.loadSqeArgsToX.xnId);
                    break;
                case LOADIMDTOX_CODE:
                    map(ins.v2.loadImdToX.xnId);
                    break;
                case LOADSTOREX_CODE:
                    map(ins.v2.loadStoreX.xdId);
                    map(ins.v2.loadStoreX.xsId);
                    map(ins.v2.loadStoreX.xsoId);
                    map(ins.v2.loadStoreX.xdoId);
                    break;
                case CLEARX_CODE: {
                    // 15-bit bitfield: 手动 read-modify-write.
                    uint16_t xn = ins.v2.clearX.xnId;
                    uint16_t xm = ins.v2.clearX.xmId;
                    xn = MapOrKeep(mp, xn) & 0x7FFF;
                    xm = MapOrKeep(mp, xm) & 0x7FFF;
                    ins.v2.clearX.xnId = xn;
                    ins.v2.clearX.xmId = xm;
                    break;
                }
                case NOP_CODE:
                    break;
                case LOAD_CODE:
                    map(ins.v2.load.xdId);
                    map(ins.v2.load.xsId);
                    map(ins.v2.load.xstId);
                    map(ins.v2.load.xlId);
                    break;
                case STORE_CODE:
                    map(ins.v2.store.xdId);
                    map(ins.v2.store.xdtId);
                    map(ins.v2.store.xsId);
                    map(ins.v2.store.xlId);
                    map(ins.v2.store.xhId);
                    break;
                case ADD_CODE:
                case SUB_CODE:
                case MUL_CODE:
                case AND_CODE:
                case OR_CODE:
                case XOR_CODE:
                case SHL_CODE:
                case SHR_CODE:
                case POPCNT_CODE:
                    map(ins.v2.operate.xdId);
                    map(ins.v2.operate.xnId);
                    if (ins.v2.operate.parMode == 1) {
                        map(ins.v2.operate.xmId);
                    }
                    break;
                case NOT_CODE:
                    map(ins.v2.operate.xdId);
                    map(ins.v2.operate.xnId);
                    break;
                default:
                    break;
            }
            break;
        case CTRL_TYPE:
            switch (ins.header.code) {
                case LOOP_CODE:
                    map(ins.v2.loop.xmId);
                    map(ins.v2.loop.xnId);
                    map(ins.v2.loop.xpId);
                    break;
                case LOOPGROUP_CODE:
                    map(ins.v2.loopGroup.xnId);
                    map(ins.v2.loopGroup.xmId);
                    map(ins.v2.loopGroup.xpId);
                    break;
                case JMP_CODE:
                    map(ins.v2.jmp.relTarInstrXnId);
                    map(ins.v2.jmp.conditionXnId);
                    map(ins.v2.jmp.expectedXnId);
                    break;
                case WAIT_CODE:
                    map(ins.v2.wait.conditionXnId);
                    map(ins.v2.wait.expectedXnId);
                    break;
                default:
                    break;
            }
            break;
        case TRANS_TYPE:
            switch (ins.header.code) {
                case TRANSLOCMEMTOLOCMS_CODE:
                    map(ins.v2.transLocMemToLocMS.xsId);
                    map(ins.v2.transLocMemToLocMS.xstId);
                    map(ins.v2.transLocMemToLocMS.xlId);
                    map(ins.v2.transLocMemToLocMS.xoId);
                    break;
                case TRANSLOCMSTOLOCMEM_CODE:
                    map(ins.v2.transLocMSToLocMem.xdId);
                    map(ins.v2.transLocMSToLocMem.xdtId);
                    map(ins.v2.transLocMSToLocMem.xlId);
                    map(ins.v2.transLocMSToLocMem.xoId);
                    break;
                case TRANSLOCMSTOLOCMS_CODE:
                    map(ins.v2.transLocMSToLocMS.xlId);
                    map(ins.v2.transLocMSToLocMS.xoId);
                    break;
                case TRANSLOCMEMTOLOCMEM_CODE:
                    map(ins.v2.transLocMemToLocMem.xdId);
                    map(ins.v2.transLocMemToLocMem.xdtId);
                    map(ins.v2.transLocMemToLocMem.xsId);
                    map(ins.v2.transLocMemToLocMem.xstId);
                    map(ins.v2.transLocMemToLocMem.xlId);
                    break;
                case TRANSMEM_CODE:
                    map(ins.v2.transMem.xdId);
                    map(ins.v2.transMem.xdtId);
                    map(ins.v2.transMem.xsId);
                    map(ins.v2.transMem.xstId);
                    map(ins.v2.transMem.xlId);
                    map(ins.v2.transMem.xcId);
                    map(ins.v2.transMem.xnId);
                    map(ins.v2.transMem.xntId);
                    break;
                case SYNCWTX_CODE:
                    map(ins.v2.syncWtX.xdId);
                    map(ins.v2.syncWtX.xdtId);
                    map(ins.v2.syncWtX.xsId);
                    map(ins.v2.syncWtX.xcId);
                    if (ins.v2.syncWtX.notifyValid != 0) {
                        map(ins.v2.syncWtX.xnId);
                        map(ins.v2.syncWtX.xntId);
                    }
                    break;
                case SYNCATX_CODE:
                    map(ins.v2.syncAtX.xdId);
                    map(ins.v2.syncAtX.xdtId);
                    map(ins.v2.syncAtX.xsId);
                    map(ins.v2.syncAtX.xcId);
                    break;
                default:
                    break;
            }
            break;
        case REDUCE_TYPE:
            map(ins.v2.reduce.XnIdLength);
            break;
        default:
            break;
    }
}

std::vector<RegOperand> ExtractXnOps(const CcuRep::CcuInstr &ins)
{
    auto all = ExtractOperandsV2(ins);
    std::vector<RegOperand> out;
    for (const auto &op : all) {
        if (op.type == RegType::XN) out.push_back(op);
    }
    return out;
}

} // namespace

CcuRep::CcuInstrInfo RegisterReallocator::Reallocate(const CcuRep::CcuInstrInfo &input)
{
    stats_ = {};
    CcuRep::CcuInstrInfo out = input; // 拷贝, 后续 in-place 修改 instrVec

    const auto &instrs = out.instrVec;
    const size_t N = instrs.size();

    // ── 阶段 0: 收集所有出现过的 Xn vReg ──
    std::unordered_set<uint16_t> xnVRegs;
    for (size_t i = 0; i < N; ++i) {
        for (const auto &op : ExtractXnOps(instrs[i])) {
            xnVRegs.insert(op.regId);
        }
    }
    stats_.xnVariables = static_cast<uint32_t>(xnVRegs.size());

    // pinned 集合
    std::unordered_set<uint16_t> pinnedXn;
    for (const auto &p : pinned_) {
        if (p.type == RegType::XN) pinnedXn.insert(p.regId);
    }

    // ── 阶段 1: 建干涉图 + Union-Find "同 half 等价类" ──
    // 设计说明:
    //   1) 硬件 Bank Conflict 仅发生在"同一条指令同时读/写多个 Xn 操作数落到同一 Bank"
    //      的场景, 跨指令活跃的两个 vReg 不会互相干扰.
    //   2) 阶段 3 每分配一个 vReg 就从 bankPool 里 erase 掉对应物理编号且永不放回,
    //      因此"两 vReg 不共享同一物理 Xn"已由池子机制天然保证, 无需在干涉图中表达.
    //   3) Half-Bank 约束: 一条指令的所有 Xn 操作数必须同 half. 该约束具传递性
    //      (A-B 同指令, B-C 同指令 => A,B,C 同 half), 因此用 Union-Find 收敛成
    //      若干等价类, 每类整体只能落在 low-half 或 high-half.
    std::unordered_map<uint16_t, std::unordered_set<uint16_t>> ig;
    for (uint16_t v : xnVRegs) ig[v];

    auto addEdge = [&](uint16_t a, uint16_t b) {
        if (a == b) return;
        ig[a].insert(b);
        ig[b].insert(a);
    };

    std::unordered_map<uint16_t, uint16_t> uf;
    for (uint16_t v : xnVRegs) uf[v] = v;
    auto ufFind = [&](uint16_t v) -> uint16_t {
        while (uf[v] != v) {
            uf[v] = uf[uf[v]]; // 路径压缩 (halving)
            v = uf[v];
        }
        return v;
    };
    auto ufUnite = [&](uint16_t a, uint16_t b) {
        uint16_t ra = ufFind(a), rb = ufFind(b);
        if (ra != rb) uf[ra] = rb;
    };

    for (size_t i = 0; i < N; ++i) {
        auto ops = ExtractXnOps(instrs[i]);
        std::vector<uint16_t> uniq;
        for (const auto &op : ops) {
            if (std::find(uniq.begin(), uniq.end(), op.regId) == uniq.end()) {
                uniq.push_back(op.regId);
            }
        }
        for (size_t a = 0; a < uniq.size(); ++a) {
            for (size_t b = a + 1; b < uniq.size(); ++b) {
                addEdge(uniq[a], uniq[b]);
            }
        }
        // 同指令内所有 Xn vReg union 到同一 half-group
        for (size_t k = 1; k < uniq.size(); ++k) {
            ufUnite(uniq[0], uniq[k]);
        }
    }

    // ── 阶段 2: 准备 Bank 池子 ──
    std::vector<std::vector<uint16_t>> bankPool(BANK_NUM);
    for (const auto &rg : ranges_) {
        if (rg.type != RegType::XN) continue;
        for (uint16_t k = 0; k < rg.count; ++k) {
            uint16_t phys = static_cast<uint16_t>(rg.baseId + k);
            bankPool[BankOf(phys)].push_back(phys);
        }
    }
    auto removeFromPool = [&](uint16_t phys) {
        auto &v = bankPool[BankOf(phys)];
        auto it = std::find(v.begin(), v.end(), phys);
        if (it != v.end()) v.erase(it);
    };
    for (uint16_t p : pinnedXn) removeFromPool(p);

    // ── 阶段 2.5: 为每个 half-group 等价类分配 half ──
    // 规则:
    //   (a) 类内含 pinned vReg -> 强制 = pinned 的 half.
    //   (b) 类内 pinned 分处两 half (输入本身就冲突, 硬件无法通过重映射解决)
    //       -> 记 halfBankConflicts, 该类标 HALF_UNSET, 阶段 3 对其放宽 half 约束
    //       (仍走同 bank 规则, 但不强求 low/high).
    //   (c) 自由类按 size 从大到小, 贪心选剩余物理寄存器数更多的 half.
    std::unordered_map<uint16_t, std::vector<uint16_t>> classMembers;
    for (uint16_t v : xnVRegs) classMembers[ufFind(v)].push_back(v);

    std::unordered_map<uint16_t, uint8_t> classHalf; // root -> 0 / 1 / HALF_UNSET
    std::unordered_set<uint16_t>          classConflicted; // 记录已判定 half 冲突的 root, 避免重复处理
    for (auto &kv : classMembers) classHalf[kv.first] = HALF_UNSET;

    // (a)(b) pinned 决定的类
    for (uint16_t p : pinnedXn) {
        if (!xnVRegs.count(p)) continue;
        uint16_t r = ufFind(p);
        if (classConflicted.count(r)) continue; // 已知冲突类, 不再动
        uint8_t h = HalfOf(p);
        auto it = classHalf.find(r);
        if (it->second == HALF_UNSET) {
            it->second = h;
        } else if (it->second != h) {
            // 之前已被别的 pinned 定成另一 half, 现在又出现相反 half 的 pinned
            stats_.halfBankConflicts++;
            classConflicted.insert(r);
            it->second = HALF_UNSET; // 阶段 3 对该类放宽 half 约束
        }
    }

    // (c) 自由类: 按类 size 从大到小, 贪心选剩余余量更大的 half.
    std::vector<size_t> halfBudget(HALF_NUM, 0);
    for (uint8_t b = 0; b < BANK_NUM; ++b) {
        halfBudget[HalfOfBank(b)] += bankPool[b].size();
    }
    // 先扣掉已 pinned-fix 的类里非 pinned 成员的预期消耗, 避免自由类过度乐观.
    for (const auto &kv : classMembers) {
        uint8_t h = classHalf[kv.first];
        if (h >= HALF_NUM) continue;
        size_t nonPinned = 0;
        for (uint16_t v : kv.second) if (!pinnedXn.count(v)) ++nonPinned;
        halfBudget[h] -= std::min(halfBudget[h], nonPinned);
    }

    std::vector<uint16_t> freeClasses;
    freeClasses.reserve(classMembers.size());
    for (const auto &kv : classMembers) {
        if (classHalf[kv.first] >= HALF_NUM) freeClasses.push_back(kv.first);
    }
    std::sort(freeClasses.begin(), freeClasses.end(),
        [&](uint16_t a, uint16_t b) { return classMembers[a].size() > classMembers[b].size(); });
    for (uint16_t r : freeClasses) {
        uint8_t pick = 0;
        for (uint8_t h = 1; h < HALF_NUM; ++h) {
            if (halfBudget[h] > halfBudget[pick]) pick = h;
        }
        classHalf[r] = pick;
        size_t need = classMembers[r].size();
        halfBudget[pick] -= std::min(halfBudget[pick], need);
    }

    // ── 阶段 3: 着色 ──
    std::unordered_map<uint16_t, uint16_t> mapping;
    std::unordered_map<uint16_t, int32_t>  bank;
    for (uint16_t v : xnVRegs) bank[v] = -1;
    for (uint16_t v : pinnedXn) {
        if (xnVRegs.count(v)) {
            bank[v]    = BankOf(v);
            mapping[v] = v;
        }
    }

    std::vector<uint16_t> order;
    order.reserve(xnVRegs.size());
    for (uint16_t v : xnVRegs) {
        if (pinnedXn.count(v)) continue;
        order.push_back(v);
    }
    std::sort(order.begin(), order.end(), [&](uint16_t a, uint16_t b) {
        return ig[a].size() > ig[b].size();
    });

    for (uint16_t v : order) {
        std::unordered_set<uint8_t> usedBanks;
        for (uint16_t u : ig[v]) {
            if (bank[u] >= 0) usedBanks.insert(static_cast<uint8_t>(bank[u]));
        }
        // 由 half-group 决定候选 bank 的搜索窗口. HALF_UNSET 时退化到全区间 [0, BANK_NUM).
        uint8_t myHalf = classHalf[ufFind(v)];
        uint8_t bankLo = 0;
        uint8_t bankHi = BANK_NUM;
        if (myHalf < HALF_NUM) {
            bankLo = static_cast<uint8_t>(myHalf * HALF_SIZE);
            bankHi = static_cast<uint8_t>(bankLo + HALF_SIZE);
        }

        int32_t chosenBank = -1;
        size_t bestSize = 0;
        for (uint8_t b = bankLo; b < bankHi; ++b) {
            if (usedBanks.count(b)) continue;
            if (bankPool[b].empty()) continue;
            if (bankPool[b].size() > bestSize) {
                bestSize = bankPool[b].size();
                chosenBank = b;
            }
        }
        if (chosenBank < 0) {
            // 优先在同 half 内找"冲突最少"的 bank; 若同 half 全空, 才越界到另一 half
            // 以保证至少能拿到物理寄存器, 但会破坏 half 约束 -- 计入 bankConflicts.
            stats_.bankConflicts++;
            int32_t bestNb = INT32_MAX;
            for (uint8_t b = bankLo; b < bankHi; ++b) {
                if (bankPool[b].empty()) continue;
                int32_t nb = 0;
                for (uint16_t u : ig[v]) {
                    if (bank[u] == b) ++nb;
                }
                if (nb < bestNb) {
                    bestNb = nb;
                    chosenBank = b;
                }
            }
            if (chosenBank < 0 && (bankLo != 0 || bankHi != BANK_NUM)) {
                for (uint8_t b = 0; b < BANK_NUM; ++b) {
                    if (b >= bankLo && b < bankHi) continue; // 上一循环已扫过
                    if (bankPool[b].empty()) continue;
                    int32_t nb = 0;
                    for (uint16_t u : ig[v]) {
                        if (bank[u] == b) ++nb;
                    }
                    if (nb < bestNb) {
                        bestNb = nb;
                        chosenBank = b;
                    }
                }
            }
        }
        if (chosenBank < 0) {
            stats_.fallbackNoRemap++;
            mapping[v] = v;
            bank[v]    = BankOf(v);
            continue;
        }
        auto &pool = bankPool[chosenBank];
        size_t pickIdx = 0;
        int32_t bestDist = INT32_MAX;
        for (size_t k = 0; k < pool.size(); ++k) {
            int32_t d = std::abs(static_cast<int32_t>(pool[k]) - static_cast<int32_t>(v));
            if (d < bestDist) { bestDist = d; pickIdx = k; }
        }
        uint16_t phys = pool[pickIdx];
        pool.erase(pool.begin() + static_cast<int32_t>(pickIdx));
        mapping[v] = phys;
        bank[v]    = chosenBank;
        if (phys != v) stats_.xnRemapped++;
    }

    for (uint16_t v : pinnedXn) {
        if (xnVRegs.count(v)) mapping[v] = v;
    }

    // ── 阶段 4: 回写 microcode ──
    for (auto &ins : out.instrVec) {
        RewriteXnFields(ins, mapping);
    }

    return out;
}

} // namespace CcuOpt
} // namespace hcomm
