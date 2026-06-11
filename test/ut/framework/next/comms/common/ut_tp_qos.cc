/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "gtest/gtest.h"
#include <mockcpp/mokc.h>
#include <mockcpp/mockcpp.hpp>

#include <cstring>

#include "tp_qos.h"
#include "hccp.h"
#include "orion_adapter_hccp.h"

using namespace Hccl;

class TpQosTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "TpQosTest tests set up." << std::endl;
    }

    static void TearDownTestCase()
    {
        GlobalMockObject::verify();
        std::cout << "TpQosTest tests tear down." << std::endl;
    }

    virtual void SetUp()
    {
        GlobalMockObject::verify();
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
    }
};

TEST_F(TpQosTest, Ut_CalSlAvailableCnt_When_VariousMasks_Expect_CorrectCount)
{
    EXPECT_EQ(TpQosCalSlAvailableCnt(0x0U), 0U);
    EXPECT_EQ(TpQosCalSlAvailableCnt(0xeU), 3U);
    EXPECT_EQ(TpQosCalSlAvailableCnt(0xfU), 4U);
    EXPECT_EQ(TpQosCalSlAvailableCnt(0xffffU), 16U);
}

TEST_F(TpQosTest, Ut_SlValueAtRankInMask16_When_SlMask0xe_Expect_BitOrder)
{
    EXPECT_EQ(TpQosSlValueAtRankInMask16(0xeU, 0U), 1U);
    EXPECT_EQ(TpQosSlValueAtRankInMask16(0xeU, 1U), 2U);
    EXPECT_EQ(TpQosSlValueAtRankInMask16(0xeU, 2U), 3U);
}

TEST_F(TpQosTest, Ut_ReadSlAvailableMask16_When_SlBitmapSet_Expect_Mask)
{
    TpAttr attr{};
    attr.slBitmap = 0xeU;
    EXPECT_EQ(TpQosReadSlAvailableMask16(attr), 0xeU);
}

TEST_F(TpQosTest, Ut_ProtocolCommitsMappedSl_When_TpOrUboe_Expect_True)
{
    EXPECT_TRUE(TpQosProtocolCommitsMappedSl(TpProtocol::TP));
    EXPECT_TRUE(TpQosProtocolCommitsMappedSl(TpProtocol::UBOE));
    EXPECT_FALSE(TpQosProtocolCommitsMappedSl(TpProtocol::CTP));
}

TEST_F(TpQosTest, Ut_PolicyInputFrom_When_ParamSet_Expect_FieldsCopied)
{
    RaUbGetTpInfoParam param(IpAddress("1.0.0.1"), IpAddress("1.0.0.2"), TpProtocol::UBOE);
    param.qos = 5U;
    param.slLevelCount = 2U;
    param.loopFirstTpLowestSl = true;

    const TpQosPolicyInput policy = TpQosPolicyInputFrom(param);
    EXPECT_EQ(policy.tpProtocol, TpProtocol::UBOE);
    EXPECT_EQ(policy.qos, 5U);
    EXPECT_EQ(policy.slLevelCount, 2U);
    EXPECT_TRUE(policy.loopFirstTpLowestSl);
}

TEST_F(TpQosTest, Ut_SelectTpListEntry_UboeQos7_SlMask0xe_Expect_Index0_MappedSl1)
{
    TpQosPolicyInput policy{};
    policy.tpProtocol = TpProtocol::UBOE;
    policy.qos = 7U;

    uint32_t tpListIndex = 0U;
    uint32_t mappedSl = 0U;
    EXPECT_EQ(TpQosSelectTpListEntry(policy, 8U, 0xeU, tpListIndex, mappedSl), HCCL_SUCCESS);
    EXPECT_EQ(tpListIndex, 0U);
    EXPECT_EQ(mappedSl, 1U);
}

TEST_F(TpQosTest, Ut_SelectTpListEntry_UboeQos0_SlMask0xe_Expect_Index7_MappedSl3)
{
    TpQosPolicyInput policy{};
    policy.tpProtocol = TpProtocol::UBOE;
    policy.qos = 0U;

    uint32_t tpListIndex = 0U;
    uint32_t mappedSl = 0U;
    EXPECT_EQ(TpQosSelectTpListEntry(policy, 8U, 0xeU, tpListIndex, mappedSl), HCCL_SUCCESS);
    EXPECT_EQ(tpListIndex, 7U);
    EXPECT_EQ(mappedSl, 3U);
}

TEST_F(TpQosTest, Ut_SelectTpListEntry_EmptySlMask_Expect_EInternal)
{
    TpQosPolicyInput policy{};
    policy.tpProtocol = TpProtocol::CTP;

    uint32_t tpListIndex = 0U;
    uint32_t mappedSl = 0U;
    EXPECT_EQ(TpQosSelectTpListEntry(policy, 4U, 0U, tpListIndex, mappedSl), HCCL_E_INTERNAL);
}

TEST_F(TpQosTest, Ut_SelectTpListEntry_NTpZero_Expect_EInternal)
{
    TpQosPolicyInput policy{};
    policy.tpProtocol = TpProtocol::CTP;

    uint32_t tpListIndex = 0U;
    uint32_t mappedSl = 0U;
    EXPECT_EQ(TpQosSelectTpListEntry(policy, 0U, 0xeU, tpListIndex, mappedSl), HCCL_E_INTERNAL);
}

TEST_F(TpQosTest, Ut_SelectTpListEntry_LoopFirstTpLowestSl_Expect_Index0_LowestSl)
{
    TpQosPolicyInput policy{};
    policy.tpProtocol = TpProtocol::CTP;
    policy.loopFirstTpLowestSl = true;
    policy.qos = 5U;

    uint32_t tpListIndex = 0U;
    uint32_t mappedSl = 0U;
    EXPECT_EQ(TpQosSelectTpListEntry(policy, 4U, 0xeU, tpListIndex, mappedSl), HCCL_SUCCESS);
    EXPECT_EQ(tpListIndex, 0U);
    EXPECT_EQ(mappedSl, 1U);
}

TEST_F(TpQosTest, Ut_SelectTpListEntry_CtpGroupedPolicy_Expect_Success)
{
    TpQosPolicyInput policy{};
    policy.tpProtocol = TpProtocol::CTP;
    policy.qos = 5U;

    uint32_t tpListIndex = 0U;
    uint32_t mappedSl = 0U;
    EXPECT_EQ(TpQosSelectTpListEntry(policy, 4U, 0xfU, tpListIndex, mappedSl), HCCL_SUCCESS);
    EXPECT_LT(tpListIndex, 4U);
}

TEST_F(TpQosTest, Ut_SelectTpListEntry_SlLevelCountLimits_Expect_Success)
{
    TpQosPolicyInput policy{};
    policy.tpProtocol = TpProtocol::CTP;
    policy.qos = 2U;
    policy.slLevelCount = 2U;

    uint32_t tpListIndex = 0U;
    uint32_t mappedSl = 0U;
    EXPECT_EQ(TpQosSelectTpListEntry(policy, 4U, 0xeU, tpListIndex, mappedSl), HCCL_SUCCESS);
    EXPECT_LT(tpListIndex, 4U);
}

TEST_F(TpQosTest, Ut_ResolveUboeDscpLookupQos_UboeEightTp_Expect_RequestQos)
{
    TpQosPolicyInput policy{};
    policy.tpProtocol = TpProtocol::UBOE;
    policy.qos = 7U;
    EXPECT_EQ(TpQosResolveUboeDscpLookupQos(policy, 8U, 0xeU), 7U);
}

TEST_F(TpQosTest, Ut_ResolveUboeDscpLookupQos_LoopFirst_Expect_Zero)
{
    TpQosPolicyInput policy{};
    policy.loopFirstTpLowestSl = true;
    EXPECT_EQ(TpQosResolveUboeDscpLookupQos(policy, 4U, 0xeU), 0U);
}

TEST_F(TpQosTest, Ut_CommitMappedSlToTpAttr_When_InvalidHandle_Expect_EInternal)
{
    EXPECT_EQ(TpQosCommitMappedSlToTpAttr(nullptr, 1U, 1U), HCCL_E_INTERNAL);
    EXPECT_EQ(TpQosCommitMappedSlToTpAttr(reinterpret_cast<RdmaHandle>(0x1), 0U, 1U), HCCL_E_INTERNAL);
}

TEST_F(TpQosTest, Ut_CommitMappedSlToTpAttr_When_Valid_Expect_Success)
{
    MOCKER(HrtRaSetTpAttrAsync).stubs().will(returnValue(HCCL_SUCCESS));
    const RdmaHandle handle = reinterpret_cast<RdmaHandle>(0x100);
    EXPECT_EQ(TpQosCommitMappedSlToTpAttr(handle, 0x1234U, 1U), HCCL_SUCCESS);
}

TEST_F(TpQosTest, Ut_CommitUboeDscpToTpAttr_When_InvalidHandle_Expect_EInternal)
{
    EXPECT_EQ(TpQosCommitUboeDscpToTpAttr(nullptr, 0x1234U, 33U), HCCL_E_INTERNAL);
    EXPECT_EQ(TpQosCommitUboeDscpToTpAttr(reinterpret_cast<RdmaHandle>(0x1), 0U, 33U), HCCL_E_INTERNAL);
}

TEST_F(TpQosTest, Ut_CommitAttrsAfterSlMapping_PcieStd_Expect_SkipSetTpAttr)
{
    TpQosPolicyInput policy{};
    policy.tpProtocol = TpProtocol::TP;
    TpAttr tpAttr{};
    const RdmaHandle handle = reinterpret_cast<RdmaHandle>(0x100);
    EXPECT_EQ(
        TpQosCommitAttrsAfterSlMapping(handle, true, policy, tpAttr, 0x1234U, 1U, 8U, 0xeU, 0U), HCCL_SUCCESS);
}

TEST_F(TpQosTest, Ut_CommitAttrsAfterSlMapping_Ctp_Expect_NoSetTpAttr)
{
    TpQosPolicyInput policy{};
    policy.tpProtocol = TpProtocol::CTP;
    TpAttr tpAttr{};
    const RdmaHandle handle = reinterpret_cast<RdmaHandle>(0x100);
    EXPECT_EQ(
        TpQosCommitAttrsAfterSlMapping(handle, false, policy, tpAttr, 0x1234U, 1U, 4U, 0xfU, 0U), HCCL_SUCCESS);
}

static int StubRaGetHccnCfgDscpList(struct RaInfo *info, enum HccnCfgKey key, char *value, unsigned int *valueLen)
{
    (void)info;
    (void)key;
    const char *cfg = "10,20,30";
    const size_t len = std::strlen(cfg);
    if (value != nullptr && valueLen != nullptr && *valueLen >= len) {
        std::memcpy(value, cfg, len);
        *valueLen = static_cast<unsigned int>(len);
    }
    return 0;
}

static int StubRaGetHccnCfgDscpPair(struct RaInfo *info, enum HccnCfgKey key, char *value, unsigned int *valueLen)
{
    (void)info;
    (void)key;
    const char *cfg = "1,25,3,35";
    const size_t len = std::strlen(cfg);
    if (value != nullptr && valueLen != nullptr && *valueLen >= len) {
        std::memcpy(value, cfg, len);
        *valueLen = static_cast<unsigned int>(len);
    }
    return 0;
}

TEST_F(TpQosTest, Ut_GetDscpByQosFromHccnCfg_When_RaGetFails_Expect_False)
{
    MOCKER(RaGetHccnCfg).stubs().will(returnValue(-1));
    uint8_t dscp = 0U;
    EXPECT_FALSE(TpQosGetDscpByQosFromHccnCfg(0U, 0U, dscp));
}

TEST_F(TpQosTest, Ut_GetDscpByQosFromHccnCfg_When_ListCfg_Expect_DscpByIndex)
{
    MOCKER(RaGetHccnCfg).stubs().will(invoke(StubRaGetHccnCfgDscpList));
    uint8_t dscp = 0U;
    EXPECT_TRUE(TpQosGetDscpByQosFromHccnCfg(0U, 1U, dscp));
    EXPECT_EQ(dscp, 20U);
}

TEST_F(TpQosTest, Ut_GetDscpByQosFromHccnCfg_When_PairCfg_Expect_DscpByQosKey)
{
    MOCKER(RaGetHccnCfg).stubs().will(invoke(StubRaGetHccnCfgDscpPair));
    uint8_t dscp = 0U;
    EXPECT_TRUE(TpQosGetDscpByQosFromHccnCfg(0U, 3U, dscp));
    EXPECT_EQ(dscp, 35U);
}

TEST_F(TpQosTest, Ut_CommitAttrsAfterSlMapping_Uboe_Expect_CommitSlAndDscp)
{
    MOCKER(HrtRaSetTpAttrAsync).stubs().will(returnValue(HCCL_SUCCESS));
    MOCKER(RaGetHccnCfg).stubs().will(invoke(StubRaGetHccnCfgDscpList));

    TpQosPolicyInput policy{};
    policy.tpProtocol = TpProtocol::UBOE;
    policy.qos = 7U;
    TpAttr tpAttr{};
    tpAttr.dscpConfigMode = 0;
    const RdmaHandle handle = reinterpret_cast<RdmaHandle>(0x100);
    EXPECT_EQ(
        TpQosCommitAttrsAfterSlMapping(handle, false, policy, tpAttr, 0x1234U, 1U, 8U, 0xeU, 0U), HCCL_SUCCESS);
}
