/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include "gtest/gtest.h"
#include <mockcpp/mockcpp.hpp>
#include <stdio.h>
#include "mem_host_pub.h"
#include <string>
#include <stdlib.h>
#include <iostream>
#include <fstream>
#include "llt_hccl_stub_sal_pub.h"
#include "calc_crc.h"

#define private public
#include "rank_consistentcy_checker.h"
#undef private

using namespace std;
using namespace hccl;


class RankConSistentTest : public testing::Test
{
protected:
    static void SetUpTestCase()
    {
        std::cout << "\033[36m--RankConsistentcyChecker SetUP--\033[0m" << std::endl;
    }
    static void TearDownTestCase()
    {
        std::cout << "\033[36m--RankConsistentcyChecker TearDown--\033[0m" << std::endl;
    }
    virtual void SetUp()
    {
        std::cout << "A Test SetUP" << std::endl;
    }
    virtual void TearDown()
    {
        std::cout << "A Test TearDown" << std::endl;
    }
};

#if 1 //这个用例其实没什么意义
TEST_F(RankConSistentTest, ut_Compare_Cann_Version)
{
    RankConsistentcyChecker *implObj = new RankConsistentcyChecker();
    implObj->SetCheckCannVersionSwitch(true);

    bool ret;
    HcclCheckInfo checkInfo;
    HcclCheckInfo checkInfoRecv;

    // 一端版本为"1.83.T6.0.B114", 另一端为""
    std::string cannVersion1 = "1.83.T6.0.B114";
    strncpy_s(checkInfo.version, MAX_CANN_VERSION_LEN, cannVersion1.c_str(), cannVersion1.size());
    ret = implObj->CompareFrame(checkInfo, checkInfoRecv);
    EXPECT_EQ(ret, false);

    // 一端版本为"1.83.T6.0.B114", 另一端为"1.83.T6.0.B115"
    std::string cannVersion2 = "1.83.T6.0.B115";
    strncpy_s(checkInfoRecv.version, MAX_CANN_VERSION_LEN, cannVersion2.c_str(), cannVersion2.size());
    ret = implObj->CompareFrame(checkInfo, checkInfoRecv);
    EXPECT_EQ(ret, true);

    // 两端均为"1.83.T6.0.B114"
    strncpy_s(checkInfoRecv.version, MAX_CANN_VERSION_LEN, cannVersion1.c_str(), cannVersion1.size());
    ret = implObj->CompareFrame(checkInfo, checkInfoRecv);
    EXPECT_EQ(ret, false);

    implObj->SetCheckCannVersionSwitch(false);

    delete implObj;
}
#endif

TEST_F(RankConSistentTest, ut_Compare_check_error)
{
    RankConsistentcyChecker consistent;
    HcclCheckInfo checkInfo;
    HcclCheckInfo checkInfoRecv;

    HcclCRCInfo crcInfo;
    crcInfo.configFileExist_ = false;
    crcInfo.crcNum = 1;
    crcInfo.crcArray[0] = 0;
    HcclCMDInfo cmdInfo;
    cmdInfo.cmdType = HcclCMDType::HCCL_CMD_ALLREDUCE;
    cmdInfo.count = 1024;
    cmdInfo.dataType = HCCL_DATA_TYPE_INT8;
    checkInfo.crcInfoGlobal = crcInfo;
    checkInfo.crcInfoOp = crcInfo;
    checkInfo.cmdInfo = cmdInfo;
    checkInfo.protocolType = ProtocolType::RDMA;


    crcInfo.configFileExist_ = true;
    crcInfo.crcNum = 1;
    crcInfo.crcArray[0] = 2;

    cmdInfo.cmdType = HcclCMDType::HCCL_CMD_BROADCAST;
    cmdInfo.count = 2048;
    cmdInfo.dataType = HCCL_DATA_TYPE_INT16;
    checkInfoRecv.crcInfoGlobal = crcInfo;
    checkInfoRecv.crcInfoOp = crcInfo;
    checkInfoRecv.cmdInfo = cmdInfo;
    checkInfoRecv.protocolType = ProtocolType::TCP;

    bool ret = consistent.CompareFrame(checkInfo, checkInfoRecv);
    EXPECT_EQ(ret, true);
}

TEST_F(RankConSistentTest, ut_crc)
{
    RankConsistentcyChecker consistentSrc;
    RankConsistentcyChecker consistentDst;
    char str[10000];
    for (u32 i = 0; i < 10000; i++) {

        str[i] = i%100;
    }

    u32 srcCrc1;
    u32 srcCrc2;
    u32 srcCrc3;
    std::string str1(str, 100);
    HcclResult ret = CalcCrc::HcclCalcCrc(str1.c_str(), str1.length(), srcCrc1);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    std::string str2(str, 1000);
    ret = CalcCrc::HcclCalcCrc(str2.c_str(), str2.length(), srcCrc2);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    std::string str3(str, 10000);
    ret = CalcCrc::HcclCalcCrc(str3.c_str(), str3.length(), srcCrc3);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = consistentSrc.AddCrc(srcCrc1);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = consistentSrc.AddCrc(srcCrc2);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = consistentSrc.AddCrc(srcCrc3);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    HCCL_INFO("srcCrc1[%d], srcCrc2[%d], srcCrc3[%d]", srcCrc1, srcCrc2, srcCrc3);

    u32 dstCrc1;
    u32 dstCrc2;
    u32 dstCrc3;

    ret = CalcCrc::HcclCalcCrc(str1.c_str(), str1.length(), dstCrc1);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = CalcCrc::HcclCalcCrc(str2.c_str(), str2.length(), dstCrc2);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = CalcCrc::HcclCalcCrc(str3.c_str(), str3.length(), dstCrc3);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = consistentDst.AddCrc(dstCrc1);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = consistentDst.AddCrc(dstCrc2);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = consistentDst.AddCrc(dstCrc3);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    HCCL_INFO("dstCrc1[%d], dstCrc2[%d], dstCrc3[%d]", dstCrc1, dstCrc2, dstCrc3);

    u32 srcCrcValue[3];
    u32 srcErrorCrcValue[3] = {100, 200, 300};

    ret = consistentSrc.GetCrc(3, srcCrcValue);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    HCCL_INFO("Get src crc value: value1[%d], value2[%d], value3[%d]", srcCrcValue[0], srcCrcValue[1], srcCrcValue[2]);

    ret = consistentSrc.AddCrc(100);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = consistentSrc.AddCrc(200);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = consistentSrc.AddCrc(300);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = consistentSrc.ClearCrcInfo();
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(RankConSistentTest, ut_GetCrc_NumMismatch_Expect_HCCL_E_INTERNAL)
{
    RankConsistentcyChecker consistent;
    u32 crcValue;
    HcclResult ret = CalcCrc::HcclCalcCrc("test", 4, crcValue);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    consistent.AddCrc(crcValue);

    u32 crcOut = 0;
    ret = consistent.GetCrc(2, &crcOut);
    EXPECT_EQ(ret, HCCL_E_INTERNAL);

    consistent.ClearCrcInfo();
}

TEST_F(RankConSistentTest, ut_GetCrc_NullCrcAddr_Expect_HCCL_E_PTR)
{
    RankConsistentcyChecker consistent;
    u32 crcValue;
    HcclResult ret = CalcCrc::HcclCalcCrc("test", 4, crcValue);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    consistent.AddCrc(crcValue);

    ret = consistent.GetCrc(1, nullptr);
    EXPECT_EQ(ret, HCCL_E_PTR);

    consistent.ClearCrcInfo();
}

TEST_F(RankConSistentTest, ut_RecordOpPara_ValidParams_Expect_HCCL_SUCCESS)
{
    RankConsistentcyChecker consistent;
    HcclResult ret = consistent.RecordOpPara(HcclCMDType::HCCL_CMD_ALLREDUCE, "testTag", 1024,
        HCCL_DATA_TYPE_INT8, HcclReduceOp::HCCL_REDUCE_SUM, 0, 4096, 4096, HCCL_WORLD_GROUP);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(RankConSistentTest, ut_RecordOpPara_WithNullGroup_Expect_HCCL_SUCCESS)
{
    RankConsistentcyChecker consistent;
    HcclResult ret = consistent.RecordOpPara(HcclCMDType::HCCL_CMD_ALLREDUCE, "testTag", 1024,
        HCCL_DATA_TYPE_INT8, HcclReduceOp::HCCL_REDUCE_SUM, 0, 4096, 4096, nullptr);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(RankConSistentTest, ut_CompareFrame_ProtocolTypeDiff_Expect_True)
{
    RankConsistentcyChecker consistent;
    HcclCheckInfo checkInfo = {};
    HcclCheckInfo checkInfoRecv = {};

    HcclCRCInfo crcInfo = {};
    crcInfo.configFileExist_ = false;
    checkInfo.crcInfoGlobal = crcInfo;
    checkInfo.crcInfoOp = crcInfo;
    checkInfoRecv.crcInfoGlobal = crcInfo;
    checkInfoRecv.crcInfoOp = crcInfo;

    checkInfo.protocolType = ProtocolType::RDMA;
    checkInfoRecv.protocolType = ProtocolType::TCP;

    bool ret = consistent.CompareFrame(checkInfo, checkInfoRecv);
    EXPECT_EQ(ret, true);
}

TEST_F(RankConSistentTest, ut_CompareFrame_SameProtocolType_Expect_False)
{
    RankConsistentcyChecker consistent;
    HcclCheckInfo checkInfo = {};
    HcclCheckInfo checkInfoRecv = {};

    HcclCRCInfo crcInfo = {};
    crcInfo.configFileExist_ = false;
    checkInfo.crcInfoGlobal = crcInfo;
    checkInfo.crcInfoOp = crcInfo;
    checkInfoRecv.crcInfoGlobal = crcInfo;
    checkInfoRecv.crcInfoOp = crcInfo;

    checkInfo.protocolType = ProtocolType::RDMA;
    checkInfoRecv.protocolType = ProtocolType::RDMA;

    bool ret = consistent.CompareFrame(checkInfo, checkInfoRecv);
    EXPECT_EQ(ret, false);
}

TEST_F(RankConSistentTest, ut_DelOpPara_ExistingTag_Expect_Success)
{
    RankConsistentcyChecker consistent;
    HcclResult ret = consistent.RecordOpPara(HcclCMDType::HCCL_CMD_ALLREDUCE, "delTestTag", 1024,
        HCCL_DATA_TYPE_INT8, HcclReduceOp::HCCL_REDUCE_SUM, 0, 4096, 4096, HCCL_WORLD_GROUP);
    EXPECT_EQ(ret, HCCL_SUCCESS);

    ret = consistent.DelOpPara("delTestTag");
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(RankConSistentTest, ut_DelOpPara_NonExistingTag_Expect_Error)
{
    RankConsistentcyChecker consistent;
    HcclResult ret = consistent.DelOpPara("nonexistent_tag");
    EXPECT_EQ(ret, HCCL_E_INTERNAL);
}

TEST_F(RankConSistentTest, ut_GetRankConsistentDataLength_Expect_SizeOfCheckInfo)
{
    u64 len = RankConsistentcyChecker::GetRankConsistentDataLength();
    EXPECT_EQ(len, sizeof(HcclCheckInfo));
}

TEST_F(RankConSistentTest, ut_RecordProtocolType_SetsProtocol)
{
    RankConsistentcyChecker consistent;
    consistent.RecordProtocolType(ProtocolType::RDMA);
    EXPECT_EQ(consistent.protocolType_, ProtocolType::RDMA);
}

TEST_F(RankConSistentTest, ut_ClearCheckInfo_ResetsState)
{
    RankConsistentcyChecker consistent;
    consistent.RecordProtocolType(ProtocolType::RDMA);
    u32 crcValue;
    CalcCrc::HcclCalcCrc("test", 4, crcValue);
    consistent.AddCrc(crcValue);
    consistent.RecordOpPara(HcclCMDType::HCCL_CMD_ALLREDUCE, "clearTestTag", 1024,
        HCCL_DATA_TYPE_INT8, HcclReduceOp::HCCL_REDUCE_SUM, 0, 4096, 4096, HCCL_WORLD_GROUP);

    consistent.ClearCheckInfo();

    EXPECT_EQ(consistent.protocolType_, ProtocolType::RESERVED);
    EXPECT_FALSE(consistent.configFileExist_);
    EXPECT_FALSE(consistent.cannVerInfoRecordFlag_);
    EXPECT_TRUE(consistent.crcTable_.empty());
    EXPECT_TRUE(consistent.cmdInfoMap_.empty());
}

TEST_F(RankConSistentTest, ut_RecordVerInfo_ValidVersion_Expect_Success)
{
    RankConsistentcyChecker consistent;
    HcclResult ret = consistent.RecordVerInfo("9.2.0");
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_TRUE(consistent.cannVerInfoRecordFlag_);
}

TEST_F(RankConSistentTest, ut_RecordVerInfo_EmptyVersion_Expect_Success)
{
    RankConsistentcyChecker consistent;
    HcclResult ret = consistent.RecordVerInfo("");
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(RankConSistentTest, ut_RecordVerInfo_TooLongVersion_Expect_Success)
{
    RankConsistentcyChecker consistent;
    std::string longVersion(MAX_CANN_VERSION_LEN + 10, 'a');
    HcclResult ret = consistent.RecordVerInfo(longVersion);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(RankConSistentTest, ut_RecordVerInfo_RecordTwice_OnlyFirstRecorded)
{
    RankConsistentcyChecker consistent;
    HcclResult ret = consistent.RecordVerInfo("9.2.0");
    EXPECT_EQ(ret, HCCL_SUCCESS);
    ret = consistent.RecordVerInfo("9.3.0");
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_STREQ(consistent.cannVersion_, "9.2.0");
}

TEST_F(RankConSistentTest, ut_RecordOpPara_SendOverload_Expect_Success)
{
    RankConsistentcyChecker consistent;
    HcclResult ret = consistent.RecordOpPara(HcclCMDType::HCCL_CMD_SEND, "sendTag", 1024,
        HCCL_DATA_TYPE_INT8, 1, 0, 2, 4096, 4096, HCCL_WORLD_GROUP);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(RankConSistentTest, ut_RecordOpPara_BatchSendRecvOverload_Expect_Success)
{
    RankConsistentcyChecker consistent;
    HcclResult ret = consistent.RecordOpPara(HcclCMDType::HCCL_CMD_BATCHSENDRECV, "bsrTag",
        4096, 4096, HCCL_WORLD_GROUP);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(RankConSistentTest, ut_RecordOpPara_ReduceScatterVOverload_Expect_Success)
{
    RankConsistentcyChecker consistent;
    u64 counts[4] = {256, 256, 256, 256};
    u64 displs[4] = {0, 256, 512, 768};
    HcclResult ret = consistent.RecordOpPara(HcclCMDType::HCCL_CMD_REDUCE_SCATTER, "rsvTag",
        counts, displs, 4, HCCL_DATA_TYPE_FP32, HCCL_REDUCE_SUM, 4096, 4096, HCCL_WORLD_GROUP);
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(RankConSistentTest, ut_GetCheckFrame_ValidTag_Expect_Success)
{
    RankConsistentcyChecker consistent;
    consistent.RecordOpPara(HcclCMDType::HCCL_CMD_ALLREDUCE, "getFrameTag", 1024,
        HCCL_DATA_TYPE_INT8, HcclReduceOp::HCCL_REDUCE_SUM, 0, 4096, 4096, HCCL_WORLD_GROUP);
    u8 buf[sizeof(HcclCheckInfo)] = {0};
    HcclResult ret = consistent.GetCheckFrame(buf, sizeof(buf), "getFrameTag");
    EXPECT_EQ(ret, HCCL_SUCCESS);
}

TEST_F(RankConSistentTest, Ut_CalcStringCrc_ValidString_Expect_Success)
{
    RankConsistentcyChecker consistent;
    u32 crc = 0;
    HcclResult ret = consistent.CalcStringCrc("test_string", crc);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_NE(crc, 0u);
}

TEST_F(RankConSistentTest, Ut_CompareSection_SameData_Expect_True)
{
    RankConsistentcyChecker consistent;
    const char data1[] = "hello";
    const char data2[] = "hello";
    bool ret = consistent.CompareSection(data1, data2, 5);
    EXPECT_TRUE(ret);
}

TEST_F(RankConSistentTest, Ut_CompareSection_DifferentData_Expect_False)
{
    RankConsistentcyChecker consistent;
    const char data1[] = "hello";
    const char data2[] = "world";
    bool ret = consistent.CompareSection(data1, data2, 5);
    EXPECT_FALSE(ret);
}