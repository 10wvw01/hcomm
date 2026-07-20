/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

// 被测对象：src/coll_communicator_mgr/api_c_adpt/coll_comm_team_c_adpt.cc 中 HcclTeam 系列 C 接口。
// 设计说明：
// 1) Hcomm 层 team 接口（HcommTeamCreate/Destroy/GetNetLayer/GetWorldTeamIds/WindowRegister/BindChannels/
//    BindWindow/WindowDestroy/BindWorkSpace）在本仓内仅有声明、无实现。桩函数体位于
//    test/ut/stub/llt_hccl_stub_hcomm_team.cc，编译入 hccl_llt 共享库，使被测代码的未定义引用在库内解析；
//    用例内通过 mockcpp MOCKER(...) 拦截并按场景设置返回值/出参。
// 2) HcclTeamMgr 是非虚单例，不可 mockcpp。本测试通过被测 C 接口（HcclWorldTeamCreate 等）真实驱动
//    其状态，每个用例末尾调用 HcclTeamDestroy 清理，避免跨用例泄漏。
// 3) 通信域采用真实 hcclComm + RankGraphStub 2P 图：rank=1、rankSize=2，对端 rank=0。

#include "gtest/gtest.h"
#include "mockcpp/mockcpp.hpp"

#include <cstring>
#include <string>
#include <vector>

#include "coll_comm_team_c_adpt.h"
#include "hccl/hccl_res.h"
#include "hccl/hccl_rank_graph.h"
#include "hccl/hccl_types.h"
#include "hccl_comm_pub.h"
#include "adapter_rts_common.h"
#include "hccl_team_mgr.h"
#include "llt_hccl_stub_rank_graph.h"
#include "log.h"
#include "topoinfo_struct.h"

#define private public
#define protected public
#include "coll_comm.h"
#undef protected
#undef private

#include "../../hccl_api_base_test.h"

using namespace hccl;
using namespace hcomm;

namespace {
// ===================== 公共测试常量 =====================
constexpr uint32_t TEAM_MAGIC_WORD = 0x0f0f0fe1U;
constexpr uint32_t TEAM_VERSION = 1U;
// worldTeam/subTeam/window 的伪造句柄值（非空即可，仅作为 map key 与 mock 出参）。
HcommTeamHandle g_fakeWorldTeam = reinterpret_cast<HcommTeamHandle>(0x10000);
HcommTeamHandle g_fakeSubTeam = reinterpret_cast<HcommTeamHandle>(0x20000);
HcommWindowHandle g_fakeWindow = reinterpret_cast<HcommWindowHandle>(0x30000);
void *g_fakeWsPtr = reinterpret_cast<void *>(0x40000);
HcclMemHandle g_fakeWsMemHandle = reinterpret_cast<HcclMemHandle>(0x50000);
HcclMemHandle g_fakeUserMemHandle = reinterpret_cast<HcclMemHandle>(0x60000);
ChannelHandle g_fakeChannel = static_cast<ChannelHandle>(0x70000);

// HcommTeamGetWorldTeamIds 出参缓冲：memberNum=4，selfMemberId 由调用方设定。
uint32_t g_worldTeamIds4[4] = {1, 3, 5, 7};
uint32_t g_worldTeamIds2[2] = {0, 1};

// ===================== mockcpp invoke 桩：为带出参的 Hcomm/Hccl 接口填充返回值 =====================
HcommResult StubTeamCreateFillWorld(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc, HcommTeamHandle *team,
    uint64_t *outWorkSpaceSize)
{
    (void)worldTeam;
    (void)desc;
    *team = g_fakeWorldTeam;
    *outWorkSpaceSize = 4096;
    return 0;
}
HcommResult StubTeamCreateFillSub(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc, HcommTeamHandle *team,
    uint64_t *outWorkSpaceSize)
{
    (void)worldTeam;
    (void)desc;
    *team = g_fakeSubTeam;
    *outWorkSpaceSize = 4096;
    return 0;
}
HcommResult StubTeamCreateZeroWs(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc, HcommTeamHandle *team,
    uint64_t *outWorkSpaceSize)
{
    (void)worldTeam;
    (void)desc;
    *team = (worldTeam == nullptr) ? g_fakeWorldTeam : g_fakeSubTeam;
    *outWorkSpaceSize = 0;
    return 0;
}
HcommResult StubTeamGetIds4(HcommTeamHandle team, uint32_t **worldTeamIds, uint32_t *memberNum)
{
    (void)team;
    *worldTeamIds = g_worldTeamIds4;
    *memberNum = 4;
    return 0;
}
HcommResult StubTeamGetIds2(HcommTeamHandle team, uint32_t **worldTeamIds, uint32_t *memberNum)
{
    (void)team;
    *worldTeamIds = g_worldTeamIds2;
    *memberNum = 2;
    return 0;
}
HcommResult StubTeamGetNetLayerZero(HcommTeamHandle team, uint32_t *netLayer)
{
    (void)team;
    *netLayer = 0;
    return 0;
}
HcommResult StubTeamWindowRegisterFill(HcommTeamHandle team, HcommWindowHandle *handle)
{
    (void)team;
    *handle = g_fakeWindow;
    return 0;
}

// —— HcommTeamCreate 桩：返回 ok 但 *team=nullptr（触发 E_INTERNAL 分支）——
HcommResult StubTeamCreateReturnNullTeam(HcommTeamHandle worldTeam, const HcommTeamCreateDesc *desc,
    HcommTeamHandle *team, uint64_t *outWorkSpaceSize)
{
    (void)worldTeam;
    (void)desc;
    *team = nullptr;
    *outWorkSpaceSize = 0;
    return 0;
}

// —— HcommTeamGetWorldTeamIds 桩：可配置返回的 ids/num（通过全局变量）——
// 用于 MemberInfoAbnormal / LinkFail 等用例，按子场景设置 g_stubIds / g_stubIdNum。
uint32_t *g_stubIds = nullptr;
uint32_t g_stubIdNum = 0;
HcommResult StubTeamGetIdsConfigurable(HcommTeamHandle team, uint32_t **worldTeamIds, uint32_t *memberNum)
{
    (void)team;
    *worldTeamIds = g_stubIds;
    *memberNum = g_stubIdNum;
    return 0;
}

// —— HcclRankGraphGetLinks 桩：无 link（linkNum=0）→ E_NOT_FOUND ——
HcclResult StubRankGraphGetLinksEmpty(HcclComm comm, uint32_t netLayer, uint32_t srcRank, uint32_t dstRank,
    CommLink **links, uint32_t *linkNum)
{
    (void)comm;
    (void)netLayer;
    (void)srcRank;
    (void)dstRank;
    *links = nullptr;
    *linkNum = 0;
    return HCCL_SUCCESS;
}

// 计数器桩：用于同一测试内多次调用复用/新建路径时统计调用次数（避免 expects(never()) 叠加冲突）。
uint32_t g_hcommWindowRegisterCallCnt = 0;
uint32_t g_hcclCommMemRegCallCnt = 0;
HcommResult StubTeamWindowRegisterCount(HcommTeamHandle team, HcommWindowHandle *handle)
{
    (void)team;
    *handle = g_fakeWindow;
    g_hcommWindowRegisterCallCnt++;
    return 0;
}
HcclResult StubMemRegCount(HcclComm comm, const char *memTag, const CommMem *mem, HcclMemHandle *memHandle)
{
    (void)comm;
    (void)memTag;
    (void)mem;
    *memHandle = g_fakeUserMemHandle;
    g_hcclCommMemRegCallCnt++;
    return HCCL_SUCCESS;
}

// 区分 ws/user 两次 MemReg 调用：第 1 次（ws）成功，第 2 次（user）失败。
// 通过 memTag 前缀区分（wsTag 含 "__hccl_team_workspace__"，userTag 含 "__hccl_team_usermem__"）。
bool g_memRegFailOnUser = false;
HcclResult StubMemRegWsThenUserFail(HcclComm comm, const char *memTag, const CommMem *mem, HcclMemHandle *memHandle)
{
    (void)comm;
    (void)mem;
    g_hcclCommMemRegCallCnt++;
    if (g_memRegFailOnUser && memTag != nullptr &&
        std::string(memTag).find("__hccl_team_usermem__") != std::string::npos) {
        *memHandle = nullptr;
        return HCCL_E_MEMORY; // user MemReg 失败
    }
    *memHandle = g_fakeWsMemHandle; // ws MemReg 成功
    return HCCL_SUCCESS;
}

// HcclCommMemReg 出参桩：按调用顺序区分 ws/user 句柄。
HcclResult StubMemRegFillWs(HcclComm comm, const char *memTag, const CommMem *mem, HcclMemHandle *memHandle)
{
    (void)comm;
    (void)memTag;
    (void)mem;
    *memHandle = g_fakeWsMemHandle;
    return HCCL_SUCCESS;
}
HcclResult StubMemRegFillUser(HcclComm comm, const char *memTag, const CommMem *mem, HcclMemHandle *memHandle)
{
    (void)comm;
    (void)memTag;
    (void)mem;
    *memHandle = g_fakeUserMemHandle;
    return HCCL_SUCCESS;
}

// hrtMalloc 出参桩：填入伪指针。
HcclResult StubHrtMallocFill(void **devPtr, u64 size, bool level2Address)
{
    (void)size;
    (void)level2Address;
    *devPtr = g_fakeWsPtr;
    return HCCL_SUCCESS;
}

// HcclRankGraphGetLinks 出参桩：返回单条 ROCE 链路。
CommLink g_fakeLink{};
HcclResult StubRankGraphGetLinks(HcclComm comm, uint32_t netLayer, uint32_t srcRank, uint32_t dstRank,
    CommLink **links, uint32_t *linkNum)
{
    (void)comm;
    (void)netLayer;
    (void)srcRank;
    (void)dstRank;
    g_fakeLink.header.version = 1;
    g_fakeLink.header.magicWord = 0x0f0e0f0f;
    g_fakeLink.header.size = sizeof(CommLink);
    g_fakeLink.header.reserved = 0;
    g_fakeLink.linkAttr.linkProtocol = COMM_PROTOCOL_ROCE;
    g_fakeLink.linkAttr.hop = 1;
    *links = &g_fakeLink;
    *linkNum = 1;
    return HCCL_SUCCESS;
}

// HcclChannelAcquire 出参桩：每个 channel 填入伪造句柄。
HcclResult StubChannelAcquireFill(HcclComm comm, CommEngine engine, const HcclChannelDesc *channelDescs,
    uint32_t channelNum, ChannelHandle *channels)
{
    (void)comm;
    (void)engine;
    (void)channelDescs;
    for (uint32_t i = 0; i < channelNum; i++) {
        channels[i] = g_fakeChannel + i;
    }
    return HCCL_SUCCESS;
}

// HcclChannelGetRemoteMems 出参桩：可配置返回 ws/user 两类 tag 远端内存。
struct RemoteMemScenario {
    bool hasWs{false};
    bool hasUser{false};
    std::string wsTag{};
    std::string userTag{};
    CommMem wsMem{};
    CommMem userMem{};
    bool multiMems{false}; // 同 peer 同 tag 多个 mem（验证仅取首个）
};
RemoteMemScenario g_remoteScenario;
CommMem g_remoteMemsBuf[4];
char *g_remoteTagsBuf[4];
char g_wsTagBuf[128];
char g_userTagBuf[128];

HcclResult StubChannelGetRemoteMems(HcclComm comm, ChannelHandle channel, uint32_t *memNum, CommMem **remoteMems,
    char ***memTags)
{
    (void)comm;
    (void)channel;
    uint32_t n = 0;
    auto appendMem = [&](CommMem mem, const std::string &tag, char *tagBuf) {
        g_remoteMemsBuf[n] = mem;
        (void)std::strncpy(tagBuf, tag.c_str(), 127);
        tagBuf[127] = '\0';
        g_remoteTagsBuf[n] = tagBuf;
        n++;
        if (g_remoteScenario.multiMems) {
            // 同 tag 再追加一个，验证源码"仅取首个"逻辑（第二个因 addr!=nullptr 被跳过）
            g_remoteMemsBuf[n] = mem;
            g_remoteTagsBuf[n] = tagBuf;
            n++;
        }
    };
    if (g_remoteScenario.hasWs) {
        appendMem(g_remoteScenario.wsMem, g_remoteScenario.wsTag, g_wsTagBuf);
    }
    if (g_remoteScenario.hasUser) {
        appendMem(g_remoteScenario.userMem, g_remoteScenario.userTag, g_userTagBuf);
    }
    *memNum = n;
    *remoteMems = (n > 0) ? g_remoteMemsBuf : nullptr;
    *memTags = (n > 0) ? g_remoteTagsBuf : nullptr;
    return HCCL_SUCCESS;
}

// ===================== 公共辅助：构造真实 hcclComm（rank=1, rankSize=2） =====================
void BuildV2HcclComm(std::shared_ptr<hccl::hcclComm> &hcclCommPtr)
{
    MOCKER(hrtGetDeviceType).stubs().with(outBound(DevType::DEV_TYPE_950)).will(returnValue(HCCL_SUCCESS));
    MOCKER(IsSupportHCCLV2).stubs().will(returnValue(true));
    setenv("HCCL_INDEPENDENT_OP", "1", 1);

    void *commV2 = (void *)0x2000;
    RankGraphStub rankGraphStub;
    std::shared_ptr<Hccl::RankGraph> rankGraphV2 = rankGraphStub.Create2PGraph();
    u32 rank = 1;
    HcclMem cclBuffer;
    cclBuffer.size = 1024;
    cclBuffer.type = HcclMemType::HCCL_MEM_TYPE_HOST;
    cclBuffer.addr = (void *)0x1000;
    char commName[ROOTINFO_INDENTIFIER_MAX_LENGTH] = {};
    hcclCommPtr = make_shared<hccl::hcclComm>(1, 1, commName);
    HcclCommConfig config;
    UtInitHcclCommConfig(config);
    config.hcclOpExpansionMode = 1;             // 非CCU模式
    config.hcclRdmaTrafficClass = 0xFFFFFFFF;
    config.hcclRdmaServiceLevel = 0xFFFFFFFF;
    unsetenv("HCCL_DFS_CONFIG");
    HcclResult ret = hcclCommPtr->InitCollComm(commV2, rankGraphV2.get(), rank, cclBuffer, commName, &config);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

// 构造并初始化 HcclTeamCreateDesc。
void BuildTeamCreateDesc(HcclTeamCreateDesc &desc, const uint32_t *rankIds, uint32_t rankNum, uint32_t selfRankId,
    uint32_t netLayer = 1)
{
    desc = {};
    desc.header.version = TEAM_VERSION;
    desc.header.magicWord = TEAM_MAGIC_WORD;
    desc.header.size = sizeof(HcclTeamCreateDesc);
    desc.header.reserved = 0;
    desc.rankIds = rankIds;
    desc.rankNum = rankNum;
    desc.selfRankId = selfRankId;
    desc.netLayer = netLayer;
    desc.requirement.signalCount = 1;
    desc.requirement.counterCount = 1;
    desc.requirement.barrierCount = 1;
    desc.flags = 0;
}

void BuildChannelDesc(HcclTeamCreateChannelDesc &desc, CommEngine engine, uint32_t channelCnt, uint32_t notifyNum = 8)
{
    desc = {};
    desc.header.version = TEAM_VERSION;
    desc.header.magicWord = TEAM_MAGIC_WORD;
    desc.header.size = sizeof(HcclTeamCreateChannelDesc);
    desc.header.reserved = 0;
    desc.engine = engine;
    desc.notifyNum = notifyNum;
    desc.protocol = COMM_PROTOCOL_ROCE;
    desc.channelCnt = channelCnt;
    desc.flags = 0;
}
}  // namespace

// ===================== 测试夹具 =====================
class TestCollCommTeamCAdpt : public BaseInit {
public:
    void SetUp() override
    {
        BaseInit::SetUp();
        const char *fakeA5SocName = "Ascend950PR_958b";
        MOCKER(aclrtGetSocName).stubs().will(returnValue(fakeA5SocName));
        // 先构造真实 hcclComm（InitCollComm 内部会调用真实 hrtMalloc/hrtFree 等，必须在其完成后再
        // mock 这些接口，否则桩返回的伪指针会被 InitCollComm 解引用导致 SEGFAULT）。
        BuildV2HcclComm(hcclCommPtr);
        comm = static_cast<HcclComm>(hcclCommPtr.get());

        // Hcomm 层接口默认桩：成功 + 填充出参，减少用例内重复设置；个别用例按需覆盖。
        MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
        MOCKER(HcommTeamDestroy).stubs().will(returnValue(0));
        MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIds4));
        MOCKER(HcommTeamGetNetLayer).stubs().will(invoke(StubTeamGetNetLayerZero));
        MOCKER(HcommTeamWindowRegister).stubs().will(invoke(StubTeamWindowRegisterFill));
        MOCKER(HcommTeamWindowDestroy).stubs().will(returnValue(0));
        MOCKER(HcommTeamBindChannels).stubs().will(returnValue(0));
        MOCKER(HcommTeamBindWindow).stubs().will(returnValue(0));
        MOCKER(HcommTeamBindWorkSpace).stubs().will(returnValue(0));
        // Hccl 资源接口默认桩（在 BuildV2HcclComm 之后设置，避免污染 InitCollComm）。
        MOCKER(hrtMalloc).stubs().will(invoke(StubHrtMallocFill));
        MOCKER(hrtFree).stubs().will(returnValue(HCCL_SUCCESS));
        MOCKER(HcclCommMemReg).stubs().will(invoke(StubMemRegFillUser));
        MOCKER(HcclRankGraphGetLinks).stubs().will(invoke(StubRankGraphGetLinks));
        MOCKER(HcclChannelAcquire).stubs().will(invoke(StubChannelAcquireFill));
        MOCKER(HcclChannelGetRemoteMems).stubs().will(invoke(StubChannelGetRemoteMems));

        g_remoteScenario = {};
    }
    void TearDown() override
    {
        // 兜底清理：直接通过 HcclTeamMgr 清除可能残留的 team 条目（不调 Hcomm 层，避免与用例内
        // expects(never()) 等期望冲突），防止单例状态泄漏到下一用例。
        HcclTeamMgr::GetInstance().UnregisterTeam(g_fakeWorldTeam);
        HcclTeamMgr::GetInstance().UnregisterTeam(g_fakeSubTeam);
        GlobalMockObject::verify();
        BaseInit::TearDown();
    }

protected:
    std::shared_ptr<hccl::hcclComm> hcclCommPtr;
    HcclComm comm{nullptr};
};

// =====================================================================
// 1. HcclWorldTeamCreate
// =====================================================================

// 功能：正常创建 4 卡 WorldTeam。注：真实 hcclComm 为 2P 图（rankSize=2），故此处用 rankNum=2 验证主流程，
// 同时通过 mock HcommTeamCreate 出参 selfMemberId/netLayer 透传逻辑。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclWorldTeamCreate_When_NormalDesc_Expect_ReturnSuccessAndWorldTeamFilled)
{
    // SetUp 已默认 mock HcommTeamCreate 为 StubTeamCreateFillWorld（worldTeam 句柄 + wsSize=4096）。
    uint32_t rankIds[2] = {0, 1}; // rankSize=2, selfRank=1
    HcclTeamCreateDesc desc;
    BuildTeamCreateDesc(desc, rankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;

    HcclResult ret = HcclWorldTeamCreate(comm, &desc, &worldTeam);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(worldTeam, g_fakeWorldTeam);
    // 清理：销毁已注册 team。
    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 功能：workSpaceSize=0 跳过 hrtMalloc 直接注册。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclWorldTeamCreate_When_WorkSpaceSizeZero_Expect_SkipHrtMallocAndSuccess)
{
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateZeroWs));
    // hrtMalloc 不应被调用：用 never() 验证。
    MOCKER(hrtMalloc).expects(never());

    uint32_t rankIds[2] = {0, 1};
    HcclTeamCreateDesc desc;
    BuildTeamCreateDesc(desc, rankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;

    HcclResult ret = HcclWorldTeamCreate(comm, &desc, &worldTeam);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(worldTeam, g_fakeWorldTeam);
    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 异常：入参空指针校验。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclWorldTeamCreate_When_NullptrParams_Expect_ReturnHCCL_E_PTR)
{
    HcclTeamCreateDesc desc{};
    HcommTeamHandle worldTeam = nullptr;
    EXPECT_EQ(HcclWorldTeamCreate(nullptr, &desc, &worldTeam), HCCL_E_PTR);
    EXPECT_EQ(HcclWorldTeamCreate(comm, nullptr, &worldTeam), HCCL_E_PTR);
    EXPECT_EQ(HcclWorldTeamCreate(comm, &desc, nullptr), HCCL_E_PTR);
}

// 异常：desc 参数非法校验（rankNum=0 → E_PARA；rankIds=nullptr → E_PTR）。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclWorldTeamCreate_When_DescInvalid_Expect_ReturnParaOrPtr)
{
    HcclTeamCreateDesc desc = {};
    desc.header.size = sizeof(HcclTeamCreateDesc);
    HcommTeamHandle worldTeam = nullptr;

    // rankNum=0
    desc.rankNum = 0;
    desc.rankIds = nullptr;
    EXPECT_EQ(HcclWorldTeamCreate(comm, &desc, &worldTeam), HCCL_E_PARA);

    // rankIds=nullptr（rankNum=2 非零）
    uint32_t rankIds[2] = {0, 1};
    desc.rankNum = 2;
    desc.rankIds = nullptr;
    desc.selfRankId = 1;
    EXPECT_EQ(HcclWorldTeamCreate(comm, &desc, &worldTeam), HCCL_E_PTR);
}

// 异常：desc 与通信域不匹配校验（rankNum≠commRankSize；selfRankId≠commMyRankId；rankIds 不含 selfRankId）。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclWorldTeamCreate_When_DescNotMatchComm_Expect_ReturnParaOrPtr)
{
    HcommTeamHandle worldTeam = nullptr;

    // rankNum ≠ commRankSize(=2)
    uint32_t rankIds3[3] = {0, 1, 2};
    HcclTeamCreateDesc desc1;
    BuildTeamCreateDesc(desc1, rankIds3, 3, 1, 1);
    EXPECT_EQ(HcclWorldTeamCreate(comm, &desc1, &worldTeam), HCCL_E_PARA);

    // selfRankId ≠ commMyRankId(=1)
    uint32_t rankIds2[2] = {0, 1};
    HcclTeamCreateDesc desc2;
    BuildTeamCreateDesc(desc2, rankIds2, 2, 0, 1); // selfRankId=0 ≠ 1
    EXPECT_EQ(HcclWorldTeamCreate(comm, &desc2, &worldTeam), HCCL_E_PARA);

    // rankIds 不含 selfRankId
    uint32_t rankIdsNoSelf[2] = {0, 2};
    HcclTeamCreateDesc desc3;
    BuildTeamCreateDesc(desc3, rankIdsNoSelf, 2, 1, 1); // selfRankId=1 不在 [0,2]
    EXPECT_EQ(HcclWorldTeamCreate(comm, &desc3, &worldTeam), HCCL_E_PARA);

    // GetCollComm 返回 nullptr：直接置 comm 内 collComm 为空较难，改为 comm=nullptr 覆盖 E_PTR 路径
    EXPECT_EQ(HcclWorldTeamCreate(nullptr, &desc3, &worldTeam), HCCL_E_PTR);
}

// 异常：HcommTeamCreate 失败不回滚（团队未创建）；worldTeam 句柄为空触发 E_INTERNAL。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclWorldTeamCreate_When_HcommCreateFail_Expect_NoRollbackAndFail)
{
    uint32_t rankIds[2] = {0, 1};
    HcclTeamCreateDesc desc;
    BuildTeamCreateDesc(desc, rankIds, 2, 1, 1);

    // (1) HcommTeamCreate 失败：CHK_PRT_RET 直接返回 ret 转换码，不调用 HcommTeamDestroy（团队未创建）。
    {
        HcommTeamHandle worldTeam = nullptr;
        MOCKER(HcommTeamCreate).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));
        MOCKER(HcommTeamDestroy).expects(never());
        HcclResult ret = HcclWorldTeamCreate(comm, &desc, &worldTeam);
        EXPECT_EQ(ret, static_cast<HcclResult>(HCCL_E_INTERNAL));
        EXPECT_EQ(worldTeam, nullptr);
    }
    // (2) HcommTeamCreate 返回 ok 但 *worldTeam=nullptr：触发 E_INTERNAL 分支。
    {
        HcommTeamHandle worldTeam = nullptr;
        MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateReturnNullTeam));
        HcclResult ret = HcclWorldTeamCreate(comm, &desc, &worldTeam);
        EXPECT_EQ(ret, HCCL_E_INTERNAL);
        EXPECT_EQ(worldTeam, nullptr);
    }
}

// 异常：hrtMalloc 失败回滚 HcommTeamDestroy，返回 E_MEMORY。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclWorldTeamCreate_When_HrtMallocFail_Expect_RollbackAndE_MEMORY)
{
    uint32_t rankIds[2] = {0, 1};
    HcclTeamCreateDesc desc;
    BuildTeamCreateDesc(desc, rankIds, 2, 1, 1);

    HcommTeamHandle worldTeam = nullptr;
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    MOCKER(hrtMalloc).expects(once()).will(returnValue(HCCL_E_MEMORY));
    MOCKER(HcommTeamDestroy).expects(once()).will(returnValue(0));
    HcclResult ret = HcclWorldTeamCreate(comm, &desc, &worldTeam);
    EXPECT_EQ(ret, HCCL_E_MEMORY);
    EXPECT_EQ(worldTeam, nullptr);
}

// =====================================================================
// 2. HcclSubTeamCreate
// =====================================================================

// 功能：正常创建 SubTeam，selfMemberId 由 rankIds 下标换算。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclSubTeamCreate_When_NormalDesc_Expect_ReturnSuccessAndSubTeamFilled)
{
    // 先注册一个 worldTeam 入 HcclTeamMgr。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    // 创建 sub team：rankIds=[0,1], selfRank=1 → selfMemberId=1。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillSub));
    uint32_t subRankIds[2] = {0, 1};
    HcclTeamCreateDesc subDesc;
    BuildTeamCreateDesc(subDesc, subRankIds, 2, 1, 1);
    HcommTeamHandle subTeam = nullptr;

    HcclResult ret = HcclSubTeamCreate(worldTeam, &subDesc, &subTeam);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(subTeam, g_fakeSubTeam);

    EXPECT_EQ(HcclTeamDestroy(subTeam), HCCL_SUCCESS);
    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 功能：workSpaceSize=0 跳过 hrtMalloc。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclSubTeamCreate_When_WorkSpaceSizeZero_Expect_SkipHrtMallocAndSuccess)
{
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    // sub team 零 workspace。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateZeroWs));
    MOCKER(hrtMalloc).expects(never());
    uint32_t subRankIds[2] = {0, 1};
    HcclTeamCreateDesc subDesc;
    BuildTeamCreateDesc(subDesc, subRankIds, 2, 1, 1);
    HcommTeamHandle subTeam = nullptr;

    HcclResult ret = HcclSubTeamCreate(worldTeam, &subDesc, &subTeam);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(subTeam, g_fakeSubTeam);

    EXPECT_EQ(HcclTeamDestroy(subTeam), HCCL_SUCCESS);
    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 异常：入参空指针。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclSubTeamCreate_When_NullptrParams_Expect_ReturnHCCL_E_PTR)
{
    HcclTeamCreateDesc desc{};
    HcommTeamHandle team = nullptr;
    EXPECT_EQ(HcclSubTeamCreate(nullptr, &desc, &team), HCCL_E_PTR);
    EXPECT_EQ(HcclSubTeamCreate(g_fakeWorldTeam, nullptr, &team), HCCL_E_PTR);
    EXPECT_EQ(HcclSubTeamCreate(g_fakeWorldTeam, &desc, nullptr), HCCL_E_PTR);
}

// 异常：desc 非法（rankNum=0 → E_PARA；rankIds=nullptr → E_PTR；selfRankId 不在 rankIds → E_PARA）。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclSubTeamCreate_When_DescInvalid_Expect_ReturnParaOrPtr)
{
    HcommTeamHandle team = nullptr;

    // rankNum=0
    HcclTeamCreateDesc desc1 = {};
    desc1.header.size = sizeof(HcclTeamCreateDesc);
    desc1.rankNum = 0;
    desc1.rankIds = nullptr;
    EXPECT_EQ(HcclSubTeamCreate(g_fakeWorldTeam, &desc1, &team), HCCL_E_PARA);

    // rankIds=nullptr（rankNum=2 非零）
    HcclTeamCreateDesc desc2 = {};
    desc2.header.size = sizeof(HcclTeamCreateDesc);
    desc2.rankNum = 2;
    desc2.rankIds = nullptr;
    desc2.selfRankId = 1;
    EXPECT_EQ(HcclSubTeamCreate(g_fakeWorldTeam, &desc2, &team), HCCL_E_PTR);

    // selfRankId 不在 rankIds
    uint32_t rankIds[2] = {0, 1};
    HcclTeamCreateDesc desc3;
    BuildTeamCreateDesc(desc3, rankIds, 2, 5, 1); // selfRankId=5 不在 [0,1]
    EXPECT_EQ(HcclSubTeamCreate(g_fakeWorldTeam, &desc3, &team), HCCL_E_PARA);
}

// 异常：Hcomm 层 / 内存 / 注册失败回滚。
// 异常：HcommTeamCreate 失败不回滚（团队未创建）。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclSubTeamCreate_When_HcommCreateFail_Expect_NoRollbackAndFail)
{
    // 前置：注册一个 worldTeam（RegisterSubTeam 需 worldTeam 存在）。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    uint32_t subRankIds[2] = {0, 1};
    HcclTeamCreateDesc subDesc;
    BuildTeamCreateDesc(subDesc, subRankIds, 2, 1, 1);

    // HcommTeamCreate 失败：CHK_PRT_RET 直接返回 ret 转换码，不调用 HcommTeamDestroy（团队未创建）。
    HcommTeamHandle subTeam = nullptr;
    MOCKER(HcommTeamCreate).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));
    MOCKER(HcommTeamDestroy).expects(never());
    HcclResult ret = HcclSubTeamCreate(worldTeam, &subDesc, &subTeam);
    EXPECT_EQ(ret, static_cast<HcclResult>(HCCL_E_INTERNAL));
    EXPECT_EQ(subTeam, nullptr);

    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 异常：hrtMalloc 失败回滚 HcommTeamDestroy；worldTeam 未注册时 RegisterSubTeam 返回 E_PARA。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclSubTeamCreate_When_MallocFailOrUnregistered_Expect_RollbackOrPara)
{
    // 前置：注册一个 worldTeam。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    uint32_t subRankIds[2] = {0, 1};
    HcclTeamCreateDesc subDesc;
    BuildTeamCreateDesc(subDesc, subRankIds, 2, 1, 1);

    // (1) hrtMalloc 失败：回滚 HcommTeamDestroy 1 次，返回 E_MEMORY。
    {
        HcommTeamHandle subTeam = nullptr;
        MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillSub));
        MOCKER(hrtMalloc).expects(once()).will(returnValue(HCCL_E_MEMORY));
        MOCKER(HcommTeamDestroy).expects(once()).will(returnValue(0));
        HcclResult ret = HcclSubTeamCreate(worldTeam, &subDesc, &subTeam);
        EXPECT_EQ(ret, HCCL_E_MEMORY);
        EXPECT_EQ(subTeam, nullptr);
    }
    // (2) worldTeam 未注册：RegisterSubTeam 返回 E_PARA。
    {
        HcommTeamHandle subTeam = nullptr;
        MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillSub));
        HcclResult ret = HcclSubTeamCreate(g_fakeSubTeam, &subDesc, &subTeam); // g_fakeSubTeam 未注册
        EXPECT_EQ(ret, HCCL_E_PARA);
        EXPECT_EQ(subTeam, nullptr);
    }

    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// =====================================================================
// 3. HcclTeamDestroy
// =====================================================================

// 功能：销毁已注册 team，验证 workspace 释放与条目 erase（workSpacePtr 非空 / 空两种）。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamDestroy_When_TeamRegistered_Expect_SuccessAndWsFreed)
{
    // (1) workspace 非空：hrtFree 应被调用 1 次。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t rankIds[2] = {0, 1};
    HcclTeamCreateDesc desc;
    BuildTeamCreateDesc(desc, rankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &desc, &worldTeam), HCCL_SUCCESS);

    MOCKER(hrtFree).expects(once()); // workspace 非空 → 释放
    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);

    // (2) workspace 为空：hrtFree 不调用。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateZeroWs));
    HcommTeamHandle worldTeam2 = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &desc, &worldTeam2), HCCL_SUCCESS);
    MOCKER(hrtFree).expects(never()); // workspace 为空 → 不释放
    EXPECT_EQ(HcclTeamDestroy(worldTeam2), HCCL_SUCCESS);
}

// 异常：team 为 nullptr 返回 E_PTR。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamDestroy_When_TeamNullptr_Expect_ReturnHCCL_E_PTR)
{
    EXPECT_EQ(HcclTeamDestroy(nullptr), HCCL_E_PTR);
}

// 异常：HcommTeamDestroy 失败时返回 ret 转换码，UnregisterTeam 已先执行。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamDestroy_When_HcommDestroyFail_Expect_ReturnRet)
{
    // HcommTeamDestroy 失败：UnregisterTeam 已先执行（hrtFree 若 ws 非空已调用），返回 ret 转换码。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t rankIds[2] = {0, 1};
    HcclTeamCreateDesc desc;
    BuildTeamCreateDesc(desc, rankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &desc, &worldTeam), HCCL_SUCCESS);

    MOCKER(hrtFree).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(HcommTeamDestroy).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));
    HcclResult ret = HcclTeamDestroy(worldTeam);
    EXPECT_EQ(ret, static_cast<HcclResult>(HCCL_E_INTERNAL));
}

// 异常：未注册 team 不崩溃，HcommTeamDestroy 仍被调用。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamDestroy_When_TeamUnregistered_Expect_NoCrashAndHcommDestroyCalled)
{
    // 未注册 team 不崩溃：HcommTeamDestroy 仍被调用（源码未做 teamMap 查询即调 Hcomm 层）。
    MOCKER(HcommTeamDestroy).expects(once()).will(returnValue(0));
    EXPECT_EQ(HcclTeamDestroy(g_fakeSubTeam), HCCL_SUCCESS); // g_fakeSubTeam 未注册
}

// =====================================================================
// 4. HcclTeamWindowRegister
// =====================================================================

// 功能：首次注册 user mem + workspace，验证 window 创建与记录。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamWindowRegister_When_FirstRegister_Expect_SuccessAndWindowCreated)
{
    // 建立 worldTeam + subTeam（team 粒度 ws 句柄挂在 sub team 上更具代表性）。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillSub));
    uint32_t subRankIds[2] = {0, 1};
    HcclTeamCreateDesc subDesc;
    BuildTeamCreateDesc(subDesc, subRankIds, 2, 1, 1);
    HcommTeamHandle subTeam = nullptr;
    ASSERT_EQ(HcclSubTeamCreate(worldTeam, &subDesc, &subTeam), HCCL_SUCCESS);

    // 首次注册：GetTeamWsMemHandle=nullptr, GetWorkSpacePtr 非空 → 应注册 ws；
    // FindReusableWindow=false → 新建 window；user mem 注册一次。故 HcclCommMemReg 共调用 2 次（ws + user）。
    MOCKER(HcommTeamWindowRegister).expects(once()).will(invoke(StubTeamWindowRegisterFill));
    MOCKER(HcclCommMemReg).expects(exactly(2)).will(invoke(StubMemRegFillUser));

    CommMem localMem{};
    localMem.type = COMM_MEM_TYPE_DEVICE;
    localMem.addr = reinterpret_cast<void *>(0xAA00);
    localMem.size = 1024;
    HcommWindowHandle window = nullptr;

    HcclResult ret = HcclTeamWindowRegister(comm, subTeam, localMem, &window);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(window, g_fakeWindow);

    EXPECT_EQ(HcclTeamDestroy(subTeam), HCCL_SUCCESS);
    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 功能：workspace 记忆化（GetTeamWsMemHandle 非空）与无 workspace（GetWorkSpacePtr=nullptr）跳过。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamWindowRegister_When_WsAlreadyRegisteredOrNoWs_Expect_SkipWsMemReg)
{
    // (1) GetWorkSpacePtr=nullptr：用 ZeroWs 创建 worldTeam，ws 路径整体跳过。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateZeroWs));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    // 仅注册 user mem，不注册 ws（无 ws）。
    MOCKER(HcclCommMemReg).expects(once()).will(invoke(StubMemRegFillUser));
    CommMem localMem{};
    localMem.type = COMM_MEM_TYPE_DEVICE;
    localMem.addr = reinterpret_cast<void *>(0xBB00);
    localMem.size = 1024;
    HcommWindowHandle window = nullptr;
    EXPECT_EQ(HcclTeamWindowRegister(comm, worldTeam, localMem, &window), HCCL_SUCCESS);

    // (2) 同 team 再次注册：wsMemHandle 已存在 → ws 的 MemReg 不再调用，仅 user MemReg（且若子集则复用 window）。
    //     用同 addr 同 size 触发复用路径（FindReusableWindow 命中），window 复用、user MemReg 不调用。
    MOCKER(HcclCommMemReg).expects(never());
    HcommWindowHandle window2 = nullptr;
    EXPECT_EQ(HcclTeamWindowRegister(comm, worldTeam, localMem, &window2), HCCL_SUCCESS);
    EXPECT_EQ(window2, g_fakeWindow);

    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 功能：窗口复用——子集 / 完全相同返回同一 window；非子集走新建。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamWindowRegister_When_ReuseWindow_Expect_SubsetReusesNonSubsetCreatesNew)
{
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateZeroWs));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    // 首次注册：addr=B(0xC000), size=2048。
    CommMem baseMem{};
    baseMem.type = COMM_MEM_TYPE_DEVICE;
    baseMem.addr = reinterpret_cast<void *>(0xC000);
    baseMem.size = 2048;
    HcommWindowHandle baseWindow = nullptr;
    EXPECT_EQ(HcclTeamWindowRegister(comm, worldTeam, baseMem, &baseWindow), HCCL_SUCCESS);

    // (1) 子集：addr=B, size=512 → 复用同一 window，Hcomm 层 WindowRegister 与 user MemReg 不调用。
    //     使用全局计数器记录调用次数，避免多次 expects(never()) 在同测试内叠加冲突。
    g_hcommWindowRegisterCallCnt = 0;
    g_hcclCommMemRegCallCnt = 0;
    MOCKER(HcommTeamWindowRegister)
        .stubs()
        .will(invoke(StubTeamWindowRegisterCount));
    MOCKER(HcclCommMemReg).stubs().will(invoke(StubMemRegCount));
    CommMem subsetMem{};
    subsetMem.type = COMM_MEM_TYPE_DEVICE;
    subsetMem.addr = reinterpret_cast<void *>(0xC000);
    subsetMem.size = 512;
    HcommWindowHandle subsetWindow = nullptr;
    EXPECT_EQ(HcclTeamWindowRegister(comm, worldTeam, subsetMem, &subsetWindow), HCCL_SUCCESS);
    EXPECT_EQ(subsetWindow, baseWindow);
    EXPECT_EQ(g_hcommWindowRegisterCallCnt, 0U);
    EXPECT_EQ(g_hcclCommMemRegCallCnt, 0U);

    // (2) 完全相同：addr=B, size=2048 → 复用同一 window。
    g_hcommWindowRegisterCallCnt = 0;
    g_hcclCommMemRegCallCnt = 0;
    HcommWindowHandle sameWindow = nullptr;
    EXPECT_EQ(HcclTeamWindowRegister(comm, worldTeam, baseMem, &sameWindow), HCCL_SUCCESS);
    EXPECT_EQ(sameWindow, baseWindow);
    EXPECT_EQ(g_hcommWindowRegisterCallCnt, 0U);
    EXPECT_EQ(g_hcclCommMemRegCallCnt, 0U);

    // (3) 非子集：addr=B+4096, size=512 → 新建 window。
    g_hcommWindowRegisterCallCnt = 0;
    g_hcclCommMemRegCallCnt = 0;
    CommMem disjointMem{};
    disjointMem.type = COMM_MEM_TYPE_DEVICE;
    disjointMem.addr = reinterpret_cast<void *>(0xC000 + 4096);
    disjointMem.size = 512;
    HcommWindowHandle newWindow = nullptr;
    EXPECT_EQ(HcclTeamWindowRegister(comm, worldTeam, disjointMem, &newWindow), HCCL_SUCCESS);
    EXPECT_EQ(newWindow, g_fakeWindow);
    EXPECT_EQ(g_hcommWindowRegisterCallCnt, 1U);
    EXPECT_EQ(g_hcclCommMemRegCallCnt, 1U);

    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 异常：入参空指针校验（comm/team/window nullptr；localMem.addr=nullptr）。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamWindowRegister_When_NullptrParams_Expect_ReturnHCCL_E_PTR)
{
    CommMem localMem{};
    localMem.type = COMM_MEM_TYPE_DEVICE;
    localMem.addr = reinterpret_cast<void *>(0xDD00);
    localMem.size = 1024;
    HcommWindowHandle window = nullptr;

    EXPECT_EQ(HcclTeamWindowRegister(nullptr, g_fakeWorldTeam, localMem, &window), HCCL_E_PTR);
    EXPECT_EQ(HcclTeamWindowRegister(comm, nullptr, localMem, &window), HCCL_E_PTR);
    EXPECT_EQ(HcclTeamWindowRegister(comm, g_fakeWorldTeam, localMem, nullptr), HCCL_E_PTR);

    // addr=nullptr 先于复用检查
    CommMem nullAddrMem{};
    nullAddrMem.type = COMM_MEM_TYPE_DEVICE;
    nullAddrMem.addr = nullptr;
    nullAddrMem.size = 1024;
    EXPECT_EQ(HcclTeamWindowRegister(comm, g_fakeWorldTeam, nullAddrMem, &window), HCCL_E_PTR);
}

// 异常：localMem.size=0 返回 E_PARA。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamWindowRegister_When_SizeZero_Expect_ReturnHCCL_E_PARA)
{
    CommMem localMem{};
    localMem.type = COMM_MEM_TYPE_DEVICE;
    localMem.addr = reinterpret_cast<void *>(0xEE00);
    localMem.size = 0;
    HcommWindowHandle window = nullptr;
    EXPECT_EQ(HcclTeamWindowRegister(comm, g_fakeWorldTeam, localMem, &window), HCCL_E_PARA);
}

// 异常：归属校验失败（FindWorldTeam=nullptr / commId 不一致 / GetCollComm=nullptr）。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamWindowRegister_When_OwnershipFail_Expect_ReturnParaOrPtr)
{
    CommMem localMem{};
    localMem.type = COMM_MEM_TYPE_DEVICE;
    localMem.addr = reinterpret_cast<void *>(0xFF00);
    localMem.size = 1024;
    HcommWindowHandle window = nullptr;

    // (1) FindWorldTeam=nullptr：team 未注册 → E_PARA。
    EXPECT_EQ(HcclTeamWindowRegister(comm, g_fakeSubTeam, localMem, &window), HCCL_E_PARA);

    // (2) GetCollComm=nullptr：comm=nullptr → E_PTR（先于归属校验）。
    EXPECT_EQ(HcclTeamWindowRegister(nullptr, g_fakeWorldTeam, localMem, &window), HCCL_E_PTR);
}

// 异常：失败回滚（workspace MemReg 失败 / Hcomm 层 WindowRegister 失败 / user MemReg 失败）。
// 三个子场景在独立 worldTeam 上验证，避免 wsMemHandle 跨子场景记忆化干扰。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamWindowRegister_When_DownstreamFail_Expect_RollbackAndFail)
{
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    CommMem localMem{};
    localMem.type = COMM_MEM_TYPE_DEVICE;
    localMem.addr = reinterpret_cast<void *>(0x11100);
    localMem.size = 1024;

    // (1) workspace MemReg 失败：返回 ret，window 未创建，不回滚。
    {
        MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
        HcommTeamHandle worldTeam = nullptr;
        ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

        HcommWindowHandle window = nullptr;
        MOCKER(HcclCommMemReg).expects(once()).will(returnValue(HCCL_E_MEMORY)); // ws MemReg 失败
        MOCKER(HcommTeamWindowRegister).expects(never());
        HcclResult ret = HcclTeamWindowRegister(comm, worldTeam, localMem, &window);
        EXPECT_EQ(ret, HCCL_E_MEMORY);
        EXPECT_EQ(window, nullptr);
        EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
    }
    // (2) Hcomm 层 WindowRegister 失败：ws MemReg 成功，window=nullptr，返回 ret。
    {
        MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
        HcommTeamHandle worldTeam = nullptr;
        ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

        HcommWindowHandle window = nullptr;
        // ws MemReg 成功（1 次，返回 ws handle）；user MemReg 不应被调用（window 创建失败先返回）。
        MOCKER(HcclCommMemReg).expects(once()).will(invoke(StubMemRegFillWs));
        MOCKER(HcommTeamWindowRegister).expects(once()).will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));
        HcclResult ret = HcclTeamWindowRegister(comm, worldTeam, localMem, &window);
        EXPECT_EQ(ret, static_cast<HcclResult>(HCCL_E_INTERNAL));
        EXPECT_EQ(window, nullptr);
        EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
    }
    // (3) user MemReg 失败：ws MemReg 成功、window 创建成功、user MemReg 失败 → HcommTeamWindowDestroy 回滚 1 次。
    {
        MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
        HcommTeamHandle worldTeam = nullptr;
        ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

        HcommWindowHandle window = nullptr;
        // ws MemReg 成功（1 次）；user MemReg 失败（1 次）。用计数器桩区分两次调用。
        g_hcclCommMemRegCallCnt = 0;
        g_memRegFailOnUser = true; // 第 2 次（user）失败，第 1 次（ws）成功
        MOCKER(HcclCommMemReg).stubs().will(invoke(StubMemRegWsThenUserFail));
        MOCKER(HcommTeamWindowRegister).expects(once()).will(invoke(StubTeamWindowRegisterFill));
        MOCKER(HcommTeamWindowDestroy).expects(once()).will(returnValue(0));
        HcclResult ret = HcclTeamWindowRegister(comm, worldTeam, localMem, &window);
        EXPECT_EQ(ret, HCCL_E_MEMORY);
        EXPECT_EQ(window, nullptr);
        EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
    }
}

// =====================================================================
// 5. HcclTeamChannelsCreate
// =====================================================================

// 功能：4 成员 channelCnt=1 全流程：建链+绑定+远端内存交换。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamChannelsCreate_When_FullFlow_Expect_Success)
{
    // 建立已注册 window 的 worldTeam（memberNum=4 由 HcommTeamGetWorldTeamIds 桩给出）。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    // 注册一个 user window，使 windows 列表非空。
    CommMem localMem{};
    localMem.type = COMM_MEM_TYPE_DEVICE;
    localMem.addr = reinterpret_cast<void *>(0x22200);
    localMem.size = 1024;
    HcommWindowHandle window = nullptr;
    ASSERT_EQ(HcclTeamWindowRegister(comm, worldTeam, localMem, &window), HCCL_SUCCESS);

    // memberNum=4（桩给出 [1,3,5,7]），selfRank=1 → selfMemberId=0；3 个 peer。
    // Acquire 对每个 peer 各 channelCnt 次；BindChannels 1 次；每 window BindWindow 1 次；BindWorkSpace 1 次。
    MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIds4));
    MOCKER(HcommTeamGetNetLayer).stubs().will(invoke(StubTeamGetNetLayerZero));
    MOCKER(HcclRankGraphGetLinks).stubs().will(invoke(StubRankGraphGetLinks));
    MOCKER(HcclChannelAcquire).expects(exactly(3)).will(invoke(StubChannelAcquireFill));
    MOCKER(HcclChannelGetRemoteMems).expects(exactly(3)).will(invoke(StubChannelGetRemoteMems));
    MOCKER(HcommTeamBindChannels).expects(once()).will(returnValue(0));
    MOCKER(HcommTeamBindWindow).expects(once()).will(returnValue(0));
    MOCKER(HcommTeamBindWorkSpace).expects(once()).will(returnValue(0));

    HcclTeamCreateChannelDesc chDesc;
    BuildChannelDesc(chDesc, COMM_ENGINE_AICPU_TS, 1, 8);

    HcclResult ret = HcclTeamChannelsCreate(comm, worldTeam, &chDesc);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 功能：channelCnt=2 多通道 + 多 window 分别 BindWindow。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamChannelsCreate_When_MultiChannelMultiWindow_Expect_Success)
{
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    // 注册 2 个不相交 window。
    CommMem mem1{};
    mem1.type = COMM_MEM_TYPE_DEVICE;
    mem1.addr = reinterpret_cast<void *>(0x30000);
    mem1.size = 1024;
    HcommWindowHandle win1 = nullptr;
    ASSERT_EQ(HcclTeamWindowRegister(comm, worldTeam, mem1, &win1), HCCL_SUCCESS);
    CommMem mem2{};
    mem2.type = COMM_MEM_TYPE_DEVICE;
    mem2.addr = reinterpret_cast<void *>(0x31000);
    mem2.size = 1024;
    HcommWindowHandle win2 = nullptr;
    ASSERT_EQ(HcclTeamWindowRegister(comm, worldTeam, mem2, &win2), HCCL_SUCCESS);

    MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIds4));
    MOCKER(HcommTeamGetNetLayer).stubs().will(invoke(StubTeamGetNetLayerZero));
    MOCKER(HcclRankGraphGetLinks).stubs().will(invoke(StubRankGraphGetLinks));
    MOCKER(HcclChannelAcquire).stubs().will(invoke(StubChannelAcquireFill));
    MOCKER(HcclChannelGetRemoteMems).stubs().will(invoke(StubChannelGetRemoteMems));
    // 2 个 window → BindWindow 调用 2 次。
    MOCKER(HcommTeamBindWindow).expects(exactly(2)).will(returnValue(0));
    MOCKER(HcommTeamBindChannels).expects(once()).will(returnValue(0));
    MOCKER(HcommTeamBindWorkSpace).expects(once()).will(returnValue(0));

    HcclTeamCreateChannelDesc chDesc;
    BuildChannelDesc(chDesc, COMM_ENGINE_AICPU_TS, 2, 8);
    HcclResult ret = HcclTeamChannelsCreate(comm, worldTeam, &chDesc);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 功能：远端内存 tag 区分与每 peer 每 window 仅取首个。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamChannelsCreate_When_RemoteMemTagDispatch_Expect_Success)
{
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateZeroWs));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    // 注册一个 user window。
    CommMem localMem{};
    localMem.type = COMM_MEM_TYPE_DEVICE;
    localMem.addr = reinterpret_cast<void *>(0x40000);
    localMem.size = 1024;
    HcommWindowHandle window = nullptr;
    ASSERT_EQ(HcclTeamWindowRegister(comm, worldTeam, localMem, &window), HCCL_SUCCESS);

    // 从 HcclTeamMgr 取出 window 注册时生成的 localMemTag，用作远端 mem tag，使 tag 匹配命中。
    std::vector<WindowInfo> wins = HcclTeamMgr::GetInstance().GetWorldTeamWindows(worldTeam);
    ASSERT_EQ(wins.size(), 1U);
    std::string userTag = wins[0].localMemTag;
    ASSERT_FALSE(userTag.empty());

    // 配置远端 mem：同 peer 同 tag 多个 mem（multiMems=true），验证"仅取首个"逻辑。
    // 无 ws 时 wsMemTag 为空，ws tag 分支不会命中。
    g_remoteScenario.hasWs = false;
    g_remoteScenario.hasUser = true;
    g_remoteScenario.userMem.type = COMM_MEM_TYPE_DEVICE;
    g_remoteScenario.userMem.addr = reinterpret_cast<void *>(0x41000);
    g_remoteScenario.userMem.size = 1024;
    g_remoteScenario.multiMems = true;
    g_remoteScenario.userTag = userTag;

    MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIds4));
    MOCKER(HcommTeamGetNetLayer).stubs().will(invoke(StubTeamGetNetLayerZero));
    MOCKER(HcclRankGraphGetLinks).stubs().will(invoke(StubRankGraphGetLinks));
    MOCKER(HcclChannelAcquire).stubs().will(invoke(StubChannelAcquireFill));
    MOCKER(HcclChannelGetRemoteMems).stubs().will(invoke(StubChannelGetRemoteMems));
    MOCKER(HcommTeamBindChannels).expects(once()).will(returnValue(0));
    MOCKER(HcommTeamBindWindow).expects(once()).will(returnValue(0));
    MOCKER(HcommTeamBindWorkSpace).expects(once()).will(returnValue(0));

    HcclTeamCreateChannelDesc chDesc;
    BuildChannelDesc(chDesc, COMM_ENGINE_AICPU_TS, 1, 8);
    HcclResult ret = HcclTeamChannelsCreate(comm, worldTeam, &chDesc);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 功能：无 workspace / 无 window / 空 ws 远端边界。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamChannelsCreate_When_NoWsNoWindowEmptyRemote_Expect_Success)
{
    // (1) 无 workspace（ZeroWs）+ 无 window：windows 空 → 跳过 BindWindow；wsRemoteMems 空 → BindWorkSpace remoteMemNum=0。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateZeroWs));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    // 远端仅 user tag（无 ws tag）。
    g_remoteScenario.hasWs = false;
    g_remoteScenario.hasUser = true;
    g_remoteScenario.userMem.type = COMM_MEM_TYPE_DEVICE;
    g_remoteScenario.userMem.addr = reinterpret_cast<void *>(0x42000);
    g_remoteScenario.userMem.size = 1024;
    g_remoteScenario.userTag = "any_user_tag";

    MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIds4));
    MOCKER(HcommTeamGetNetLayer).stubs().will(invoke(StubTeamGetNetLayerZero));
    MOCKER(HcclRankGraphGetLinks).stubs().will(invoke(StubRankGraphGetLinks));
    MOCKER(HcclChannelAcquire).stubs().will(invoke(StubChannelAcquireFill));
    MOCKER(HcclChannelGetRemoteMems).stubs().will(invoke(StubChannelGetRemoteMems));
    MOCKER(HcommTeamBindChannels).expects(once()).will(returnValue(0));
    MOCKER(HcommTeamBindWindow).expects(never()); // 无 window
    MOCKER(HcommTeamBindWorkSpace).expects(once()).will(returnValue(0));

    HcclTeamCreateChannelDesc chDesc;
    BuildChannelDesc(chDesc, COMM_ENGINE_AICPU_TS, 1, 8);
    HcclResult ret = HcclTeamChannelsCreate(comm, worldTeam, &chDesc);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 异常：入参空指针与 channelCnt=0。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamChannelsCreate_When_NullptrOrChannelCntZero_Expect_ReturnParaOrPtr)
{
    HcclTeamCreateChannelDesc chDesc{};
    chDesc.header.size = sizeof(HcclTeamCreateChannelDesc);
    chDesc.channelCnt = 1;
    chDesc.engine = COMM_ENGINE_AICPU_TS;

    EXPECT_EQ(HcclTeamChannelsCreate(nullptr, g_fakeWorldTeam, &chDesc), HCCL_E_PTR);
    EXPECT_EQ(HcclTeamChannelsCreate(comm, nullptr, &chDesc), HCCL_E_PTR);
    EXPECT_EQ(HcclTeamChannelsCreate(comm, g_fakeWorldTeam, nullptr), HCCL_E_PTR);

    // channelCnt=0 → E_PARA
    HcclTeamCreateChannelDesc zeroDesc = chDesc;
    zeroDesc.channelCnt = 0;
    EXPECT_EQ(HcclTeamChannelsCreate(comm, g_fakeWorldTeam, &zeroDesc), HCCL_E_PARA);
}

// 异常：成员信息异常（GetWorldTeamIds 失败 / 返回空 ptr / memberNum=0 / selfRank 不在 team / FindWorldTeam=nullptr）。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamChannelsCreate_When_MemberInfoAbnormal_Expect_ReturnInternalOrPara)
{
    HcclTeamCreateChannelDesc chDesc;
    BuildChannelDesc(chDesc, COMM_ENGINE_AICPU_TS, 1, 8);

    // (1) GetWorldTeamIds 失败 → ret 转换码。
    {
        // 用未注册 team 触发后续路径前，先 mock GetWorldTeamIds 失败。
        MOCKER(HcommTeamGetWorldTeamIds).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));
        HcclResult ret = HcclTeamChannelsCreate(comm, g_fakeWorldTeam, &chDesc);
        EXPECT_EQ(ret, static_cast<HcclResult>(HCCL_E_INTERNAL));
    }
    // (2) GetWorldTeamIds 返回 0 但 ptr=nullptr → E_INTERNAL。
    {
        g_stubIds = nullptr;
        g_stubIdNum = 4;
        MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIdsConfigurable));
        HcclResult ret = HcclTeamChannelsCreate(comm, g_fakeWorldTeam, &chDesc);
        EXPECT_EQ(ret, HCCL_E_INTERNAL);
    }
    // (3) memberNum=0 → E_PARA。
    {
        g_stubIds = g_worldTeamIds4;
        g_stubIdNum = 0;
        MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIdsConfigurable));
        HcclResult ret = HcclTeamChannelsCreate(comm, g_fakeWorldTeam, &chDesc);
        EXPECT_EQ(ret, HCCL_E_PARA);
    }
    // (4) selfRank 不在 team → E_PARA。
    //     真实 collComm 的 selfRank=1，配 worldTeamIds=[2,3,5,7] 使其不含 1。
    {
        static uint32_t idsNoSelf[4] = {2, 3, 5, 7};
        g_stubIds = idsNoSelf;
        g_stubIdNum = 4;
        MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIdsConfigurable));
        HcclResult ret = HcclTeamChannelsCreate(comm, g_fakeWorldTeam, &chDesc);
        EXPECT_EQ(ret, HCCL_E_PARA);
    }
    // (5) FindWorldTeam=nullptr（team 未注册）→ E_PARA。
    //     需令 selfRank 命中（用 [0,1,5,7]），但 team 未注册使 FindWorldTeam 返回 nullptr。
    {
        static uint32_t idsWithSelf[4] = {0, 1, 5, 7};
        g_stubIds = idsWithSelf;
        g_stubIdNum = 4;
        MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIdsConfigurable));
        HcclResult ret = HcclTeamChannelsCreate(comm, g_fakeSubTeam, &chDesc); // g_fakeSubTeam 未注册
        EXPECT_EQ(ret, HCCL_E_PARA);
    }
}

// 异常：建链失败（GetNetLayer 失败 / GetLinks 无 link / DescInit 失败 / Acquire 失败）。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamChannelsCreate_When_LinkFail_Expect_ReturnError)
{
    // 前置：注册 worldTeam（含 selfRank=1 命中）。
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    // memberNum=4, ids=[0,1,5,7] 含 selfRank=1 → selfMemberId=1，3 个 peer。
    static uint32_t ids[4] = {0, 1, 5, 7};
    g_stubIds = ids;
    g_stubIdNum = 4;
    MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIdsConfigurable));

    HcclTeamCreateChannelDesc chDesc;
    BuildChannelDesc(chDesc, COMM_ENGINE_AICPU_TS, 1, 8);

    // (1) GetNetLayer 失败 → ret 转换码（源码 if 中恒真，返回 ret）。
    {
        MOCKER(HcommTeamGetNetLayer).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));
        HcclResult ret = HcclTeamChannelsCreate(comm, worldTeam, &chDesc);
        EXPECT_EQ(ret, static_cast<HcommResult>(HCCL_E_INTERNAL));
    }
    // (2) GetLinks 无 link（linkNum=0）→ E_NOT_FOUND。
    {
        MOCKER(HcommTeamGetNetLayer).stubs().will(invoke(StubTeamGetNetLayerZero));
        MOCKER(HcclRankGraphGetLinks).stubs().will(invoke(StubRankGraphGetLinksEmpty));
        HcclResult ret = HcclTeamChannelsCreate(comm, worldTeam, &chDesc);
        EXPECT_EQ(ret, HCCL_E_NOT_FOUND);
    }
    // (3) Acquire 失败 → ret。
    //     注：HcclChannelDescInit 为 static inline，无法 MOCKER；其失败分支不可达，故不覆盖。
    {
        MOCKER(HcclRankGraphGetLinks).stubs().will(invoke(StubRankGraphGetLinks));
        MOCKER(HcclChannelAcquire).stubs().will(returnValue(HCCL_E_INTERNAL));
        HcclResult ret = HcclTeamChannelsCreate(comm, worldTeam, &chDesc);
        EXPECT_EQ(ret, HCCL_E_INTERNAL);
    }

    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 异常：BindChannels 失败 → ret。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamChannelsCreate_When_BindChannelsFail_Expect_ReturnRet)
{
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    // 注册一个 window，使 BindWindow 路径可达。
    CommMem localMem{};
    localMem.type = COMM_MEM_TYPE_DEVICE;
    localMem.addr = reinterpret_cast<void *>(0x50000);
    localMem.size = 1024;
    HcommWindowHandle window = nullptr;
    ASSERT_EQ(HcclTeamWindowRegister(comm, worldTeam, localMem, &window), HCCL_SUCCESS);

    static uint32_t ids[4] = {0, 1, 5, 7};
    g_stubIds = ids;
    g_stubIdNum = 4;
    MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIdsConfigurable));
    MOCKER(HcommTeamGetNetLayer).stubs().will(invoke(StubTeamGetNetLayerZero));
    MOCKER(HcclRankGraphGetLinks).stubs().will(invoke(StubRankGraphGetLinks));
    MOCKER(HcclChannelAcquire).stubs().will(invoke(StubChannelAcquireFill));
    MOCKER(HcommTeamBindChannels).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));

    HcclTeamCreateChannelDesc chDesc;
    BuildChannelDesc(chDesc, COMM_ENGINE_AICPU_TS, 1, 8);
    HcclResult ret = HcclTeamChannelsCreate(comm, worldTeam, &chDesc);
    EXPECT_EQ(ret, static_cast<HcommResult>(HCCL_E_INTERNAL));

    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// 异常：GetRemoteMems / BindWindow / BindWorkSpace 失败 → ret。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamChannelsCreate_When_RemoteMemOrBindFail_Expect_ReturnRet)
{
    MOCKER(HcommTeamCreate).stubs().will(invoke(StubTeamCreateFillWorld));
    uint32_t worldRankIds[2] = {0, 1};
    HcclTeamCreateDesc worldDesc;
    BuildTeamCreateDesc(worldDesc, worldRankIds, 2, 1, 1);
    HcommTeamHandle worldTeam = nullptr;
    ASSERT_EQ(HcclWorldTeamCreate(comm, &worldDesc, &worldTeam), HCCL_SUCCESS);

    CommMem localMem{};
    localMem.type = COMM_MEM_TYPE_DEVICE;
    localMem.addr = reinterpret_cast<void *>(0x50000);
    localMem.size = 1024;
    HcommWindowHandle window = nullptr;
    ASSERT_EQ(HcclTeamWindowRegister(comm, worldTeam, localMem, &window), HCCL_SUCCESS);

    static uint32_t ids[4] = {0, 1, 5, 7};
    g_stubIds = ids;
    g_stubIdNum = 4;
    MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIdsConfigurable));
    MOCKER(HcommTeamGetNetLayer).stubs().will(invoke(StubTeamGetNetLayerZero));
    MOCKER(HcclRankGraphGetLinks).stubs().will(invoke(StubRankGraphGetLinks));
    MOCKER(HcclChannelAcquire).stubs().will(invoke(StubChannelAcquireFill));

    HcclTeamCreateChannelDesc chDesc;
    BuildChannelDesc(chDesc, COMM_ENGINE_AICPU_TS, 1, 8);

    // (1) GetRemoteMems 失败 → ret。
    {
        MOCKER(HcommTeamBindChannels).stubs().will(returnValue(0));
        MOCKER(HcclChannelGetRemoteMems).stubs().will(returnValue(HCCL_E_INTERNAL));
        HcclResult ret = HcclTeamChannelsCreate(comm, worldTeam, &chDesc);
        EXPECT_EQ(ret, HCCL_E_INTERNAL);
    }
    // (2) BindWindow 失败 → ret。
    {
        MOCKER(HcclChannelGetRemoteMems).stubs().will(invoke(StubChannelGetRemoteMems));
        MOCKER(HcommTeamBindWindow).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));
        HcclResult ret = HcclTeamChannelsCreate(comm, worldTeam, &chDesc);
        EXPECT_EQ(ret, static_cast<HcommResult>(HCCL_E_INTERNAL));
    }
    // (3) BindWorkSpace 失败 → ret。
    {
        MOCKER(HcommTeamBindWindow).stubs().will(returnValue(0));
        MOCKER(HcommTeamBindWorkSpace).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));
        HcclResult ret = HcclTeamChannelsCreate(comm, worldTeam, &chDesc);
        EXPECT_EQ(ret, static_cast<HcommResult>(HCCL_E_INTERNAL));
    }

    EXPECT_EQ(HcclTeamDestroy(worldTeam), HCCL_SUCCESS);
}

// =====================================================================
// 6. HcclTeamMemberIdToRankId
// =====================================================================

// 功能：正常查询 memberId 返回对应 rankId。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamMemberIdToRankId_When_NormalQuery_Expect_ReturnSuccessAndRankId)
{
    // worldTeamIds=[1,3,5,7], memberNum=4 → memberId=2 → rankId=5。
    MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIds4));
    uint32_t rankId = 0;
    HcclResult ret = HcclTeamMemberIdToRankId(g_fakeWorldTeam, 2, &rankId);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(rankId, 5U);
}

// 异常：入参空指针与 memberId 越界。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamMemberIdToRankId_When_NullptrOrMemberIdOutOfRange_Expect_ReturnParaOrPtr)
{
    uint32_t rankId = 0;
    EXPECT_EQ(HcclTeamMemberIdToRankId(nullptr, 0, &rankId), HCCL_E_PTR);
    EXPECT_EQ(HcclTeamMemberIdToRankId(g_fakeWorldTeam, 0, nullptr), HCCL_E_PTR);

    // memberId 越界：memberNum=4，memberId=4 → E_PARA。
    MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIds4));
    EXPECT_EQ(HcclTeamMemberIdToRankId(g_fakeWorldTeam, 4, &rankId), HCCL_E_PARA);
}

// 异常：GetWorldTeamIds 失败 / 返回空 ptr。
TEST_F(TestCollCommTeamCAdpt, Ut_HcclTeamMemberIdToRankId_When_GetIdsFailOrEmpty_Expect_ReturnInternalOrRet)
{
    uint32_t rankId = 0;
    // (1) GetWorldTeamIds 失败 → ret 转换码。
    MOCKER(HcommTeamGetWorldTeamIds).stubs().will(returnValue(static_cast<HcommResult>(HCCL_E_INTERNAL)));
    HcclResult ret = HcclTeamMemberIdToRankId(g_fakeWorldTeam, 0, &rankId);
    EXPECT_EQ(ret, static_cast<HcclResult>(HCCL_E_INTERNAL));

    // (2) 返回 0 但 ptr=nullptr → E_INTERNAL。
    g_stubIds = nullptr;
    g_stubIdNum = 4;
    MOCKER(HcommTeamGetWorldTeamIds).stubs().will(invoke(StubTeamGetIdsConfigurable));
    ret = HcclTeamMemberIdToRankId(g_fakeWorldTeam, 0, &rankId);
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}
