/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 *
 * V1 CCU offline translation contract.
 */

#ifndef HCOMM_CCU_OFFLINE_TRANSLATE_V1_H
#define HCOMM_CCU_OFFLINE_TRANSLATE_V1_H

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "ccu_common.h"
#include "ccu_instr_info_v1.h"
#include "ccu_rep_base_v1.h"
#include "ccu_res_repo.h"

namespace hcomm {
namespace CcuRep {

struct CcuOfflinePatchSite {
    uint8_t dieId{0};
    uint32_t instrIndex{0};
    std::string fieldName;
    uint8_t bitOffsetInValue{0};
    uint8_t bitWidth{0};
    uint16_t byteOffsetInInstr{0};
    uint8_t bitOffsetInWord{0};
};

enum class CcuOfflineSymbolKind : uint16_t {
    LOC_XN_FROM_POOL = 0,
    LOC_GSA_FROM_POOL,
    LOC_CKE_FROM_POOL,
    LOC_MS_FROM_POOL,
    LOC_XN_FROM_CHANNEL,
    RMT_XN_FROM_CHANNEL,
    LOC_CKE_FROM_CHANNEL,
    RMT_CKE_FROM_CHANNEL,
    CHANNEL_ID,
    RMT_VA_FROM_CHANNEL,
    RMT_TOKEN_FROM_CHANNEL_LAYOUT,
    RMT_MS_FROM_CHANNEL,
    LOC_HBM_FROM_LOCAL,
    LOC_TOKEN_FROM_LOCAL,
    IMMEDIATE,
};

struct CcuOfflineSymbol {
    CcuOfflineSymbolKind kind{CcuOfflineSymbolKind::IMMEDIATE};
    uint8_t dieId{0};
    uint32_t channelKey{0};
    uint32_t index{0};
    bool hasAux{false};
    int64_t aux{-1};
    uint64_t imm{0};
    uint64_t byteSize{0};
    std::vector<CcuOfflinePatchSite> sites;
};

struct CcuOfflinePeerCkeExport {
    uint32_t peerCkeId{0};
    uint8_t ownerDie{0};
    uint32_t localCkeSlot{0};
};

struct CcuOfflinePeerCkeImport {
    uint32_t peerCkeId{0};
    uint8_t patchDie{0};
    uint32_t channelKey{0};
    uint32_t peerRank{0};
    std::vector<CcuOfflinePatchSite> sites;
};

struct CcuOfflineDieProgram {
    std::vector<uint8_t> microcode;
    uint32_t instrCount{0};
    uint32_t entryOffsetInstr{0};
    uint32_t missionInstrCount{0};
};

struct CcuOfflineTranslateResult {
    bool ok{true};
    std::vector<std::string> errors;
    std::array<CcuOfflineDieProgram, CCU_MAX_IODIE_NUM> programs;
    std::vector<CcuOfflineSymbol> symbols;
    std::vector<CcuOfflinePeerCkeExport> peerCkeExports;
    std::vector<CcuOfflinePeerCkeImport> peerCkeImports;
    CcuResReq resReq{};
    std::vector<uint32_t> channelKeys;
    uint32_t taskArgCount{0};
};

struct CcuOfflineTranslateOptions {
    bool inferV1MockSymbols{true};
    bool inferSyncCkePeerImports{true};
    std::array<uint32_t, CCU_MAX_IODIE_NUM> channelKeyByDie{};
    std::array<uint32_t, CCU_MAX_IODIE_NUM> peerRankByDie{};
};

CcuOfflineTranslateResult BuildOfflineTranslateResultV1(
    const CcuInstrInfo &instrInfo,
    uint8_t dieId,
    const CcuResReq &resReq,
    const std::vector<CcuOfflineSymbol> &symbols = {},
    const std::vector<CcuOfflinePeerCkeExport> &peerCkeExports = {},
    const std::vector<CcuOfflinePeerCkeImport> &peerCkeImports = {},
    const std::vector<uint32_t> &channelKeys = {},
    uint32_t taskArgCount = 0,
    const CcuOfflineTranslateOptions &options = CcuOfflineTranslateOptions{});

CcuOfflineTranslateResult TranslateOffline(
    const std::vector<std::shared_ptr<CcuRepBase>> &repVec,
    uint8_t dieId,
    uint16_t startInstrId,
    const CcuResReq &resReq,
    const TransDep &transDep,
    const std::vector<CcuOfflineSymbol> &symbols = {},
    const std::vector<CcuOfflinePeerCkeExport> &peerCkeExports = {},
    const std::vector<CcuOfflinePeerCkeImport> &peerCkeImports = {},
    const std::vector<uint32_t> &channelKeys = {},
    uint32_t taskArgCount = 0,
    bool isFuncBlock = false,
    const CcuOfflineTranslateOptions &options = CcuOfflineTranslateOptions{});

}  // namespace CcuRep
}  // namespace hcomm

#endif  // HCOMM_CCU_OFFLINE_TRANSLATE_V1_H
