/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 */

#include "hcomm/ccu/ccu_offline_translate_v1.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <memory>
#include <unordered_map>

#include "../ccu_representation/reps/translator/ccu_rep_translator_v1.h"
#include "ccu_rep_reference_manager_v1.h"

namespace hcomm {
namespace CcuRep {
namespace {

constexpr uint16_t LOAD_TYPE = 0x0;
constexpr uint16_t CTRL_TYPE = 0x1;
constexpr uint16_t TRANS_TYPE = 0x2;
constexpr uint16_t REDUCE_TYPE = 0x3;

constexpr uint16_t LOADSQEARGSTOGSA_CODE = 0x0;
constexpr uint16_t LOADSQEARGSTOXN_CODE = 0x1;
constexpr uint16_t LOADIMDTOGSA_CODE = 0x2;
constexpr uint16_t LOADIMDTOXN_CODE = 0x3;
constexpr uint16_t LOADGSAXN_CODE = 0x4;
constexpr uint16_t LOADGSAGSA_CODE = 0x5;
constexpr uint16_t LOADXX_CODE = 0x6;

constexpr uint16_t LOOP_CODE = 0x0;
constexpr uint16_t LOOPGROUP_CODE = 0x1;
constexpr uint16_t SETCKE_CODE = 0x2;
constexpr uint16_t CLEARCKE_CODE = 0x4;
constexpr uint16_t JMP_CODE = 0x5;

constexpr uint16_t TRANSLOCMEMTOLOCMS_CODE = 0x0;
constexpr uint16_t TRANSRMTMEMTOLOCMS_CODE = 0x1;
constexpr uint16_t TRANSLOCMSTOLOCMEM_CODE = 0x2;
constexpr uint16_t TRANSLOCMSTORMTMEM_CODE = 0x3;
constexpr uint16_t TRANSRMTMSTOLOCMEM_CODE = 0x4;
constexpr uint16_t TRANSLOCMSTOLOCMS_CODE = 0x5;
constexpr uint16_t TRANSRMTMSTOLOCMS_CODE = 0x6;
constexpr uint16_t TRANSLOCMSTORMTMS_CODE = 0x7;
constexpr uint16_t TRANSRMTMEMTOLOCMEM_CODE = 0x8;
constexpr uint16_t TRANSLOCMEMTORMTMEM_CODE = 0x9;
constexpr uint16_t TRANSLOCMEMTOLOCMEM_CODE = 0xa;
constexpr uint16_t SYNCCKE_CODE = 0xb;
constexpr uint16_t SYNCGSA_CODE = 0xc;
constexpr uint16_t SYNCXN_CODE = 0xd;

constexpr uint16_t ADD_CODE = 0x0;
constexpr uint16_t MAX_CODE = 0x1;
constexpr uint16_t MIN_CODE = 0x2;
constexpr uint16_t INVALID_VIRTUAL_ID = 0xffff;

struct CompactIds {
    std::unordered_map<uint32_t, uint32_t> xn;
    std::unordered_map<uint32_t, uint32_t> gsa;
    std::unordered_map<uint32_t, uint32_t> cke;
    std::unordered_map<uint32_t, uint32_t> ms;
};

uint32_t Compact(std::unordered_map<uint32_t, uint32_t> &ids, uint32_t rawId)
{
    auto it = ids.find(rawId);
    if (it != ids.end()) {
        return it->second;
    }
    const uint32_t compactId = static_cast<uint32_t>(ids.size());
    ids.emplace(rawId, compactId);
    return compactId;
}

CcuOfflinePatchSite Site(uint8_t dieId, uint32_t instrIndex, const std::string &fieldName, size_t byteOffset)
{
    return CcuOfflinePatchSite{
        dieId,
        instrIndex,
        fieldName,
        0,
        16,
        static_cast<uint16_t>(byteOffset),
        0,
    };
}

void AddSymbol(std::vector<CcuOfflineSymbol> &symbols, CcuOfflineSymbolKind kind, uint8_t dieId,
               uint32_t channelKey, uint32_t index, const CcuOfflinePatchSite &site)
{
    CcuOfflineSymbol symbol{};
    symbol.kind = kind;
    symbol.dieId = dieId;
    symbol.channelKey = channelKey;
    symbol.index = index;
    symbol.sites.push_back(site);
    symbols.push_back(std::move(symbol));
}

void AddPoolSymbol(std::vector<CcuOfflineSymbol> &symbols, CompactIds &compactIds,
                   CcuOfflineSymbolKind kind, uint8_t dieId, uint32_t rawId,
                   const CcuOfflinePatchSite &site)
{
    if (rawId == INVALID_VIRTUAL_ID) {
        return;
    }
    uint32_t index = 0;
    switch (kind) {
        case CcuOfflineSymbolKind::LOC_XN_FROM_POOL:
            index = Compact(compactIds.xn, rawId);
            break;
        case CcuOfflineSymbolKind::LOC_GSA_FROM_POOL:
            index = Compact(compactIds.gsa, rawId);
            break;
        case CcuOfflineSymbolKind::LOC_CKE_FROM_POOL:
            index = Compact(compactIds.cke, rawId);
            break;
        case CcuOfflineSymbolKind::LOC_MS_FROM_POOL:
            index = Compact(compactIds.ms, rawId);
            break;
        default:
            return;
    }
    AddSymbol(symbols, kind, dieId, 0, index, site);
}

void AddChannelSymbol(std::vector<CcuOfflineSymbol> &symbols, CcuOfflineSymbolKind kind,
                      uint8_t dieId, uint32_t channelKey, uint32_t index,
                      const CcuOfflinePatchSite &site)
{
    AddSymbol(symbols, kind, dieId, channelKey, index, site);
}

void AddPeerCkeImport(std::vector<CcuOfflinePeerCkeImport> &imports, uint8_t dieId,
                      uint32_t channelKey, uint32_t peerRank, uint32_t peerCkeId,
                      const CcuOfflinePatchSite &site)
{
    CcuOfflinePeerCkeImport imported{};
    imported.peerCkeId = peerCkeId;
    imported.patchDie = dieId;
    imported.channelKey = channelKey;
    imported.peerRank = peerRank;
    imported.sites.push_back(site);
    imports.push_back(std::move(imported));
}

void AddPeerCkeExport(std::vector<CcuOfflinePeerCkeExport> &exports, uint8_t ownerDie,
                      uint32_t peerCkeId, uint32_t localCkeSlot)
{
    if (peerCkeId == INVALID_VIRTUAL_ID) {
        return;
    }
    for (const auto &exported : exports) {
        if (exported.ownerDie == ownerDie && exported.peerCkeId == peerCkeId) {
            return;
        }
    }
    CcuOfflinePeerCkeExport exported{};
    exported.ownerDie = ownerDie;
    exported.peerCkeId = peerCkeId;
    exported.localCkeSlot = localCkeSlot;
    exports.push_back(std::move(exported));
}

void AddPeerCkeExports(std::vector<CcuOfflinePeerCkeExport> &exports, uint8_t ownerDie,
                       const std::unordered_map<uint32_t, uint32_t> &ckeSlots)
{
    for (const auto &kv : ckeSlots) {
        AddPeerCkeExport(exports, ownerDie, kv.first, kv.second);
    }
}

void AddActiveCke(std::vector<CcuOfflineSymbol> &symbols, CompactIds &compactIds,
                  uint8_t dieId, uint32_t ckeId, uint32_t mask,
                  const CcuOfflinePatchSite &site)
{
    if (mask == 0) {
        return;
    }
    AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_CKE_FROM_POOL, dieId, ckeId, site);
}

void AddActivePeerCke(std::vector<CcuOfflinePeerCkeImport> &imports, uint8_t dieId,
                      uint32_t channelKey, uint32_t peerRank, uint32_t peerCkeId,
                      uint32_t mask, const CcuOfflinePatchSite &site)
{
    if (mask == 0) {
        return;
    }
    AddPeerCkeImport(imports, dieId, channelKey, peerRank, peerCkeId, site);
}

void AddCommonSetWaitCke(const CcuInstr &instr, uint8_t dieId, uint32_t instrIndex,
                         std::vector<CcuOfflineSymbol> &symbols, CompactIds &compactIds,
                         size_t setOffset, size_t waitOffset)
{
    const auto &setCKE = instr.v1.setCKE;
    AddActiveCke(symbols, compactIds, dieId, setCKE.setCKEId, setCKE.setCKEMask,
                 Site(dieId, instrIndex, "setCKEId", setOffset));
    AddActiveCke(symbols, compactIds, dieId, setCKE.waitCKEId, setCKE.waitCKEMask,
                 Site(dieId, instrIndex, "waitCKEId", waitOffset));
}

void AnalyzeV1LoadInstr(const CcuInstr &instr, uint8_t dieId, uint32_t instrIndex,
                        std::vector<CcuOfflineSymbol> &symbols, CompactIds &compactIds)
{
    switch (instr.header.code) {
        case LOADSQEARGSTOGSA_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.loadSqeArgsToGSA.gsaId,
                          Site(dieId, instrIndex, "gsaId", offsetof(CcuInstr, v1.loadSqeArgsToGSA.gsaId)));
            break;
        case LOADSQEARGSTOXN_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.loadSqeArgsToXn.xnId,
                          Site(dieId, instrIndex, "xnId", offsetof(CcuInstr, v1.loadSqeArgsToXn.xnId)));
            break;
        case LOADIMDTOGSA_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.loadImdToGSA.gsaId,
                          Site(dieId, instrIndex, "gsaId", offsetof(CcuInstr, v1.loadImdToGSA.gsaId)));
            break;
        case LOADIMDTOXN_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.loadImdToXn.xnId,
                          Site(dieId, instrIndex, "xnId", offsetof(CcuInstr, v1.loadImdToXn.xnId)));
            break;
        case LOADGSAXN_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.loadGSAXn.gsAdId,
                          Site(dieId, instrIndex, "gsAdId", offsetof(CcuInstr, v1.loadGSAXn.gsAdId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.loadGSAXn.gsAmId,
                          Site(dieId, instrIndex, "gsAmId", offsetof(CcuInstr, v1.loadGSAXn.gsAmId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.loadGSAXn.xnId,
                          Site(dieId, instrIndex, "xnId", offsetof(CcuInstr, v1.loadGSAXn.xnId)));
            break;
        case LOADGSAGSA_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.loadGSAGSA.gsAdId,
                          Site(dieId, instrIndex, "gsAdId", offsetof(CcuInstr, v1.loadGSAGSA.gsAdId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.loadGSAGSA.gsAmId,
                          Site(dieId, instrIndex, "gsAmId", offsetof(CcuInstr, v1.loadGSAGSA.gsAmId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.loadGSAGSA.gsAnId,
                          Site(dieId, instrIndex, "gsAnId", offsetof(CcuInstr, v1.loadGSAGSA.gsAnId)));
            break;
        case LOADXX_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.loadXX.xdId,
                          Site(dieId, instrIndex, "xdId", offsetof(CcuInstr, v1.loadXX.xdId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.loadXX.xmId,
                          Site(dieId, instrIndex, "xmId", offsetof(CcuInstr, v1.loadXX.xmId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.loadXX.xnId,
                          Site(dieId, instrIndex, "xnId", offsetof(CcuInstr, v1.loadXX.xnId)));
            break;
        default:
            break;
    }
}

void AnalyzeV1CtrlInstr(const CcuInstr &instr, uint8_t dieId, uint32_t instrIndex,
                        std::vector<CcuOfflineSymbol> &symbols, CompactIds &compactIds)
{
    switch (instr.header.code) {
        case LOOP_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.loop.xnId,
                          Site(dieId, instrIndex, "xnId", offsetof(CcuInstr, v1.loop.xnId)));
            break;
        case LOOPGROUP_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.loopGroup.xnId,
                          Site(dieId, instrIndex, "xnId", offsetof(CcuInstr, v1.loopGroup.xnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.loopGroup.xmId,
                          Site(dieId, instrIndex, "xmId", offsetof(CcuInstr, v1.loopGroup.xmId)));
            break;
        case SETCKE_CODE:
            AddCommonSetWaitCke(instr, dieId, instrIndex, symbols, compactIds,
                                offsetof(CcuInstr, v1.setCKE.setCKEId),
                                offsetof(CcuInstr, v1.setCKE.waitCKEId));
            break;
        case CLEARCKE_CODE:
            AddActiveCke(symbols, compactIds, dieId, instr.v1.clearCKE.clearCKEId, instr.v1.clearCKE.clearMask,
                         Site(dieId, instrIndex, "clearCKEId", offsetof(CcuInstr, v1.clearCKE.clearCKEId)));
            AddActiveCke(symbols, compactIds, dieId, instr.v1.clearCKE.waitCKEId, instr.v1.clearCKE.waitCKEMask,
                         Site(dieId, instrIndex, "waitCKEId", offsetof(CcuInstr, v1.clearCKE.waitCKEId)));
            break;
        case JMP_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.jmp.dstInstrXnId,
                          Site(dieId, instrIndex, "dstInstrXnId", offsetof(CcuInstr, v1.jmp.dstInstrXnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.jmp.conditionXnId,
                          Site(dieId, instrIndex, "conditionXnId", offsetof(CcuInstr, v1.jmp.conditionXnId)));
            break;
        default:
            break;
    }
}

void AnalyzeV1TransCommonCke(uint8_t dieId, uint32_t instrIndex, std::vector<CcuOfflineSymbol> &symbols,
                             CompactIds &compactIds,
                             uint32_t setCKEId, uint32_t setMask, size_t setOffset,
                             uint32_t waitCKEId, uint32_t waitMask, size_t waitOffset)
{
    AddActiveCke(symbols, compactIds, dieId, setCKEId, setMask, Site(dieId, instrIndex, "setCKEId", setOffset));
    AddActiveCke(symbols, compactIds, dieId, waitCKEId, waitMask, Site(dieId, instrIndex, "waitCKEId", waitOffset));
}

void AnalyzeV1TransInstr(const CcuInstr &instr, uint8_t dieId, uint32_t instrIndex, uint32_t channelKey,
                         uint32_t peerRank, bool inferSyncCkePeerImports,
                         std::vector<CcuOfflineSymbol> &symbols,
                         std::vector<CcuOfflinePeerCkeImport> &peerCkeImports,
                         CompactIds &compactIds)
{
    switch (instr.header.code) {
        case TRANSLOCMEMTOLOCMS_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_MS_FROM_POOL, dieId,
                          instr.v1.transLocMemToLocMS.locMSId,
                          Site(dieId, instrIndex, "locMSId", offsetof(CcuInstr, v1.transLocMemToLocMS.locMSId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.transLocMemToLocMS.locGSAId,
                          Site(dieId, instrIndex, "locGSAId", offsetof(CcuInstr, v1.transLocMemToLocMS.locGSAId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMemToLocMS.locXnId,
                          Site(dieId, instrIndex, "locXnId", offsetof(CcuInstr, v1.transLocMemToLocMS.locXnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMemToLocMS.lengthXnId,
                          Site(dieId, instrIndex, "lengthXnId", offsetof(CcuInstr, v1.transLocMemToLocMS.lengthXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.transLocMemToLocMS.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.transLocMemToLocMS.channelId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.transLocMemToLocMS.setCKEId, instr.v1.transLocMemToLocMS.setCKEMask,
                                    offsetof(CcuInstr, v1.transLocMemToLocMS.setCKEId),
                                    instr.v1.transLocMemToLocMS.waitCKEId, instr.v1.transLocMemToLocMS.waitCKEMask,
                                    offsetof(CcuInstr, v1.transLocMemToLocMS.waitCKEId));
            break;
        case TRANSRMTMEMTOLOCMS_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_MS_FROM_POOL, dieId,
                          instr.v1.transRmtMemToLocMS.locMSId,
                          Site(dieId, instrIndex, "locMSId", offsetof(CcuInstr, v1.transRmtMemToLocMS.locMSId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.transRmtMemToLocMS.rmtGSAId,
                          Site(dieId, instrIndex, "rmtGSAId", offsetof(CcuInstr, v1.transRmtMemToLocMS.rmtGSAId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transRmtMemToLocMS.rmtXnId,
                          Site(dieId, instrIndex, "rmtXnId", offsetof(CcuInstr, v1.transRmtMemToLocMS.rmtXnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transRmtMemToLocMS.lengthXnId,
                          Site(dieId, instrIndex, "lengthXnId", offsetof(CcuInstr, v1.transRmtMemToLocMS.lengthXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.transRmtMemToLocMS.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.transRmtMemToLocMS.channelId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.transRmtMemToLocMS.setCKEId, instr.v1.transRmtMemToLocMS.setCKEMask,
                                    offsetof(CcuInstr, v1.transRmtMemToLocMS.setCKEId),
                                    instr.v1.transRmtMemToLocMS.waitCKEId, instr.v1.transRmtMemToLocMS.waitCKEMask,
                                    offsetof(CcuInstr, v1.transRmtMemToLocMS.waitCKEId));
            break;
        case TRANSLOCMSTOLOCMEM_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.transLocMSToLocMem.locGSAId,
                          Site(dieId, instrIndex, "locGSAId", offsetof(CcuInstr, v1.transLocMSToLocMem.locGSAId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMSToLocMem.locXnId,
                          Site(dieId, instrIndex, "locXnId", offsetof(CcuInstr, v1.transLocMSToLocMem.locXnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_MS_FROM_POOL, dieId,
                          instr.v1.transLocMSToLocMem.locMSId,
                          Site(dieId, instrIndex, "locMSId", offsetof(CcuInstr, v1.transLocMSToLocMem.locMSId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMSToLocMem.lengthXnId,
                          Site(dieId, instrIndex, "lengthXnId", offsetof(CcuInstr, v1.transLocMSToLocMem.lengthXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.transLocMSToLocMem.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.transLocMSToLocMem.channelId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.transLocMSToLocMem.setCKEId, instr.v1.transLocMSToLocMem.setCKEMask,
                                    offsetof(CcuInstr, v1.transLocMSToLocMem.setCKEId),
                                    instr.v1.transLocMSToLocMem.waitCKEId, instr.v1.transLocMSToLocMem.waitCKEMask,
                                    offsetof(CcuInstr, v1.transLocMSToLocMem.waitCKEId));
            break;
        case TRANSLOCMSTORMTMEM_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.transLocMSToRmtMem.rmtGSAId,
                          Site(dieId, instrIndex, "rmtGSAId", offsetof(CcuInstr, v1.transLocMSToRmtMem.rmtGSAId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMSToRmtMem.rmtXnId,
                          Site(dieId, instrIndex, "rmtXnId", offsetof(CcuInstr, v1.transLocMSToRmtMem.rmtXnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_MS_FROM_POOL, dieId,
                          instr.v1.transLocMSToRmtMem.locMSId,
                          Site(dieId, instrIndex, "locMSId", offsetof(CcuInstr, v1.transLocMSToRmtMem.locMSId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMSToRmtMem.lengthXnId,
                          Site(dieId, instrIndex, "lengthXnId", offsetof(CcuInstr, v1.transLocMSToRmtMem.lengthXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.transLocMSToRmtMem.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.transLocMSToRmtMem.channelId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.transLocMSToRmtMem.setCKEId, instr.v1.transLocMSToRmtMem.setCKEMask,
                                    offsetof(CcuInstr, v1.transLocMSToRmtMem.setCKEId),
                                    instr.v1.transLocMSToRmtMem.waitCKEId, instr.v1.transLocMSToRmtMem.waitCKEMask,
                                    offsetof(CcuInstr, v1.transLocMSToRmtMem.waitCKEId));
            break;
        case TRANSRMTMSTOLOCMEM_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.transRmtMSToLocMem.locGSAId,
                          Site(dieId, instrIndex, "locGSAId", offsetof(CcuInstr, v1.transRmtMSToLocMem.locGSAId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transRmtMSToLocMem.locXnId,
                          Site(dieId, instrIndex, "locXnId", offsetof(CcuInstr, v1.transRmtMSToLocMem.locXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::RMT_MS_FROM_CHANNEL, dieId, channelKey,
                             instr.v1.transRmtMSToLocMem.rmtMSId,
                             Site(dieId, instrIndex, "rmtMSId", offsetof(CcuInstr, v1.transRmtMSToLocMem.rmtMSId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transRmtMSToLocMem.lengthXnId,
                          Site(dieId, instrIndex, "lengthXnId", offsetof(CcuInstr, v1.transRmtMSToLocMem.lengthXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.transRmtMSToLocMem.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.transRmtMSToLocMem.channelId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.transRmtMSToLocMem.setCKEId, instr.v1.transRmtMSToLocMem.setCKEMask,
                                    offsetof(CcuInstr, v1.transRmtMSToLocMem.setCKEId),
                                    instr.v1.transRmtMSToLocMem.waitCKEId, instr.v1.transRmtMSToLocMem.waitCKEMask,
                                    offsetof(CcuInstr, v1.transRmtMSToLocMem.waitCKEId));
            break;
        case TRANSLOCMSTOLOCMS_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_MS_FROM_POOL, dieId,
                          instr.v1.transLocMSToLocMS.dstMSId,
                          Site(dieId, instrIndex, "dstMSId", offsetof(CcuInstr, v1.transLocMSToLocMS.dstMSId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_MS_FROM_POOL, dieId,
                          instr.v1.transLocMSToLocMS.srcMSId,
                          Site(dieId, instrIndex, "srcMSId", offsetof(CcuInstr, v1.transLocMSToLocMS.srcMSId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMSToLocMS.lengthXnId,
                          Site(dieId, instrIndex, "lengthXnId", offsetof(CcuInstr, v1.transLocMSToLocMS.lengthXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.transLocMSToLocMS.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.transLocMSToLocMS.channelId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.transLocMSToLocMS.setCKEId, instr.v1.transLocMSToLocMS.setCKEMask,
                                    offsetof(CcuInstr, v1.transLocMSToLocMS.setCKEId),
                                    instr.v1.transLocMSToLocMS.waitCKEId, instr.v1.transLocMSToLocMS.waitCKEMask,
                                    offsetof(CcuInstr, v1.transLocMSToLocMS.waitCKEId));
            break;
        case TRANSRMTMSTOLOCMS_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_MS_FROM_POOL, dieId,
                          instr.v1.transRmtMSToLocMS.locMSId,
                          Site(dieId, instrIndex, "locMSId", offsetof(CcuInstr, v1.transRmtMSToLocMS.locMSId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::RMT_MS_FROM_CHANNEL, dieId, channelKey,
                             instr.v1.transRmtMSToLocMS.rmtMSId,
                             Site(dieId, instrIndex, "rmtMSId", offsetof(CcuInstr, v1.transRmtMSToLocMS.rmtMSId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transRmtMSToLocMS.lengthXnId,
                          Site(dieId, instrIndex, "lengthXnId", offsetof(CcuInstr, v1.transRmtMSToLocMS.lengthXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.transRmtMSToLocMS.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.transRmtMSToLocMS.channelId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.transRmtMSToLocMS.setCKEId, instr.v1.transRmtMSToLocMS.setCKEMask,
                                    offsetof(CcuInstr, v1.transRmtMSToLocMS.setCKEId),
                                    instr.v1.transRmtMSToLocMS.waitCKEId, instr.v1.transRmtMSToLocMS.waitCKEMask,
                                    offsetof(CcuInstr, v1.transRmtMSToLocMS.waitCKEId));
            break;
        case TRANSLOCMSTORMTMS_CODE:
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::RMT_MS_FROM_CHANNEL, dieId, channelKey,
                             instr.v1.transLocMSToRmtMS.rmtMSId,
                             Site(dieId, instrIndex, "rmtMSId", offsetof(CcuInstr, v1.transLocMSToRmtMS.rmtMSId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_MS_FROM_POOL, dieId,
                          instr.v1.transLocMSToRmtMS.locMSId,
                          Site(dieId, instrIndex, "locMSId", offsetof(CcuInstr, v1.transLocMSToRmtMS.locMSId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMSToRmtMS.lengthXnId,
                          Site(dieId, instrIndex, "lengthXnId", offsetof(CcuInstr, v1.transLocMSToRmtMS.lengthXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.transLocMSToRmtMS.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.transLocMSToRmtMS.channelId)));
            AddActivePeerCke(peerCkeImports, dieId, channelKey, peerRank,
                             instr.v1.transLocMSToRmtMS.setRmtCKEId,
                             instr.v1.transLocMSToRmtMS.setRmtCKEMask,
                             Site(dieId, instrIndex, "setRmtCKEId",
                                  offsetof(CcuInstr, v1.transLocMSToRmtMS.setRmtCKEId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.transLocMSToRmtMS.setCKEId, instr.v1.transLocMSToRmtMS.setCKEMask,
                                    offsetof(CcuInstr, v1.transLocMSToRmtMS.setCKEId),
                                    instr.v1.transLocMSToRmtMS.waitCKEId, instr.v1.transLocMSToRmtMS.waitCKEMask,
                                    offsetof(CcuInstr, v1.transLocMSToRmtMS.waitCKEId));
            break;
        case TRANSRMTMEMTOLOCMEM_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.transRmtMemToLocMem.locGSAId,
                          Site(dieId, instrIndex, "locGSAId", offsetof(CcuInstr, v1.transRmtMemToLocMem.locGSAId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transRmtMemToLocMem.locXnId,
                          Site(dieId, instrIndex, "locXnId", offsetof(CcuInstr, v1.transRmtMemToLocMem.locXnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.transRmtMemToLocMem.rmtGSAId,
                          Site(dieId, instrIndex, "rmtGSAId", offsetof(CcuInstr, v1.transRmtMemToLocMem.rmtGSAId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transRmtMemToLocMem.rmtXnId,
                          Site(dieId, instrIndex, "rmtXnId", offsetof(CcuInstr, v1.transRmtMemToLocMem.rmtXnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transRmtMemToLocMem.lengthXnId,
                          Site(dieId, instrIndex, "lengthXnId", offsetof(CcuInstr, v1.transRmtMemToLocMem.lengthXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.transRmtMemToLocMem.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.transRmtMemToLocMem.channelId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.transRmtMemToLocMem.setCKEId, instr.v1.transRmtMemToLocMem.setCKEMask,
                                    offsetof(CcuInstr, v1.transRmtMemToLocMem.setCKEId),
                                    instr.v1.transRmtMemToLocMem.waitCKEId, instr.v1.transRmtMemToLocMem.waitCKEMask,
                                    offsetof(CcuInstr, v1.transRmtMemToLocMem.waitCKEId));
            break;
        case TRANSLOCMEMTORMTMEM_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.transLocMemToRmtMem.rmtGSAId,
                          Site(dieId, instrIndex, "rmtGSAId", offsetof(CcuInstr, v1.transLocMemToRmtMem.rmtGSAId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMemToRmtMem.rmtXnId,
                          Site(dieId, instrIndex, "rmtXnId", offsetof(CcuInstr, v1.transLocMemToRmtMem.rmtXnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.transLocMemToRmtMem.locGSAId,
                          Site(dieId, instrIndex, "locGSAId", offsetof(CcuInstr, v1.transLocMemToRmtMem.locGSAId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMemToRmtMem.locXnId,
                          Site(dieId, instrIndex, "locXnId", offsetof(CcuInstr, v1.transLocMemToRmtMem.locXnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMemToRmtMem.lengthXnId,
                          Site(dieId, instrIndex, "lengthXnId", offsetof(CcuInstr, v1.transLocMemToRmtMem.lengthXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.transLocMemToRmtMem.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.transLocMemToRmtMem.channelId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.transLocMemToRmtMem.setCKEId, instr.v1.transLocMemToRmtMem.setCKEMask,
                                    offsetof(CcuInstr, v1.transLocMemToRmtMem.setCKEId),
                                    instr.v1.transLocMemToRmtMem.waitCKEId, instr.v1.transLocMemToRmtMem.waitCKEMask,
                                    offsetof(CcuInstr, v1.transLocMemToRmtMem.waitCKEId));
            break;
        case TRANSLOCMEMTOLOCMEM_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.transLocMemToLocMem.dstGSAId,
                          Site(dieId, instrIndex, "dstGSAId", offsetof(CcuInstr, v1.transLocMemToLocMem.dstGSAId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMemToLocMem.dstXnId,
                          Site(dieId, instrIndex, "dstXnId", offsetof(CcuInstr, v1.transLocMemToLocMem.dstXnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.transLocMemToLocMem.srcGSAId,
                          Site(dieId, instrIndex, "srcGSAId", offsetof(CcuInstr, v1.transLocMemToLocMem.srcGSAId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMemToLocMem.srcXnId,
                          Site(dieId, instrIndex, "srcXnId", offsetof(CcuInstr, v1.transLocMemToLocMem.srcXnId)));
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.transLocMemToLocMem.lengthXnId,
                          Site(dieId, instrIndex, "lengthXnId", offsetof(CcuInstr, v1.transLocMemToLocMem.lengthXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.transLocMemToLocMem.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.transLocMemToLocMem.channelId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.transLocMemToLocMem.setCKEId, instr.v1.transLocMemToLocMem.setCKEMask,
                                    offsetof(CcuInstr, v1.transLocMemToLocMem.setCKEId),
                                    instr.v1.transLocMemToLocMem.waitCKEId, instr.v1.transLocMemToLocMem.waitCKEMask,
                                    offsetof(CcuInstr, v1.transLocMemToLocMem.waitCKEId));
            break;
        case SYNCCKE_CODE:
            if (inferSyncCkePeerImports) {
                AddPeerCkeImport(peerCkeImports, dieId, channelKey, peerRank, instr.v1.syncCKE.rmtCKEId,
                                 Site(dieId, instrIndex, "rmtCKEId", offsetof(CcuInstr, v1.syncCKE.rmtCKEId)));
            } else {
                AddChannelSymbol(symbols, CcuOfflineSymbolKind::RMT_CKE_FROM_CHANNEL, dieId, channelKey,
                                 instr.v1.syncCKE.rmtCKEId,
                                 Site(dieId, instrIndex, "rmtCKEId", offsetof(CcuInstr, v1.syncCKE.rmtCKEId)));
            }
            AddActiveCke(symbols, compactIds, dieId, instr.v1.syncCKE.locCKEId, instr.v1.syncCKE.locCKEMask,
                         Site(dieId, instrIndex, "locCKEId", offsetof(CcuInstr, v1.syncCKE.locCKEId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.syncCKE.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.syncCKE.channelId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.syncCKE.setCKEId, instr.v1.syncCKE.setCKEMask,
                                    offsetof(CcuInstr, v1.syncCKE.setCKEId),
                                    instr.v1.syncCKE.waitCKEId, instr.v1.syncCKE.waitCKEMask,
                                    offsetof(CcuInstr, v1.syncCKE.waitCKEId));
            break;
        case SYNCGSA_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_GSA_FROM_POOL, dieId,
                          instr.v1.syncGSA.locGSAId,
                          Site(dieId, instrIndex, "locGSAId", offsetof(CcuInstr, v1.syncGSA.locGSAId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::RMT_VA_FROM_CHANNEL, dieId, channelKey,
                             instr.v1.syncGSA.rmtGSAId,
                             Site(dieId, instrIndex, "rmtGSAId", offsetof(CcuInstr, v1.syncGSA.rmtGSAId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.syncGSA.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.syncGSA.channelId)));
            AddActivePeerCke(peerCkeImports, dieId, channelKey, peerRank,
                             instr.v1.syncGSA.setRmtCKEId, instr.v1.syncGSA.setRmtCKEMask,
                             Site(dieId, instrIndex, "setRmtCKEId", offsetof(CcuInstr, v1.syncGSA.setRmtCKEId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.syncGSA.setCKEId, instr.v1.syncGSA.setCKEMask,
                                    offsetof(CcuInstr, v1.syncGSA.setCKEId),
                                    instr.v1.syncGSA.waitCKEId, instr.v1.syncGSA.waitCKEMask,
                                    offsetof(CcuInstr, v1.syncGSA.waitCKEId));
            break;
        case SYNCXN_CODE:
            AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId,
                          instr.v1.syncXn.locXnId,
                          Site(dieId, instrIndex, "locXnId", offsetof(CcuInstr, v1.syncXn.locXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::RMT_XN_FROM_CHANNEL, dieId, channelKey,
                             instr.v1.syncXn.rmtXnId,
                             Site(dieId, instrIndex, "rmtXnId", offsetof(CcuInstr, v1.syncXn.rmtXnId)));
            AddChannelSymbol(symbols, CcuOfflineSymbolKind::CHANNEL_ID, dieId, channelKey,
                             instr.v1.syncXn.channelId,
                             Site(dieId, instrIndex, "channelId", offsetof(CcuInstr, v1.syncXn.channelId)));
            AddActivePeerCke(peerCkeImports, dieId, channelKey, peerRank,
                             instr.v1.syncXn.setRmtCKEId, instr.v1.syncXn.setRmtCKEMask,
                             Site(dieId, instrIndex, "setRmtCKEId", offsetof(CcuInstr, v1.syncXn.setRmtCKEId)));
            AnalyzeV1TransCommonCke(dieId, instrIndex, symbols, compactIds,
                                    instr.v1.syncXn.setCKEId, instr.v1.syncXn.setCKEMask,
                                    offsetof(CcuInstr, v1.syncXn.setCKEId),
                                    instr.v1.syncXn.waitCKEId, instr.v1.syncXn.waitCKEMask,
                                    offsetof(CcuInstr, v1.syncXn.waitCKEId));
            break;
        default:
            break;
    }
}

void AnalyzeV1ReduceInstr(const CcuInstr &instr, uint8_t dieId, uint32_t instrIndex,
                          std::vector<CcuOfflineSymbol> &symbols, CompactIds &compactIds)
{
    const uint16_t *msId = nullptr;
    uint16_t xnIdLength = 0;
    uint16_t setCKEId = 0;
    uint16_t setCKEMask = 0;
    uint16_t waitCKEId = 0;
    uint16_t waitCKEMask = 0;
    size_t msOffset = 0;
    size_t xnOffset = 0;
    size_t setOffset = 0;
    size_t waitOffset = 0;
    switch (instr.header.code) {
        case ADD_CODE:
            msId = instr.v1.add.msId;
            xnIdLength = instr.v1.add.XnIdLength;
            setCKEId = instr.v1.add.setCKEId;
            setCKEMask = instr.v1.add.setCKEMask;
            waitCKEId = instr.v1.add.waitCKEId;
            waitCKEMask = instr.v1.add.waitCKEMask;
            msOffset = offsetof(CcuInstr, v1.add.msId);
            xnOffset = offsetof(CcuInstr, v1.add.XnIdLength);
            setOffset = offsetof(CcuInstr, v1.add.setCKEId);
            waitOffset = offsetof(CcuInstr, v1.add.waitCKEId);
            break;
        case MAX_CODE:
            msId = instr.v1.max.msId;
            xnIdLength = instr.v1.max.XnIdLength;
            setCKEId = instr.v1.max.setCKEId;
            setCKEMask = instr.v1.max.setCKEMask;
            waitCKEId = instr.v1.max.waitCKEId;
            waitCKEMask = instr.v1.max.waitCKEMask;
            msOffset = offsetof(CcuInstr, v1.max.msId);
            xnOffset = offsetof(CcuInstr, v1.max.XnIdLength);
            setOffset = offsetof(CcuInstr, v1.max.setCKEId);
            waitOffset = offsetof(CcuInstr, v1.max.waitCKEId);
            break;
        case MIN_CODE:
            msId = instr.v1.min.msId;
            xnIdLength = instr.v1.min.XnIdLength;
            setCKEId = instr.v1.min.setCKEId;
            setCKEMask = instr.v1.min.setCKEMask;
            waitCKEId = instr.v1.min.waitCKEId;
            waitCKEMask = instr.v1.min.waitCKEMask;
            msOffset = offsetof(CcuInstr, v1.min.msId);
            xnOffset = offsetof(CcuInstr, v1.min.XnIdLength);
            setOffset = offsetof(CcuInstr, v1.min.setCKEId);
            waitOffset = offsetof(CcuInstr, v1.min.waitCKEId);
            break;
        default:
            return;
    }
    for (uint16_t index = 0; index < CCU_REDUCE_MAX_MS; ++index) {
        AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_MS_FROM_POOL, dieId, msId[index],
                      Site(dieId, instrIndex, "msId", msOffset + index * sizeof(uint16_t)));
    }
    AddPoolSymbol(symbols, compactIds, CcuOfflineSymbolKind::LOC_XN_FROM_POOL, dieId, xnIdLength,
                  Site(dieId, instrIndex, "XnIdLength", xnOffset));
    AddActiveCke(symbols, compactIds, dieId, setCKEId, setCKEMask,
                 Site(dieId, instrIndex, "setCKEId", setOffset));
    AddActiveCke(symbols, compactIds, dieId, waitCKEId, waitCKEMask,
                 Site(dieId, instrIndex, "waitCKEId", waitOffset));
}

void InferV1MockSymbols(const CcuInstrInfo &instrInfo, uint8_t dieId,
                        const CcuOfflineTranslateOptions &options,
                        CcuOfflineTranslateResult &result)
{
    CompactIds compactIds{};
    const uint32_t channelKey = options.channelKeyByDie[dieId];
    const uint32_t peerRank = options.peerRankByDie[dieId];
    for (uint32_t index = 0; index < instrInfo.instrCount; ++index) {
        const CcuInstr &instr = instrInfo.instrVec[index];
        switch (instr.header.type) {
            case LOAD_TYPE:
                AnalyzeV1LoadInstr(instr, dieId, index, result.symbols, compactIds);
                break;
            case CTRL_TYPE:
                AnalyzeV1CtrlInstr(instr, dieId, index, result.symbols, compactIds);
                break;
            case TRANS_TYPE:
                AnalyzeV1TransInstr(instr, dieId, index, channelKey, peerRank,
                                    options.inferSyncCkePeerImports, result.symbols,
                                    result.peerCkeImports, compactIds);
                break;
            case REDUCE_TYPE:
                AnalyzeV1ReduceInstr(instr, dieId, index, result.symbols, compactIds);
                break;
            default:
                break;
        }
    }
    result.resReq.xnReq[dieId] = std::max(result.resReq.xnReq[dieId], static_cast<uint32_t>(compactIds.xn.size()));
    result.resReq.gsaReq[dieId] = std::max(result.resReq.gsaReq[dieId], static_cast<uint32_t>(compactIds.gsa.size()));
    result.resReq.ckeReq[dieId] = std::max(result.resReq.ckeReq[dieId], static_cast<uint32_t>(compactIds.cke.size()));
    result.resReq.msReq[dieId] = std::max(result.resReq.msReq[dieId], static_cast<uint32_t>(compactIds.ms.size()));
    AddPeerCkeExports(result.peerCkeExports, dieId, compactIds.cke);
}

}  // namespace

CcuOfflineTranslateResult BuildOfflineTranslateResultV1(
    const CcuInstrInfo &instrInfo,
    uint8_t dieId,
    const CcuResReq &resReq,
    const std::vector<CcuOfflineSymbol> &symbols,
    const std::vector<CcuOfflinePeerCkeExport> &peerCkeExports,
    const std::vector<CcuOfflinePeerCkeImport> &peerCkeImports,
    const std::vector<uint32_t> &channelKeys,
    uint32_t taskArgCount,
    const CcuOfflineTranslateOptions &options)
{
    CcuOfflineTranslateResult result{};
    result.resReq = resReq;
    result.symbols = symbols;
    result.peerCkeExports = peerCkeExports;
    result.peerCkeImports = peerCkeImports;
    result.channelKeys = channelKeys;
    result.taskArgCount = taskArgCount;

    if (dieId >= CCU_MAX_IODIE_NUM) {
        result.ok = false;
        result.errors.push_back("dieId is out of range");
        return result;
    }

    auto &program = result.programs[dieId];
    program.instrCount = instrInfo.instrCount;
    if (instrInfo.instrVec.size() < instrInfo.instrCount) {
        result.ok = false;
        result.errors.push_back("instrVec is smaller than instrCount");
        return result;
    }
    if (instrInfo.missionStartInstrId < instrInfo.startInstrId) {
        result.ok = false;
        result.errors.push_back("missionStartInstrId is smaller than startInstrId");
        return result;
    }
    program.entryOffsetInstr = instrInfo.missionStartInstrId - instrInfo.startInstrId;
    program.missionInstrCount = instrInfo.missionInstrCount;
    program.microcode.resize(static_cast<size_t>(instrInfo.instrCount) * sizeof(CcuInstr));
    if (!program.microcode.empty()) {
        std::memcpy(program.microcode.data(), instrInfo.instrVec.data(), program.microcode.size());
    }
    if (options.inferV1MockSymbols) {
        InferV1MockSymbols(instrInfo, dieId, options, result);
    }
    return result;
}

CcuOfflineTranslateResult TranslateOffline(
    const std::vector<std::shared_ptr<CcuRepBase>> &repVec,
    uint8_t dieId,
    uint16_t startInstrId,
    const CcuResReq &resReq,
    const TransDep &transDep,
    const std::vector<CcuOfflineSymbol> &symbols,
    const std::vector<CcuOfflinePeerCkeExport> &peerCkeExports,
    const std::vector<CcuOfflinePeerCkeImport> &peerCkeImports,
    const std::vector<uint32_t> &channelKeys,
    uint32_t taskArgCount,
    bool isFuncBlock,
    const CcuOfflineTranslateOptions &options)
{
    auto referenceManager = std::make_shared<CcuRepReferenceManager>(dieId);
    CcuRepTranslator translator(referenceManager, transDep);
    CcuInstrInfo instrInfo = translator.Translate(repVec, startInstrId, isFuncBlock);
    return BuildOfflineTranslateResultV1(instrInfo, dieId, resReq, symbols,
                                         peerCkeExports, peerCkeImports,
                                         channelKeys, taskArgCount, options);
}

}  // namespace CcuRep
}  // namespace hcomm
