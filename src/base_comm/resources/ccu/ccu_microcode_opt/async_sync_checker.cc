/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2026-2026. All rights reserved.
 * Description: Async-instruction explicit-sync checker implementation.
 */

#include "async_sync_checker.h"

#include <algorithm>
#include <sstream>

#include "ccu_log.h"

#include "config/barrier_config.h"

namespace hcomm {
namespace CcuOpt {

namespace {

// 广义"waitCKEId"提取: 只有 SetCKE / ClearCKE 会显式等待某 CKE bit.
// (Wait 指令基于 Xn 值条件, 与 CKE 无直接关联; Fence 单独走 IsFenceV2.)
inline uint16_t ExtractWaitCkeIdV2(const CcuRep::CcuInstr &instr)
{
    using namespace InstrCodeV2;
    if (instr.header.type != CTRL_TYPE) return 0;
    if (instr.header.code == SETCKBIT_CODE)   return instr.v2.setCKE.waitCKEId;
    if (instr.header.code == CLEARCKBIT_CODE) return instr.v2.clearCKE.waitCKEId;
    return 0;
}

inline bool IsFenceV2(const CcuRep::CcuInstr &instr)
{
    using namespace InstrCodeV2;
    return instr.header.type == CTRL_TYPE && instr.header.code == FENCE_CODE;
}

// 复用 barrier_config.h::ExtractCkeFieldsV2 提取指令自身 setCKEId.
inline uint16_t ExtractSetCkeIdV2(const CcuRep::CcuInstr &instr)
{
    uint16_t s = 0;
    uint16_t w = 0;
    ExtractCkeFieldsV2(instr, s, w);
    return s;
}

// 在升序数组 arr 中查找是否存在元素 v 满足 lo < v <= hi.
// 用左开右闭区间是刻意为之: reader 本身若是匹配的同步指令 (例如
// "Load(setCKEId=7) → SetCKE(waitCKEId=7)"), 硬件在 SetCKE 处会阻塞等待 CKE bit 7,
// 也即 Load 的异步完成. 此时 scheduler 无需为 (writer, reader) 补 NOP, 语义上等价于
// "reader 位置也算一次同步覆盖". 若 arr 中的元素恰好等于 reader 位置, 我们仍视为覆盖.
inline bool HasInLeftOpen(const std::vector<uint16_t> &arr, uint16_t lo, uint16_t hi)
{
    if (arr.empty()) return false;
    auto it = std::upper_bound(arr.begin(), arr.end(), lo);
    return it != arr.end() && *it <= hi;
}

} // namespace

const char *AsyncKindName(AsyncKind k)
{
    switch (k) {
        case AsyncKind::kLoad:   return "load";
        case AsyncKind::kStore:  return "store";
        case AsyncKind::kTrans:  return "trans";
        case AsyncKind::kReduce: return "reduce";
        case AsyncKind::kNone:   default: return "none";
    }
}

AsyncKind ClassifyAsyncV2(const CcuRep::CcuInstr &instr)
{
    // 分类口径与 GetRawLatencyV2 严格对齐: 走 loadLatency / storeLatency / transLatency /
    // reduceLatency 的指令才被视作"启发式 async"; opLatency / ctrlLatency 是确定型, 不参与检查.
    using namespace InstrCodeV2;
    switch (instr.header.type) {
        case LOAD_TYPE: {
            switch (instr.header.code) {
                case LOADSQEARGSTOX_CODE:
                case LOAD_CODE:
                case LOADSTOREX_CODE:
                    return AsyncKind::kLoad;
                case STORE_CODE:
                case STOREX_CODE:
                    return AsyncKind::kStore;
                default:
                    return AsyncKind::kNone;
            }
        }
        case TRANS_TYPE:
            return AsyncKind::kTrans;
        case REDUCE_TYPE:
            return AsyncKind::kReduce;
        default:
            return AsyncKind::kNone;
    }
}

AsyncSyncChecker::AsyncSyncChecker(const std::vector<CcuRep::CcuInstr> &instrVec)
    : instrVec_(instrVec)
{
    const size_t n = instrVec_.size();
    for (uint16_t i = 0; i < n; ++i) {
        const auto &ins = instrVec_[i];
        uint16_t wait = ExtractWaitCkeIdV2(ins);
        if (wait != 0) {
            syncByCke_[wait].push_back(i);
        }
        if (IsFenceV2(ins)) {
            fenceIdx_.push_back(i);
        }
    }
    // 每个 CKE bit 的 wait 位置数组按插入顺序 (即 i 升序) 已经有序; 但保险起见排序.
    for (auto &kv : syncByCke_) {
        std::sort(kv.second.begin(), kv.second.end());
    }
}

bool AsyncSyncChecker::IsCovered(uint16_t writerIdx, uint16_t readerIdx, uint16_t setCKEId) const
{
    // Fence 覆盖所有 CKE. Fence 本身无操作数, 不会作为 RAW reader 出现, 因此右端点是否
    // 包含在语义上不影响, 这里与 CKE 分支保持一致用 (writer, reader].
    if (HasInLeftOpen(fenceIdx_, writerIdx, readerIdx)) return true;
    // writer 自身没有 setCKEId → 无法被下游任何 wait 精确等到.
    if (setCKEId == 0) return false;
    auto it = syncByCke_.find(setCKEId);
    if (it == syncByCke_.end()) return false;
    // 同样用 (writer, reader]: reader 若恰好是 SetCKE/ClearCKE 且 waitCKEId 匹配 writer 的
    // setCKEId, reader 位置也算一次覆盖 (硬件让 reader 自身阻塞到 writer 异步完成).
    return HasInLeftOpen(it->second, writerIdx, readerIdx);
}

uint32_t AsyncSyncChecker::CheckAndAdjust(uint16_t writerIdx, uint16_t readerIdx,
                                          uint32_t rawLatencyIfUnsynced)
{
    // 越界防御 (writer / reader 应始终在 instrVec_ 范围内, 但对外接口保守处理).
    if (writerIdx >= instrVec_.size() || readerIdx >= instrVec_.size()) {
        return rawLatencyIfUnsynced;
    }
    AsyncKind kind = ClassifyAsyncV2(instrVec_[writerIdx]);
    if (kind == AsyncKind::kNone) {
        return rawLatencyIfUnsynced; // 不属于启发式 async, 不介入.
    }
    uint16_t setId = ExtractSetCkeIdV2(instrVec_[writerIdx]);
    if (IsCovered(writerIdx, readerIdx, setId)) {
        return 0; // 已同步 → 硬件保证一致, 无需 NOP.
    }
    uint32_t key = (static_cast<uint32_t>(writerIdx) << 16)
                 | static_cast<uint32_t>(readerIdx);
    if (seen_.insert(key).second) {
        risks_.push_back(AsyncSyncRisk{writerIdx, readerIdx, kind, setId});
    }
    return rawLatencyIfUnsynced;
}

void AsyncSyncChecker::LogRisks(const char *contextTag) const
{
    if (risks_.empty()) return;

    constexpr size_t kMaxListed = 8;
    std::ostringstream oss;
    size_t listed = std::min(kMaxListed, risks_.size());
    for (size_t i = 0; i < listed; ++i) {
        const auto &r = risks_[i];
        if (i > 0) oss << "; ";
        oss << "kept[" << r.writerIdx << "](" << AsyncKindName(r.kind)
            << ", setCKEId=" << r.writerSetCKEId << ") -> kept[" << r.readerIdx << "]";
    }
    if (risks_.size() > kMaxListed) {
        oss << "; ... (+" << (risks_.size() - kMaxListed) << " more)";
    }

    // WARNING 语义: 依赖启发式 latency 是不安全的, 但当前仍按启发式补 NOP 保底.
    // 上游生成 microcode 的模块应显式在 async 指令上填 setCKEId, 并在其消费者之前
    // 追加 SetCKE/ClearCKE waitCKEId (或 Fence), 才能得到硬件保证的正确性.
    HCCL_WARNING("[CcuMicrocodeOpt][%s] %zu async RAW edge(s) rely on heuristic latency "
                 "(loadLatency/storeLatency/transLatency/reduceLatency) instead of explicit "
                 "set/clear CKE synchronization. Correctness is not guaranteed by the hardware "
                 "if actual write-back is slower than the heuristic. Details: %s",
                 contextTag == nullptr ? "" : contextTag,
                 risks_.size(),
                 oss.str().c_str());
}

} // namespace CcuOpt
} // namespace hcomm
