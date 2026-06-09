#include "hcomm/ccu/ccu_offline_translate_v1.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

bool HasSymbol(const hcomm::CcuRep::CcuOfflineTranslateResult &result,
               hcomm::CcuRep::CcuOfflineSymbolKind kind,
               uint32_t channelKey,
               uint32_t index,
               const std::string &fieldName)
{
    for (const auto &symbol : result.symbols) {
        if (symbol.kind != kind || symbol.channelKey != channelKey || symbol.index != index) {
            continue;
        }
        for (const auto &site : symbol.sites) {
            if (site.fieldName == fieldName) {
                return true;
            }
        }
    }
    return false;
}

TEST(CcuOfflineTranslateV1Test, BuildsV1ProgramAndMetadata)
{
    hcomm::CcuRep::CcuInstrInfo instrInfo{};
    instrInfo.instrVec.resize(2);
    instrInfo.instrVec[0].header.header = 0x1234;
    instrInfo.instrVec[1].header.header = 0x5678;
    instrInfo.startInstrId = 4;
    instrInfo.instrCount = 2;
    instrInfo.missionStartInstrId = 5;
    instrInfo.missionInstrCount = 1;

    hcomm::CcuResReq req{};
    req.xnReq[0] = 3;
    req.missionReq.req[0] = 1;

    hcomm::CcuRep::CcuOfflineSymbol symbol{};
    symbol.kind = hcomm::CcuRep::CcuOfflineSymbolKind::LOC_XN_FROM_POOL;
    symbol.dieId = 0;
    symbol.index = 1;
    symbol.sites.push_back({0, 1, "xnId", 0, 16, 2, 0});

    auto result = hcomm::CcuRep::BuildOfflineTranslateResultV1(
        instrInfo, 0, req, {symbol}, {}, {}, {0x1001}, 2);

    ASSERT_TRUE(result.ok);
    EXPECT_EQ(result.programs[0].instrCount, 2);
    EXPECT_EQ(result.programs[0].entryOffsetInstr, 1);
    EXPECT_EQ(result.programs[0].missionInstrCount, 1);
    EXPECT_EQ(result.programs[0].microcode.size(), 2 * sizeof(hcomm::CcuRep::CcuInstr));
    EXPECT_EQ(result.resReq.xnReq[0], 3);
    EXPECT_EQ(result.channelKeys, std::vector<uint32_t>{0x1001});
    EXPECT_EQ(result.taskArgCount, 2);
    ASSERT_EQ(result.symbols.size(), 1);
    EXPECT_EQ(result.symbols[0].sites[0].fieldName, "xnId");
}

TEST(CcuOfflineTranslateV1Test, InfersSyncCkePoolChannelAndPeerImportSymbols)
{
    hcomm::CcuRep::CcuInstrInfo instrInfo{};
    instrInfo.instrVec.resize(1);
    auto &instr = instrInfo.instrVec[0];
    instr.header = hcomm::CcuRep::InstrHeader(2, 0xb);
    instr.v1.syncCKE.rmtCKEId = 7;
    instr.v1.syncCKE.locCKEId = 7;
    instr.v1.syncCKE.locCKEMask = 1;
    instr.v1.syncCKE.channelId = 0;
    instrInfo.startInstrId = 0;
    instrInfo.instrCount = 1;
    instrInfo.missionStartInstrId = 0;
    instrInfo.missionInstrCount = 1;

    hcomm::CcuRep::CcuOfflineTranslateOptions options{};
    options.channelKeyByDie[0] = 0x1001;
    options.peerRankByDie[0] = 1;

    hcomm::CcuResReq req{};
    auto result = hcomm::CcuRep::BuildOfflineTranslateResultV1(
        instrInfo, 0, req, {}, {}, {}, {0x1001}, 0, options);

    ASSERT_TRUE(result.ok);
    EXPECT_TRUE(HasSymbol(result, hcomm::CcuRep::CcuOfflineSymbolKind::LOC_CKE_FROM_POOL,
                          0, 0, "locCKEId"));
    EXPECT_TRUE(HasSymbol(result, hcomm::CcuRep::CcuOfflineSymbolKind::CHANNEL_ID,
                          0x1001, 0, "channelId"));
    ASSERT_EQ(result.peerCkeImports.size(), 1);
    EXPECT_EQ(result.peerCkeImports[0].peerCkeId, 7);
    EXPECT_EQ(result.peerCkeImports[0].patchDie, 0);
    EXPECT_EQ(result.peerCkeImports[0].channelKey, 0x1001);
    EXPECT_EQ(result.peerCkeImports[0].peerRank, 1);
    ASSERT_EQ(result.peerCkeImports[0].sites.size(), 1);
    EXPECT_EQ(result.peerCkeImports[0].sites[0].fieldName, "rmtCKEId");
    ASSERT_EQ(result.peerCkeExports.size(), 1);
    EXPECT_EQ(result.peerCkeExports[0].peerCkeId, 7);
    EXPECT_EQ(result.peerCkeExports[0].ownerDie, 0);
    EXPECT_EQ(result.peerCkeExports[0].localCkeSlot, 0);
    EXPECT_EQ(result.resReq.ckeReq[0], 1);
}

}  // namespace
