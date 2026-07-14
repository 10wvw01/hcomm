/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "async_sync_checker.h"

#include <algorithm>
#include <sstream>

#include "ccu_log.h"

#include "config/barrier_config.h"

namespace hcomm {
namespace CcuOpt {

namespace {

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

inline uint16_t ExtractSetCkeIdV2(const CcuRep::CcuInstr &instr)
{
    uint16_t s = 0;
    uint16_t w = 0;
    ExtractCkeFieldsV2(instr, s, w);
    return s;
}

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
    if (HasInLeftOpen(fenceIdx_, writerIdx, readerIdx)) return true;
    if (setCKEId == 0) return false;
    auto it = syncByCke_.find(setCKEId);
    if (it == syncByCke_.end()) return false;
    return HasInLeftOpen(it->second, writerIdx, readerIdx);
}

uint32_t AsyncSyncChecker::CheckAndAdjust(uint16_t writerIdx, uint16_t readerIdx,
                                          uint32_t rawLatencyIfUnsynced)
{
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
