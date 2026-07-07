/**
 * Copyright (c) 2026 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <vector>

#include "gtest/gtest.h"
#include <mockcpp/mockcpp.hpp>

#include "eid_info_mgr.h"
#include "hccl_common.h"

using namespace hcomm;

namespace {
constexpr uint32_t EID_INFO_MGR_TEST_DEV_PHY_ID = MAX_MODULE_DEVICE_NUM - 1;
uint32_t g_getDevEidInfoNumCallCount = 0;

// 模拟第一次查询 EID 数量为空、后续查询恢复为 1
// 参数 info 表示 RA 查询信息，当前用例不依赖
// 参数 num 表示输出的 EID 数量
// 返回 0 表示接口成功，-1 表示入参非法
int StubRaGetDevEidInfoNumEmptyThenValid(struct RaInfo info, unsigned int *num)
{
    (void)info;
    if (num == nullptr) {
        return -1;
    }
    ++g_getDevEidInfoNumCallCount;
    *num = (g_getDevEidInfoNumCallCount == 1) ? 0U : 1U;
    return 0;
}

// 模拟按数量返回 EID 列表，空数量时不写入列表
// 参数 info 表示 RA 查询信息，当前用例不依赖
// 参数 infoList 表示输出的 EID 信息数组
// 参数 num 表示输入输出的 EID 数量
// 返回 0 表示接口成功，-1 表示入参非法
int StubRaGetDevEidInfoListEmptyThenValid(struct RaInfo info, struct HccpDevEidInfo infoList[], unsigned int *num)
{
    (void)info;
    if (num == nullptr) {
        return -1;
    }
    if (*num == 0U) {
        return 0;
    }
    if (infoList == nullptr) {
        return -1;
    }

    infoList[0].eid.in4.addr = 167772383;
    infoList[0].dieId = 1;
    infoList[0].chipId = 0;
    infoList[0].funcId = 2;
    return 0;
}

// 重置单例缓存，避免本用例影响同进程内其他用例
// 参数 mgr 表示待重置的 EID 信息管理器实例
// 无返回值
void ResetEidInfoMgr(EidInfoMgr &mgr)
{
    mgr.initflag_ = false;
    mgr.eidInfos_.clear();
    mgr.eidInfoMap_.clear();
}
} // namespace

TEST(UtEidInfoMgr, GetEidInfos_FirstEmptyResult_Expect_RetryNextCall)
{
    g_getDevEidInfoNumCallCount = 0;
    MOCKER(RaGetDevEidInfoNum).stubs().will(invoke(StubRaGetDevEidInfoNumEmptyThenValid));
    MOCKER(RaGetDevEidInfoList).stubs().will(invoke(StubRaGetDevEidInfoListEmptyThenValid));

    EidInfoMgr &mgr = EidInfoMgr::GetInstance(EID_INFO_MGR_TEST_DEV_PHY_ID);
    ResetEidInfoMgr(mgr);

    std::vector<DevEidInfo> eidInfos;
    EXPECT_EQ(mgr.GetEidInfos(eidInfos), HCCL_E_NOT_FOUND);
    EXPECT_FALSE(mgr.initflag_);
    EXPECT_TRUE(eidInfos.empty());

    EXPECT_EQ(mgr.GetEidInfos(eidInfos), HCCL_SUCCESS);
    EXPECT_TRUE(mgr.initflag_);
    ASSERT_EQ(eidInfos.size(), 1U);
    EXPECT_EQ(g_getDevEidInfoNumCallCount, 2U);

    ResetEidInfoMgr(mgr);
    GlobalMockObject::verify();
}
