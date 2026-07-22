/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#include <gtest/gtest.h>
#include <mockcpp/mockcpp.hpp>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <cstddef>
#include <thread>
#include <vector>
#include <algorithm>
#include <mutex>

#define private public
#define protected public
#include "hcomm_team_mgr.h"
#include "hcomm_team_c_adpt.h"
#undef protected
#undef private

#include "hcomm_team.h"
#include "hccl/hccl_types.h"
#include "adapter_rts_common.h"

using namespace hcomm;

static inline HcclResult ToHcclResult(HcommResult r) { return static_cast<HcclResult>(r); }

#define WRAP(fn) ToHcclResult(fn)

static uint32_t g_hrtMallocFailAfter = UINT32_MAX;
static uint32_t g_hrtMallocCallCount = 0;
static uint32_t g_hrtMemSyncCopyFailAfter = UINT32_MAX;
static uint32_t g_hrtMemSyncCopyCallCount = 0;
static uint32_t g_hrtFreeCallCount = 0;

static void ResetStubCounters()
{
    g_hrtMallocFailAfter = UINT32_MAX;
    g_hrtMallocCallCount = 0;
    g_hrtMemSyncCopyFailAfter = UINT32_MAX;
    g_hrtMemSyncCopyCallCount = 0;
    g_hrtFreeCallCount = 0;
}

static HcclResult StubHrtMalloc(void **devPtr, u64 size, bool level2Address)
{
    (void)level2Address;
    g_hrtMallocCallCount++;
    if (g_hrtMallocCallCount > g_hrtMallocFailAfter) {
        return HCCL_E_INTERNAL;
    }
    *devPtr = malloc(static_cast<size_t>(size));
    return (*devPtr != nullptr) ? HCCL_SUCCESS : HCCL_E_PTR;
}

static HcclResult StubHrtFree(void *devPtr)
{
    g_hrtFreeCallCount++;
    free(devPtr);
    return HCCL_SUCCESS;
}

static HcclResult StubHrtMemSyncCopy(void *dst, uint64_t destMax, const void *src,
    uint64_t count, HcclRtMemcpyKind kind)
{
    (void)destMax;
    (void)kind;
    g_hrtMemSyncCopyCallCount++;
    if (g_hrtMemSyncCopyCallCount > g_hrtMemSyncCopyFailAfter) {
        return HCCL_E_INTERNAL;
    }
    if (dst == nullptr || src == nullptr) {
        return HCCL_E_PTR;
    }
    memcpy(dst, src, static_cast<size_t>(count));
    return HCCL_SUCCESS;
}

class TestHcommTeam : public testing::Test {
public:
    void SetUp() override
    {
        ResetStubCounters();
        MOCKER(hrtMalloc).stubs().will(invoke(StubHrtMalloc));
        MOCKER(hrtFree).stubs().will(invoke(StubHrtFree));
        MOCKER(hrtMemSyncCopy).stubs().will(invoke(StubHrtMemSyncCopy));
    }

    void TearDown() override
    {
        CleanupSingleton();
        GlobalMockObject::verify();
    }

    void CleanupSingleton()
    {
        auto &mgr = HcommTeamMgr::GetInstance();
        std::lock_guard<std::mutex> lock(mgr.mutex_);
        for (auto &pair : mgr.teams_) {
            if (pair.second != nullptr) {
                mgr.FreeTeamResources(pair.second.get());
            }
        }
        mgr.teams_.clear();
        for (auto &pair : mgr.windows_) {
            if (pair.second != nullptr) {
                mgr.FreeWindowResources(pair.second.get());
            }
        }
        mgr.windows_.clear();
        mgr.windowToTeamMap_.clear();
    }

    HcclResult CreateWorldTeam(uint32_t memberNum, uint32_t selfMemberId,
        HcommTeamHandle &team, uint64_t &wsSize)
    {
        return CreateWorldTeam(memberNum, selfMemberId, 1, team, wsSize);
    }

    HcclResult CreateWorldTeam(uint32_t memberNum, uint32_t selfMemberId,
        uint32_t netLayer, HcommTeamHandle &team, uint64_t &wsSize)
    {
        std::vector<uint32_t> ids(memberNum);
        for (uint32_t i = 0; i < memberNum; i++) {
            ids[i] = i;
        }
        HcommTeamCreateDesc desc{};
        desc.memberNum = memberNum;
        desc.selfMemberId = selfMemberId;
        desc.worldMemberIds = ids.data();
        desc.netLayer = netLayer;
        desc.requirement = {1, 1, 1, {}};
        return ToHcclResult(HcommTeamCreate(nullptr, &desc, &team, &wsSize));
    }

    void BindValidChannels(HcommTeamHandle team, uint32_t memberNum)
    {
        std::vector<uint64_t> chNums(memberNum, 1);
        std::vector<std::vector<uint64_t>> channels(memberNum, std::vector<uint64_t>{0x100});
        std::vector<uint64_t *> chPtrs;
        for (auto &ch : channels) {
            chPtrs.push_back(ch.data());
        }
        HcommTeamBindChannelsDesc desc{};
        desc.memberNum = memberNum;
        desc.channelNumPerMember = chNums.data();
        desc.channelsByMemberId = chPtrs.data();
        HcommTeamBindChannels(team, &desc);
    }

    void BindValidWorkSpace(HcommTeamHandle team, uint32_t memberNum)
    {
        std::vector<CommMem> mems(memberNum);
        for (uint32_t i = 0; i < memberNum; i++) {
            mems[i].addr = malloc(1024);
            mems[i].size = 1024;
            mems[i].type = COMM_MEM_TYPE_DEVICE;
        }
        HcommTeamBindWorkSpaceDesc desc{};
        desc.remoteMems = mems.data();
        desc.remoteMemNum = memberNum;
        HcommTeamBindWorkSpace(team, &desc);
        for (uint32_t i = 0; i < memberNum; i++) {
            free(mems[i].addr);
        }
    }

    void BindValidWindow(HcommTeamHandle team, HcommWindowHandle handle, uint32_t memberNum)
    {
        std::vector<CommMem> mems(memberNum);
        for (uint32_t i = 0; i < memberNum; i++) {
            mems[i].addr = malloc(1024);
            mems[i].size = 1024;
            mems[i].type = COMM_MEM_TYPE_DEVICE;
        }
        HcommTeamBindWindowDesc desc{};
        desc.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
        desc.mems = mems.data();
        desc.memberNum = memberNum;
        HcommTeamBindWindow(team, handle, &desc);
        for (uint32_t i = 0; i < memberNum; i++) {
            free(mems[i].addr);
        }
    }
};

// ==================== ut_team_001 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_8MembersValid_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    HcommResult ret = CreateWorldTeam(8, 3, team, wsSize);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_NE(team, nullptr);
    EXPECT_EQ(wsSize, static_cast<uint64_t>((1 + 1 + 1) * sizeof(uint64_t) * 8));
}

// ==================== ut_team_002 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_MemberNum1_Expect_ReturnSuccess)
{
    std::vector<uint32_t> ids = {0};
    HcommTeamCreateDesc desc{};
    desc.memberNum = 1;
    desc.selfMemberId = 0;
    desc.worldMemberIds = ids.data();
    desc.netLayer = 0;
    desc.requirement = {1, 0, 0, {}};
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamCreate(nullptr, &desc, &team, &wsSize)), HCCL_SUCCESS);
    EXPECT_EQ(wsSize, static_cast<uint64_t>(1 * sizeof(uint64_t) * 1));
}

// ==================== ut_team_003 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_DescNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamCreate(nullptr, nullptr, &team, &wsSize)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_TeamOutNull_Expect_ReturnPtrError)
{
    HcommTeamCreateDesc desc{};
    desc.memberNum = 2;
    desc.selfMemberId = 0;
    uint64_t wsSize = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamCreate(nullptr, &desc, nullptr, &wsSize)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_WorkSpaceSizeOutNull_Expect_ReturnPtrError)
{
    HcommTeamCreateDesc desc{};
    desc.memberNum = 2;
    desc.selfMemberId = 0;
    HcommTeamHandle team = nullptr;
    EXPECT_EQ(ToHcclResult(HcommTeamCreate(nullptr, &desc, &team, nullptr)), HCCL_E_PTR);
}

// ==================== ut_team_004 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_MemberNumZero_Expect_ReturnParaError)
{
    HcommTeamCreateDesc desc{};
    desc.memberNum = 0;
    desc.selfMemberId = 0;
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamCreate(nullptr, &desc, &team, &wsSize)), HCCL_E_PARA);
}

// ==================== ut_team_005 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_SelfMemberIdExceeds_Expect_ReturnParaError)
{
    std::vector<uint32_t> ids = {0, 1, 2, 3};
    HcommTeamCreateDesc desc{};
    desc.memberNum = 4;
    desc.selfMemberId = 4;
    desc.worldMemberIds = ids.data();
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamCreate(nullptr, &desc, &team, &wsSize)), HCCL_E_PARA);
}

// ==================== ut_team_006 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_WorldMemberIdsNull_Expect_ReturnParaError)
{
    HcommTeamCreateDesc desc{};
    desc.memberNum = 4;
    desc.selfMemberId = 0;
    desc.worldMemberIds = nullptr;
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamCreate(nullptr, &desc, &team, &wsSize)), HCCL_E_PARA);
}

// ==================== ut_team_007 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_SubTeamValid_Expect_ReturnSuccess)
{
    HcommTeamHandle worldTeam = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(8, 3, worldTeam, wsSize), HCCL_SUCCESS);

    std::vector<uint32_t> subIds = {2, 5, 7};
    HcommTeamCreateDesc desc{};
    desc.memberNum = 3;
    desc.selfMemberId = 1;
    desc.worldMemberIds = subIds.data();
    desc.netLayer = 0;
    desc.requirement = {1, 1, 1, {}};
    HcommTeamHandle subTeam = nullptr;
    uint64_t subWsSize = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamCreate(worldTeam, &desc, &subTeam, &subWsSize)), HCCL_SUCCESS);
    EXPECT_NE(subTeam, nullptr);
}

// ==================== ut_team_008 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_SubTeamInvalidWorldTeam_Expect_ReturnParaError)
{
    HcommTeamHandle fakeWorld = reinterpret_cast<HcommTeamHandle>(0xDEADBEEF);
    std::vector<uint32_t> ids = {0, 1, 2};
    HcommTeamCreateDesc desc{};
    desc.memberNum = 3;
    desc.selfMemberId = 0;
    desc.worldMemberIds = ids.data();
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamCreate(fakeWorld, &desc, &team, &wsSize)), HCCL_E_PARA);
}

// ==================== ut_team_009 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_SubTeamMemberNumExceeds_Expect_ReturnParaError)
{
    HcommTeamHandle worldTeam = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, worldTeam, wsSize), HCCL_SUCCESS);

    std::vector<uint32_t> ids(8, 0);
    HcommTeamCreateDesc desc{};
    desc.memberNum = 8;
    desc.selfMemberId = 0;
    desc.worldMemberIds = ids.data();
    HcommTeamHandle team = nullptr;
    uint64_t wsSize2 = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamCreate(worldTeam, &desc, &team, &wsSize2)), HCCL_E_PARA);
}

// ==================== ut_team_010 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_SubTeamWorldMemberIdsOutOfBounds_Expect_ReturnParaError)
{
    HcommTeamHandle worldTeam = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, worldTeam, wsSize), HCCL_SUCCESS);

    std::vector<uint32_t> ids = {1, 3, 5};
    HcommTeamCreateDesc desc{};
    desc.memberNum = 3;
    desc.selfMemberId = 0;
    desc.worldMemberIds = ids.data();
    HcommTeamHandle team = nullptr;
    uint64_t wsSize2 = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamCreate(worldTeam, &desc, &team, &wsSize2)), HCCL_E_PARA);
}

// ==================== ut_team_011 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamDestroy_When_Valid_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);
    EXPECT_EQ(ToHcclResult(HcommTeamDestroy(team)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    EXPECT_EQ(mgr.teams_.find(team), mgr.teams_.end());
}

// ==================== ut_team_012 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamDestroy_When_Null_Expect_ReturnPtrError)
{
    EXPECT_EQ(ToHcclResult(HcommTeamDestroy(nullptr)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamDestroy_When_InvalidHandle_Expect_ReturnParaError)
{
    HcommTeamHandle fake = reinterpret_cast<HcommTeamHandle>(0xDEADBEEF);
    EXPECT_EQ(ToHcclResult(HcommTeamDestroy(fake)), HCCL_E_PARA);
}

// ==================== ut_team_013 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamWindowRegister_When_Valid_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    EXPECT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);
    EXPECT_NE(handle, nullptr);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    EXPECT_NE(mgr.windows_.find(handle), mgr.windows_.end());
    EXPECT_NE(mgr.windowToTeamMap_.find(handle), mgr.windowToTeamMap_.end());
}

// ==================== ut_team_014 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamWindowRegister_When_TeamNull_Expect_ReturnPtrError)
{
    HcommWindowHandle handle = nullptr;
    EXPECT_EQ(ToHcclResult(HcommTeamWindowRegister(nullptr, &handle)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamWindowRegister_When_HandleOutNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    EXPECT_EQ(ToHcclResult(HcommTeamWindowRegister(team, nullptr)), HCCL_E_PTR);
}

// ==================== ut_team_015 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_Valid_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);

    std::vector<CommMem> mems(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems[i].addr = malloc(1024);
        mems[i].size = 1024;
        mems[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWindowDesc desc{};
    desc.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    desc.mems = mems.data();
    desc.memberNum = 4;
    EXPECT_EQ(ToHcclResult(HcommTeamBindWindow(team, handle, &desc)), HCCL_SUCCESS);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems[i].addr);
    }
}

// ==================== ut_team_016 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_TeamNull_Expect_ReturnPtrError)
{
    HcommWindowHandle handle = reinterpret_cast<HcommWindowHandle>(0x2000);
    HcommTeamBindWindowDesc desc{};
    EXPECT_EQ(ToHcclResult(HcommTeamBindWindow(nullptr, handle, &desc)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_HandleNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    HcommTeamBindWindowDesc desc{};
    EXPECT_EQ(ToHcclResult(HcommTeamBindWindow(team, nullptr, &desc)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_DescNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    HcommWindowHandle handle = reinterpret_cast<HcommWindowHandle>(0x2000);
    EXPECT_EQ(ToHcclResult(HcommTeamBindWindow(team, handle, nullptr)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_MemsNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    HcommWindowHandle handle = reinterpret_cast<HcommWindowHandle>(0x2000);
    HcommTeamBindWindowDesc desc{};
    desc.mems = nullptr;
    EXPECT_EQ(ToHcclResult(HcommTeamBindWindow(team, handle, &desc)), HCCL_E_PTR);
}

// ==================== ut_team_017 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_MemberNumMismatch_Expect_ReturnParaError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);

    std::vector<CommMem> mems(8);
    HcommTeamBindWindowDesc desc{};
    desc.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    desc.mems = mems.data();
    desc.memberNum = 8;
    EXPECT_EQ(ToHcclResult(HcommTeamBindWindow(team, handle, &desc)), HCCL_E_PARA);
}

// ==================== ut_team_018 ====================
// 新语义：window.mems 支持 multi-team 累加合并，同 team 重复 bind 同 window 不再报错（按非空槽幂等合并）
TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_DuplicateBind_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);

    std::vector<CommMem> mems(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems[i].addr = malloc(1024);
        mems[i].size = 1024;
        mems[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWindowDesc desc{};
    desc.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    desc.mems = mems.data();
    desc.memberNum = 4;
    ASSERT_EQ(ToHcclResult(HcommTeamBindWindow(team, handle, &desc)), HCCL_SUCCESS);
    // 重复 bind：按非空槽累加合并，幂等，应成功
    EXPECT_EQ(ToHcclResult(HcommTeamBindWindow(team, handle, &desc)), HCCL_SUCCESS);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems[i].addr);
    }
}

// ==================== ut_team_019 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamWindowDestroy_When_Valid_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);
    EXPECT_EQ(ToHcclResult(HcommTeamWindowDestroy(handle)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    EXPECT_EQ(mgr.windows_.find(handle), mgr.windows_.end());
    EXPECT_EQ(mgr.windowToTeamMap_.find(handle), mgr.windowToTeamMap_.end());
}

// ==================== ut_team_020 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamWindowDestroy_When_Null_Expect_ReturnPtrError)
{
    EXPECT_EQ(ToHcclResult(HcommTeamWindowDestroy(nullptr)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamWindowDestroy_When_InvalidHandle_Expect_ReturnParaError)
{
    HcommWindowHandle fake = reinterpret_cast<HcommWindowHandle>(0xDEADBEEF);
    EXPECT_EQ(ToHcclResult(HcommTeamWindowDestroy(fake)), HCCL_E_PARA);
}

// ==================== ut_team_021 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindChannels_When_FirstBindValid_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    std::vector<uint64_t> chNums = {2, 2, 2, 2};
    std::vector<std::vector<uint64_t>> channels = {
        {0x100, 0x200}, {0x300, 0x400}, {0x500, 0x600}, {0x700, 0x800}
    };
    std::vector<uint64_t *> chPtrs;
    for (auto &ch : channels) {
        chPtrs.push_back(ch.data());
    }
    HcommTeamBindChannelsDesc desc{};
    desc.memberNum = 4;
    desc.channelNumPerMember = chNums.data();
    desc.channelsByMemberId = chPtrs.data();
    EXPECT_EQ(ToHcclResult(HcommTeamBindChannels(team, &desc)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    auto *entry = mgr.FindTeamByHandle(team);
    ASSERT_NE(entry, nullptr);
    EXPECT_EQ(entry->channelsList.size(), 4u);
    EXPECT_EQ(entry->channelsList[0].size(), 2u);
    EXPECT_NE(entry->devChannelRows.size(), 0u);
    EXPECT_NE(entry->devChannels, nullptr);
    EXPECT_NE(entry->devChannelNums, nullptr);
}

// ==================== ut_team_022 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindChannels_When_SecondAppend_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    std::vector<uint64_t> chNums1 = {1, 1, 1, 1};
    std::vector<std::vector<uint64_t>> channels1 = {{0x100}, {0x200}, {0x300}, {0x400}};
    std::vector<uint64_t *> chPtrs1;
    for (auto &ch : channels1) {
        chPtrs1.push_back(ch.data());
    }
    HcommTeamBindChannelsDesc desc1{};
    desc1.memberNum = 4;
    desc1.channelNumPerMember = chNums1.data();
    desc1.channelsByMemberId = chPtrs1.data();
    ASSERT_EQ(ToHcclResult(HcommTeamBindChannels(team, &desc1)), HCCL_SUCCESS);

    std::vector<uint64_t> chNums2 = {1, 1, 1, 1};
    std::vector<std::vector<uint64_t>> channels2 = {{0x500}, {0x600}, {0x700}, {0x800}};
    std::vector<uint64_t *> chPtrs2;
    for (auto &ch : channels2) {
        chPtrs2.push_back(ch.data());
    }
    HcommTeamBindChannelsDesc desc2{};
    desc2.memberNum = 4;
    desc2.channelNumPerMember = chNums2.data();
    desc2.channelsByMemberId = chPtrs2.data();
    EXPECT_EQ(ToHcclResult(HcommTeamBindChannels(team, &desc2)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    auto *entry = mgr.FindTeamByHandle(team);
    ASSERT_NE(entry, nullptr);
    EXPECT_EQ(entry->channelsList[0].size(), 2u);
    EXPECT_EQ(entry->channelsList[0][0], 0x100u);
    EXPECT_EQ(entry->channelsList[0][1], 0x500u);
}

// ==================== ut_team_023 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindChannels_When_TeamNull_Expect_ReturnPtrError)
{
    HcommTeamBindChannelsDesc desc{};
    EXPECT_EQ(ToHcclResult(HcommTeamBindChannels(nullptr, &desc)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindChannels_When_DescNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    EXPECT_EQ(ToHcclResult(HcommTeamBindChannels(team, nullptr)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindChannels_When_ChannelNumPerMemberNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    HcommTeamBindChannelsDesc desc{};
    EXPECT_EQ(ToHcclResult(HcommTeamBindChannels(team, &desc)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindChannels_When_ChannelsByMemberIdNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    HcommTeamBindChannelsDesc desc{};
    std::vector<uint64_t> chNums = {1, 1};
    desc.channelNumPerMember = chNums.data();
    EXPECT_EQ(ToHcclResult(HcommTeamBindChannels(team, &desc)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindChannels_When_MemberNumMismatch_Expect_ReturnParaError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommTeamBindChannelsDesc desc{};
    desc.memberNum = 8;
    std::vector<uint64_t> chNums(8, 1);
    std::vector<std::vector<uint64_t>> channels(8, std::vector<uint64_t>{0x100});
    std::vector<uint64_t *> chPtrs;
    for (auto &ch : channels) {
        chPtrs.push_back(ch.data());
    }
    desc.channelNumPerMember = chNums.data();
    desc.channelsByMemberId = chPtrs.data();
    EXPECT_EQ(ToHcclResult(HcommTeamBindChannels(team, &desc)), HCCL_E_PARA);
}

// ==================== ut_team_024 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindChannels_When_ChNumZero_Expect_ReturnParaError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    std::vector<uint64_t> chNums = {2, 0, 2, 2};
    std::vector<uint64_t> ch0 = {0x100, 0x200};
    std::vector<uint64_t> ch2 = {0x500, 0x600};
    std::vector<uint64_t> ch3 = {0x700, 0x800};
    std::vector<uint64_t *> chPtrs = {ch0.data(), nullptr, ch2.data(), ch3.data()};
    HcommTeamBindChannelsDesc desc{};
    desc.memberNum = 4;
    desc.channelNumPerMember = chNums.data();
    desc.channelsByMemberId = chPtrs.data();
    EXPECT_EQ(ToHcclResult(HcommTeamBindChannels(team, &desc)), HCCL_E_PARA);
}

// ==================== ut_team_025 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindWorkSpace_When_Valid_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    std::vector<CommMem> mems(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems[i].addr = malloc(1024);
        mems[i].size = 1024;
        mems[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWorkSpaceDesc desc{};
    desc.remoteMems = mems.data();
    desc.remoteMemNum = 4;
    EXPECT_EQ(ToHcclResult(HcommTeamBindWorkSpace(team, &desc)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    auto *entry = mgr.FindTeamByHandle(team);
    ASSERT_NE(entry, nullptr);
    EXPECT_NE(entry->devRemoteMems, nullptr);
    EXPECT_NE(entry->hostRemoteMems, nullptr);
    EXPECT_EQ(entry->hostTeam.workspace.remoteMemNum, 4u);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems[i].addr);
    }
}

// ==================== ut_team_026 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindWorkSpace_When_ReplaceOld_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    std::vector<CommMem> mems1(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems1[i].addr = malloc(1024);
        mems1[i].size = 1024;
        mems1[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWorkSpaceDesc desc1{};
    desc1.remoteMems = mems1.data();
    desc1.remoteMemNum = 4;
    ASSERT_EQ(ToHcclResult(HcommTeamBindWorkSpace(team, &desc1)), HCCL_SUCCESS);

    std::vector<CommMem> mems2(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems2[i].addr = malloc(2048);
        mems2[i].size = 2048;
        mems2[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWorkSpaceDesc desc2{};
    desc2.remoteMems = mems2.data();
    desc2.remoteMemNum = 4;
    EXPECT_EQ(ToHcclResult(HcommTeamBindWorkSpace(team, &desc2)), HCCL_SUCCESS);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems1[i].addr);
        free(mems2[i].addr);
    }
}

// ==================== ut_team_027 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindWorkSpace_When_TeamNull_Expect_ReturnPtrError)
{
    HcommTeamBindWorkSpaceDesc desc{};
    EXPECT_EQ(ToHcclResult(HcommTeamBindWorkSpace(nullptr, &desc)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWorkSpace_When_DescNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    EXPECT_EQ(ToHcclResult(HcommTeamBindWorkSpace(team, nullptr)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWorkSpace_When_RemoteMemsNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    HcommTeamBindWorkSpaceDesc desc{};
    EXPECT_EQ(ToHcclResult(HcommTeamBindWorkSpace(team, &desc)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWorkSpace_When_RemoteMemNumMismatch_Expect_ReturnParaError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    std::vector<CommMem> mems(8);
    HcommTeamBindWorkSpaceDesc desc{};
    desc.remoteMems = mems.data();
    desc.remoteMemNum = 8;
    EXPECT_EQ(ToHcclResult(HcommTeamBindWorkSpace(team, &desc)), HCCL_E_PARA);
}

// ==================== ut_team_028 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamGetWorldTeamIds_When_Valid_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(8, 3, team, wsSize), HCCL_SUCCESS);

    uint32_t *ids = nullptr;
    uint32_t memberNum = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamGetWorldTeamIds(team, &ids, &memberNum)), HCCL_SUCCESS);
    EXPECT_EQ(memberNum, 8u);
    EXPECT_NE(ids, nullptr);
    for (uint32_t i = 0; i < memberNum; i++) {
        EXPECT_EQ(ids[i], i);
    }
}

// ==================== ut_team_029 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamGetWorldTeamIds_When_TeamNull_Expect_ReturnPtrError)
{
    uint32_t *ids = nullptr;
    uint32_t memberNum = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamGetWorldTeamIds(nullptr, &ids, &memberNum)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamGetWorldTeamIds_When_IdsOutNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    uint32_t memberNum = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamGetWorldTeamIds(team, nullptr, &memberNum)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamGetWorldTeamIds_When_MemberNumOutNull_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    uint32_t *ids = nullptr;
    EXPECT_EQ(ToHcclResult(HcommTeamGetWorldTeamIds(team, &ids, nullptr)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamGetWorldTeamIds_When_InvalidHandle_Expect_ReturnParaError)
{
    HcommTeamHandle fake = reinterpret_cast<HcommTeamHandle>(0xDEADBEEF);
    uint32_t *ids = nullptr;
    uint32_t memberNum = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamGetWorldTeamIds(fake, &ids, &memberNum)), HCCL_E_PARA);
}

// ==================== ut_team_030 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamGetNetLayer_When_Valid_Expect_ReturnSuccess)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, 1u, team, wsSize), HCCL_SUCCESS);

    uint32_t netLayer = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamGetNetLayer(team, &netLayer)), HCCL_SUCCESS);
    EXPECT_EQ(netLayer, 1u);
}

// ==================== ut_team_031 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamGetNetLayer_When_Null_Expect_ReturnPtrError)
{
    HcommTeamHandle team = reinterpret_cast<HcommTeamHandle>(0x1000);
    EXPECT_EQ(ToHcclResult(HcommTeamGetNetLayer(team, nullptr)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamGetNetLayer_When_TeamNull_Expect_ReturnPtrError)
{
    uint32_t netLayer = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamGetNetLayer(nullptr, &netLayer)), HCCL_E_PTR);
}

TEST_F(TestHcommTeam, Ut_HcommTeamGetNetLayer_When_InvalidHandle_Expect_ReturnParaError)
{
    HcommTeamHandle fake = reinterpret_cast<HcommTeamHandle>(0xDEADBEEF);
    uint32_t netLayer = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamGetNetLayer(fake, &netLayer)), HCCL_E_PARA);
}

// ==================== ut_team_032 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_HrtMallocFailAfterWorldTeamIds_Expect_NoLeak)
{
    g_hrtMallocCallCount = 0;
    g_hrtMallocFailAfter = 1;

    std::vector<uint32_t> ids = {0, 1, 2, 3};
    HcommTeamCreateDesc desc{};
    desc.memberNum = 4;
    desc.selfMemberId = 0;
    desc.worldMemberIds = ids.data();
    desc.netLayer = 1;
    desc.requirement = {1, 1, 1, {}};
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    HcommResult ret = HcommTeamCreate(nullptr, &desc, &team, &wsSize);
    EXPECT_NE(ret, HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    EXPECT_EQ(mgr.teams_.size(), 0u);
}

// ==================== ut_team_033 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindChannels_When_AppendFail_Expect_Rollback)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    std::vector<uint64_t> chNums1 = {1, 1, 1, 1};
    std::vector<std::vector<uint64_t>> channels1 = {{0x100}, {0x200}, {0x300}, {0x400}};
    std::vector<uint64_t *> chPtrs1;
    for (auto &ch : channels1) {
        chPtrs1.push_back(ch.data());
    }
    HcommTeamBindChannelsDesc desc1{};
    desc1.memberNum = 4;
    desc1.channelNumPerMember = chNums1.data();
    desc1.channelsByMemberId = chPtrs1.data();
    ASSERT_EQ(ToHcclResult(HcommTeamBindChannels(team, &desc1)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::vector<std::vector<uint64_t>> oldChannels;
    {
        std::lock_guard<std::mutex> lock(mgr.mutex_);
        auto *entry = mgr.FindTeamByHandle(team);
        ASSERT_NE(entry, nullptr);
        oldChannels = entry->channelsList;
    }

    g_hrtMallocCallCount = 0;
    g_hrtMallocFailAfter = 0;

    std::vector<uint64_t> chNums2 = {1, 1, 1, 1};
    std::vector<std::vector<uint64_t>> channels2 = {{0x500}, {0x600}, {0x700}, {0x800}};
    std::vector<uint64_t *> chPtrs2;
    for (auto &ch : channels2) {
        chPtrs2.push_back(ch.data());
    }
    HcommTeamBindChannelsDesc desc2{};
    desc2.memberNum = 4;
    desc2.channelNumPerMember = chNums2.data();
    desc2.channelsByMemberId = chPtrs2.data();
    HcommResult ret = HcommTeamBindChannels(team, &desc2);
    EXPECT_NE(ret, HCCL_SUCCESS);

    std::lock_guard<std::mutex> lock(mgr.mutex_);
    auto *entry = mgr.FindTeamByHandle(team);
    ASSERT_NE(entry, nullptr);
    EXPECT_EQ(entry->channelsList.size(), oldChannels.size());
    for (size_t i = 0; i < oldChannels.size(); i++) {
        EXPECT_EQ(entry->channelsList[i], oldChannels[i]);
    }
}

// ==================== ut_team_034 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamDestroy_When_BoundResources_Expect_AllFreed)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    BindValidChannels(team, 4);
    BindValidWorkSpace(team, 4);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);
    BindValidWindow(team, handle, 4);

    EXPECT_EQ(ToHcclResult(HcommTeamDestroy(team)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    EXPECT_EQ(mgr.teams_.find(team), mgr.teams_.end());
}

// ==================== ut_team_035 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamWindowDestroy_When_BeforeTeamDestroy_Expect_BothSucceed)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);

    EXPECT_EQ(ToHcclResult(HcommTeamWindowDestroy(handle)), HCCL_SUCCESS);
    EXPECT_EQ(ToHcclResult(HcommTeamDestroy(team)), HCCL_SUCCESS);
}

// ==================== ut_team_036 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamDestroy_When_WindowExists_Expect_WindowDestroySucceed)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);

    EXPECT_EQ(ToHcclResult(HcommTeamDestroy(team)), HCCL_SUCCESS);
    EXPECT_EQ(ToHcclResult(HcommTeamWindowDestroy(handle)), HCCL_SUCCESS);
}

// ==================== ut_team_037 ====================
TEST_F(TestHcommTeam, Ut_HcommTeam_When_MultipleTeamsWindowsMixed_Expect_AllSucceed)
{
    HcommTeamHandle team1 = nullptr, team2 = nullptr;
    uint64_t wsSize1 = 0, wsSize2 = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team1, wsSize1), HCCL_SUCCESS);
    ASSERT_EQ(CreateWorldTeam(8, 0, team2, wsSize2), HCCL_SUCCESS);

    HcommWindowHandle win1 = nullptr, win2 = nullptr, win3 = nullptr, win4 = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team1, &win1)), HCCL_SUCCESS);
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team1, &win2)), HCCL_SUCCESS);
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team2, &win3)), HCCL_SUCCESS);
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team2, &win4)), HCCL_SUCCESS);

    EXPECT_EQ(ToHcclResult(HcommTeamWindowDestroy(win1)), HCCL_SUCCESS);
    EXPECT_EQ(ToHcclResult(HcommTeamDestroy(team1)), HCCL_SUCCESS);
    EXPECT_EQ(ToHcclResult(HcommTeamWindowDestroy(win3)), HCCL_SUCCESS);
    EXPECT_EQ(ToHcclResult(HcommTeamDestroy(team2)), HCCL_SUCCESS);
}

// ==================== ut_team_038 ====================
TEST_F(TestHcommTeam, Ut_HcommTeam_When_StructLayout_Expect_FieldOrderCorrect)
{
    EXPECT_LT(offsetof(HcommTeam, header), offsetof(HcommTeam, engine));
    EXPECT_LT(offsetof(HcommTeam, engine), offsetof(HcommTeam, memberNum));
    EXPECT_LT(offsetof(HcommTeam, memberNum), offsetof(HcommTeam, selfMemberId));
    EXPECT_LT(offsetof(HcommTeam, selfMemberId), offsetof(HcommTeam, channels));
    EXPECT_LT(offsetof(HcommTeam, channels), offsetof(HcommTeam, channelNumPerMember));
    EXPECT_LT(offsetof(HcommTeam, channelNumPerMember), offsetof(HcommTeam, netLayer));
    EXPECT_LT(offsetof(HcommTeam, netLayer), offsetof(HcommTeam, worldTeamIds));
    EXPECT_LT(offsetof(HcommTeam, worldTeamIds), offsetof(HcommTeam, workspace));
    EXPECT_LT(offsetof(HcommTeam, workspace), offsetof(HcommTeam, reserved));
}

// ==================== ut_team_039 ====================
TEST_F(TestHcommTeam, Ut_HcommTeam_When_HcommWindowStructLayout_Expect_FieldOrderCorrect)
{
    EXPECT_LT(offsetof(HcommWindow, header), offsetof(HcommWindow, memsNum));
    EXPECT_LT(offsetof(HcommWindow, memsNum), offsetof(HcommWindow, mems));
    EXPECT_LT(offsetof(HcommWindow, mems), offsetof(HcommWindow, reserved));
}

// ==================== ut_team_040 ====================
TEST_F(TestHcommTeam, Ut_HcommTeam_When_ConcurrentCreate_Expect_NoDataRace)
{
    const int threadNum = 4;
    std::vector<HcommTeamHandle> teams(threadNum, nullptr);
    std::vector<uint64_t> wsSizes(threadNum, 0);
    std::vector<HcclResult> results(threadNum, HCCL_E_INTERNAL);

    std::vector<std::thread> threads;
    for (int i = 0; i < threadNum; i++) {
        threads.emplace_back([this, i, &teams, &wsSizes, &results]() {
            results[i] = CreateWorldTeam(4, 0, teams[i], wsSizes[i]);
        });
    }
    for (auto &t : threads) {
        t.join();
    }

    for (int i = 0; i < threadNum; i++) {
        EXPECT_EQ(results[i], HCCL_SUCCESS);
        EXPECT_NE(teams[i], nullptr);
    }
}

// ==================== ut_team_041 ====================
TEST_F(TestHcommTeam, Ut_HcommTeam_When_ConcurrentCreateDestroy_Expect_NoCrash)
{
    const int threadNum = 4;
    std::vector<HcclResult> results(threadNum, HCCL_E_INTERNAL);

    std::vector<std::thread> threads;
    for (int i = 0; i < threadNum; i++) {
        threads.emplace_back([this, i, &results]() {
            HcommTeamHandle team = nullptr;
            uint64_t wsSize = 0;
            HcclResult ret = CreateWorldTeam(4, 0, team, wsSize);
            if (ret == HCCL_SUCCESS && team != nullptr) {
                ret = static_cast<HcclResult>(HcommTeamDestroy(team));
            }
            results[i] = ret;
        });
    }
    for (auto &t : threads) {
        t.join();
    }

    for (int i = 0; i < threadNum; i++) {
        EXPECT_EQ(results[i], HCCL_SUCCESS);
    }
}

// ==================== ut_team_042 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_AfterBind_Expect_DeviceMemsPtrValid)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);

    std::vector<CommMem> mems(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems[i].addr = malloc(1024);
        mems[i].size = 1024;
        mems[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWindowDesc desc{};
    desc.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    desc.mems = mems.data();
    desc.memberNum = 4;
    ASSERT_EQ(ToHcclResult(HcommTeamBindWindow(team, handle, &desc)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    auto *winEntry = mgr.FindWindowByHandle(handle);
    ASSERT_NE(winEntry, nullptr);
    EXPECT_NE(winEntry->hostWindow.mems, nullptr);
    EXPECT_EQ(winEntry->hostWindow.memsNum, 4u);
    EXPECT_NE(winEntry->devMems, nullptr);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems[i].addr);
    }
}

// ==================== ut_team_043 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamBindWorkSpace_When_AfterBind_Expect_DeviceWorkspaceValid)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    std::vector<CommMem> mems(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems[i].addr = malloc(1024);
        mems[i].size = 1024;
        mems[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWorkSpaceDesc desc{};
    desc.remoteMems = mems.data();
    desc.remoteMemNum = 4;
    ASSERT_EQ(ToHcclResult(HcommTeamBindWorkSpace(team, &desc)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    auto *entry = mgr.FindTeamByHandle(team);
    ASSERT_NE(entry, nullptr);
    EXPECT_NE(entry->hostTeam.workspace.remoteMems, nullptr);
    EXPECT_EQ(entry->hostTeam.workspace.remoteMemNum, 4u);
    EXPECT_NE(entry->devRemoteMems, nullptr);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems[i].addr);
    }
}

// ==================== ut_team_044 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamDestroy_When_SubTeamOnly_Expect_WorldTeamAccessible)
{
    HcommTeamHandle worldTeam = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(8, 3, worldTeam, wsSize), HCCL_SUCCESS);

    std::vector<uint32_t> subIds = {2, 5, 7};
    HcommTeamCreateDesc subDesc{};
    subDesc.memberNum = 3;
    subDesc.selfMemberId = 1;
    subDesc.worldMemberIds = subIds.data();
    subDesc.netLayer = 0;
    subDesc.requirement = {1, 1, 1, {}};
    HcommTeamHandle subTeam = nullptr;
    uint64_t subWsSize = 0;
    ASSERT_EQ(ToHcclResult(HcommTeamCreate(worldTeam, &subDesc, &subTeam, &subWsSize)), HCCL_SUCCESS);

    EXPECT_EQ(ToHcclResult(HcommTeamDestroy(subTeam)), HCCL_SUCCESS);

    uint32_t *ids = nullptr;
    uint32_t memberNum = 0;
    EXPECT_EQ(ToHcclResult(HcommTeamGetWorldTeamIds(worldTeam, &ids, &memberNum)), HCCL_SUCCESS);
    EXPECT_EQ(memberNum, 8u);
}

// ==================== ut_team_045 ====================
TEST_F(TestHcommTeam, Ut_HcommTeamWindowRegister_When_AfterRegister_Expect_DeviceWindowEmpty)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    auto *winEntry = mgr.FindWindowByHandle(handle);
    ASSERT_NE(winEntry, nullptr);
    EXPECT_NE(winEntry->devWindow, nullptr);

    HcommWindow devWindow;
    memcpy(&devWindow, winEntry->devWindow, sizeof(HcommWindow));
    EXPECT_EQ(devWindow.memsNum, 0u);
    EXPECT_EQ(devWindow.mems, nullptr);
}

// ==================== Additional coverage tests ====================

TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_HrtMallocFailForDevWorldTeamIds_Expect_ReturnError)
{
    g_hrtMallocCallCount = 0;
    g_hrtMallocFailAfter = 0;

    std::vector<uint32_t> ids = {0, 1, 2, 3};
    HcommTeamCreateDesc desc{};
    desc.memberNum = 4;
    desc.selfMemberId = 0;
    desc.worldMemberIds = ids.data();
    desc.netLayer = 1;
    desc.requirement = {1, 1, 1, {}};
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    EXPECT_NE(ToHcclResult(HcommTeamCreate(nullptr, &desc, &team, &wsSize)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    EXPECT_EQ(mgr.teams_.size(), 0u);
}

TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_HrtMemSyncCopyFailInWorldTeamIds_Expect_ReturnError)
{
    g_hrtMemSyncCopyCallCount = 0;
    g_hrtMemSyncCopyFailAfter = 0;

    std::vector<uint32_t> ids = {0, 1, 2, 3};
    HcommTeamCreateDesc desc{};
    desc.memberNum = 4;
    desc.selfMemberId = 0;
    desc.worldMemberIds = ids.data();
    desc.netLayer = 1;
    desc.requirement = {1, 1, 1, {}};
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    EXPECT_NE(ToHcclResult(HcommTeamCreate(nullptr, &desc, &team, &wsSize)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    EXPECT_EQ(mgr.teams_.size(), 0u);
}

TEST_F(TestHcommTeam, Ut_HcommTeamCreate_When_SyncTeamToDeviceFail_Expect_ReturnError)
{
    g_hrtMemSyncCopyCallCount = 0;
    g_hrtMemSyncCopyFailAfter = 1;

    std::vector<uint32_t> ids = {0, 1, 2, 3};
    HcommTeamCreateDesc desc{};
    desc.memberNum = 4;
    desc.selfMemberId = 0;
    desc.worldMemberIds = ids.data();
    desc.netLayer = 1;
    desc.requirement = {1, 1, 1, {}};
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    EXPECT_NE(ToHcclResult(HcommTeamCreate(nullptr, &desc, &team, &wsSize)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    EXPECT_EQ(mgr.teams_.size(), 0u);
}

TEST_F(TestHcommTeam, Ut_HcommTeamWindowRegister_When_HrtMallocFail_Expect_ReturnError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    g_hrtMallocCallCount = 0;
    g_hrtMallocFailAfter = 0;

    HcommWindowHandle handle = nullptr;
    EXPECT_NE(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);
}

TEST_F(TestHcommTeam, Ut_HcommTeamWindowRegister_When_SyncWindowToDeviceFail_Expect_ReturnError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    g_hrtMemSyncCopyCallCount = 0;
    g_hrtMemSyncCopyFailAfter = 0;

    HcommWindowHandle handle = nullptr;
    EXPECT_NE(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_HrtMallocDevMemsFail_Expect_ReturnError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);

    g_hrtMallocCallCount = 0;
    g_hrtMallocFailAfter = 0;

    std::vector<CommMem> mems(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems[i].addr = malloc(1024);
        mems[i].size = 1024;
        mems[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWindowDesc desc{};
    desc.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    desc.mems = mems.data();
    desc.memberNum = 4;
    EXPECT_NE(ToHcclResult(HcommTeamBindWindow(team, handle, &desc)), HCCL_SUCCESS);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems[i].addr);
    }
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_SyncWindowToDeviceFail_Expect_ReturnError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);

    std::vector<CommMem> mems(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems[i].addr = malloc(1024);
        mems[i].size = 1024;
        mems[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWindowDesc desc{};
    desc.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    desc.mems = mems.data();
    desc.memberNum = 4;

    g_hrtMemSyncCopyCallCount = 0;
    g_hrtMemSyncCopyFailAfter = 1;
    EXPECT_NE(ToHcclResult(HcommTeamBindWindow(team, handle, &desc)), HCCL_SUCCESS);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems[i].addr);
    }
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWorkSpace_When_HrtMallocFail_Expect_ReturnError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    g_hrtMallocCallCount = 0;
    g_hrtMallocFailAfter = 0;

    std::vector<CommMem> mems(4);
    HcommTeamBindWorkSpaceDesc desc{};
    desc.remoteMems = mems.data();
    desc.remoteMemNum = 4;
    EXPECT_NE(ToHcclResult(HcommTeamBindWorkSpace(team, &desc)), HCCL_SUCCESS);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWorkSpace_When_SyncTeamToDeviceFail_Expect_ReturnError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    std::vector<CommMem> mems(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems[i].addr = malloc(1024);
        mems[i].size = 1024;
        mems[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWorkSpaceDesc desc{};
    desc.remoteMems = mems.data();
    desc.remoteMemNum = 4;

    g_hrtMemSyncCopyCallCount = 0;
    g_hrtMemSyncCopyFailAfter = 1;
    EXPECT_NE(ToHcclResult(HcommTeamBindWorkSpace(team, &desc)), HCCL_SUCCESS);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems[i].addr);
    }
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindChannels_When_InvalidTeamHandle_Expect_ReturnParaError)
{
    HcommTeamHandle fake = reinterpret_cast<HcommTeamHandle>(0xDEADBEEF);
    HcommTeamBindChannelsDesc desc{};
    std::vector<uint64_t> chNums = {1, 1};
    desc.memberNum = 2;
    desc.channelNumPerMember = chNums.data();
    std::vector<uint64_t> ch0 = {0x100};
    std::vector<uint64_t> ch1 = {0x200};
    std::vector<uint64_t *> chPtrs = {ch0.data(), ch1.data()};
    desc.channelsByMemberId = chPtrs.data();
    EXPECT_EQ(ToHcclResult(HcommTeamBindChannels(fake, &desc)), HCCL_E_PARA);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWorkSpace_When_InvalidTeamHandle_Expect_ReturnParaError)
{
    HcommTeamHandle fake = reinterpret_cast<HcommTeamHandle>(0xDEADBEEF);
    std::vector<CommMem> mems(2);
    HcommTeamBindWorkSpaceDesc desc{};
    desc.remoteMems = mems.data();
    desc.remoteMemNum = 2;
    EXPECT_EQ(ToHcclResult(HcommTeamBindWorkSpace(fake, &desc)), HCCL_E_PARA);
}

TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_InvalidHandles_Expect_ReturnParaError)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle fakeWin = reinterpret_cast<HcommWindowHandle>(0xDEADBEEF);
    std::vector<CommMem> mems(4);
    HcommTeamBindWindowDesc desc{};
    desc.mems = mems.data();
    desc.memberNum = 4;
    EXPECT_EQ(ToHcclResult(HcommTeamBindWindow(team, fakeWin, &desc)), HCCL_E_PARA);
}

TEST_F(TestHcommTeam, Ut_HcommTeam_When_HcommTeamWorkSpaceStructLayout_Expect_FieldOrderCorrect)
{
    EXPECT_LT(offsetof(HcommTeamWorkSpace, remoteMems), offsetof(HcommTeamWorkSpace, remoteMemNum));
    EXPECT_LT(offsetof(HcommTeamWorkSpace, remoteMemNum), offsetof(HcommTeamWorkSpace, workSpaceRequirement));
    EXPECT_LT(offsetof(HcommTeamWorkSpace, workSpaceRequirement), offsetof(HcommTeamWorkSpace, workspaceSize));
    EXPECT_LT(offsetof(HcommTeamWorkSpace, workspaceSize), offsetof(HcommTeamWorkSpace, reserved));
}

// ==================== ut_team_046 ====================
// 验证重复 BindWorkSpace 时旧 shadowMem 被释放，不会因覆盖而泄漏
TEST_F(TestHcommTeam, Ut_HcommTeamBindWorkSpace_When_Rebind_Expect_OldShadowMemFreed)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    std::vector<CommMem> mems(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems[i].addr = malloc(1024);
        mems[i].size = 1024;
        mems[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWorkSpaceDesc desc{};
    desc.remoteMems = mems.data();
    desc.remoteMemNum = 4;

    ASSERT_EQ(ToHcclResult(HcommTeamBindWorkSpace(team, &desc)), HCCL_SUCCESS);
    auto &mgr = HcommTeamMgr::GetInstance();
    void *firstShadow = nullptr;
    {
        std::lock_guard<std::mutex> lock(mgr.mutex_);
        auto *entry = mgr.FindTeamByHandle(team);
        ASSERT_NE(entry, nullptr);
        firstShadow = entry->hostTeam.workspace.shadowMem.addr;
        ASSERT_NE(firstShadow, nullptr);
    }
    uint32_t freeBeforeRebind = g_hrtFreeCallCount;

    // 重复 bind：旧 shadowMem 必须先被释放，再申请新的
    ASSERT_EQ(ToHcclResult(HcommTeamBindWorkSpace(team, &desc)), HCCL_SUCCESS);
    void *secondShadow = nullptr;
    {
        std::lock_guard<std::mutex> lock(mgr.mutex_);
        auto *entry = mgr.FindTeamByHandle(team);
        ASSERT_NE(entry, nullptr);
        secondShadow = entry->hostTeam.workspace.shadowMem.addr;
        ASSERT_NE(secondShadow, nullptr);
    }
    // 重复 bind 至少触发一次额外 free（释放旧 shadowMem）
    EXPECT_GT(g_hrtFreeCallCount, freeBeforeRebind);
    // 旧 shadowMem 指针已释放，新指针是重新分配的
    EXPECT_NE(firstShadow, secondShadow);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems[i].addr);
    }
}

// ==================== ut_team_047 ====================
// 验证 BindWorkSpace 后 HcommTeamDestroy 会释放 shadowMem
TEST_F(TestHcommTeam, Ut_HcommTeamDestroy_When_ShadowMemBound_Expect_ShadowMemFreed)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    std::vector<CommMem> mems(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems[i].addr = malloc(1024);
        mems[i].size = 1024;
        mems[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWorkSpaceDesc desc{};
    desc.remoteMems = mems.data();
    desc.remoteMemNum = 4;
    ASSERT_EQ(ToHcclResult(HcommTeamBindWorkSpace(team, &desc)), HCCL_SUCCESS);
    // 确认 shadowMem 已分配
    {
        auto &mgr = HcommTeamMgr::GetInstance();
        std::lock_guard<std::mutex> lock(mgr.mutex_);
        auto *entry = mgr.FindTeamByHandle(team);
        ASSERT_NE(entry, nullptr);
        ASSERT_NE(entry->hostTeam.workspace.shadowMem.addr, nullptr);
    }
    uint32_t freeBeforeDestroy = g_hrtFreeCallCount;

    EXPECT_EQ(ToHcclResult(HcommTeamDestroy(team)), HCCL_SUCCESS);
    // destroy 内 FreeTeamResources 会释放 shadowMem，free 计数应增加
    EXPECT_GT(g_hrtFreeCallCount, freeBeforeDestroy);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems[i].addr);
    }
}

// ==================== ut_team_048 ====================
// 验证首次 BindWindow 按 worldMemberNum 维度分配 mems
TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_FirstBind_Expect_MemsNumEqualsWorldMemberNum)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);

    std::vector<CommMem> mems(4);
    for (uint32_t i = 0; i < 4; i++) {
        mems[i].addr = malloc(1024);
        mems[i].size = 1024;
        mems[i].type = COMM_MEM_TYPE_DEVICE;
    }
    HcommTeamBindWindowDesc desc{};
    desc.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    desc.mems = mems.data();
    desc.memberNum = 4;
    ASSERT_EQ(ToHcclResult(HcommTeamBindWindow(team, handle, &desc)), HCCL_SUCCESS);

    auto &mgr = HcommTeamMgr::GetInstance();
    std::lock_guard<std::mutex> lock(mgr.mutex_);
    auto *winEntry = mgr.FindWindowByHandle(handle);
    ASSERT_NE(winEntry, nullptr);
    EXPECT_EQ(winEntry->hostWindow.memsNum, static_cast<uint64_t>(4));
    EXPECT_NE(winEntry->hostMems, nullptr);
    EXPECT_NE(winEntry->devMems, nullptr);

    for (uint32_t i = 0; i < 4; i++) {
        free(mems[i].addr);
    }
}

// ==================== ut_team_049 ====================
// 验证 BindWindow 累加合并：首次填部分槽，二次填其余槽，最终四槽都有值且未被覆盖
TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_MergeAcrossBinds_Expect_AllSlotsPreserved)
{
    HcommTeamHandle team = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, team, wsSize), HCCL_SUCCESS);

    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(team, &handle)), HCCL_SUCCESS);

    // 首次 bind：填槽 0,1，槽 2,3 为空（addr=nullptr）
    std::vector<CommMem> mems1(4);
    void *addr0 = malloc(1024);
    void *addr1 = malloc(1024);
    mems1[0].addr = addr0;
    mems1[0].size = 1024;
    mems1[0].type = COMM_MEM_TYPE_DEVICE;
    mems1[1].addr = addr1;
    mems1[1].size = 1024;
    mems1[1].type = COMM_MEM_TYPE_DEVICE;
    HcommTeamBindWindowDesc desc1{};
    desc1.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    desc1.mems = mems1.data();
    desc1.memberNum = 4;
    ASSERT_EQ(ToHcclResult(HcommTeamBindWindow(team, handle, &desc1)), HCCL_SUCCESS);

    void *devMemsAfterFirst = nullptr;
    {
        auto &mgr = HcommTeamMgr::GetInstance();
        std::lock_guard<std::mutex> lock(mgr.mutex_);
        auto *winEntry = mgr.FindWindowByHandle(handle);
        ASSERT_NE(winEntry, nullptr);
        EXPECT_EQ(winEntry->hostMems[0].addr, addr0);
        EXPECT_EQ(winEntry->hostMems[1].addr, addr1);
        EXPECT_EQ(winEntry->hostMems[2].addr, nullptr); // 未填
        EXPECT_EQ(winEntry->hostMems[3].addr, nullptr); // 未填
        devMemsAfterFirst = winEntry->devMems;
    }

    // 二次 bind：填槽 2,3，槽 0,1 为空（addr=nullptr），不应覆盖已填的 0,1
    std::vector<CommMem> mems2(4);
    void *addr2 = malloc(1024);
    void *addr3 = malloc(1024);
    mems2[2].addr = addr2;
    mems2[2].size = 1024;
    mems2[2].type = COMM_MEM_TYPE_DEVICE;
    mems2[3].addr = addr3;
    mems2[3].size = 1024;
    mems2[3].type = COMM_MEM_TYPE_DEVICE;
    HcommTeamBindWindowDesc desc2{};
    desc2.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    desc2.mems = mems2.data();
    desc2.memberNum = 4;
    ASSERT_EQ(ToHcclResult(HcommTeamBindWindow(team, handle, &desc2)), HCCL_SUCCESS);

    {
        auto &mgr = HcommTeamMgr::GetInstance();
        std::lock_guard<std::mutex> lock(mgr.mutex_);
        auto *winEntry = mgr.FindWindowByHandle(handle);
        ASSERT_NE(winEntry, nullptr);
        // 累加合并：四槽都有值，首次的 0,1 未被覆盖
        EXPECT_EQ(winEntry->hostMems[0].addr, addr0);
        EXPECT_EQ(winEntry->hostMems[1].addr, addr1);
        EXPECT_EQ(winEntry->hostMems[2].addr, addr2);
        EXPECT_EQ(winEntry->hostMems[3].addr, addr3);
        EXPECT_EQ(winEntry->hostWindow.memsNum, static_cast<uint64_t>(4));
        // devMems 复用首次分配的同一块（不重新分配）
        EXPECT_EQ(winEntry->devMems, devMemsAfterFirst);
    }

    free(addr0);
    free(addr1);
    free(addr2);
    free(addr3);
}

// ==================== ut_team_050 ====================
// 验证跨 team bind 同一 window：worldTeam 与 subTeam 各自 bind 同一 window 均成功，memsNum 为 worldTeam 维度
TEST_F(TestHcommTeam, Ut_HcommTeamBindWindow_When_CrossTeamBind_Expect_BothSucceed)
{
    HcommTeamHandle worldTeam = nullptr;
    uint64_t wsSize = 0;
    ASSERT_EQ(CreateWorldTeam(4, 0, worldTeam, wsSize), HCCL_SUCCESS);

    // subTeam：成员 {0,2}，selfMemberId=0
    std::vector<uint32_t> subIds = {0, 2};
    HcommTeamCreateDesc subDesc{};
    subDesc.memberNum = 2;
    subDesc.selfMemberId = 0;
    subDesc.worldMemberIds = subIds.data();
    subDesc.netLayer = 0;
    subDesc.requirement = {1, 1, 1, {}};
    HcommTeamHandle subTeam = nullptr;
    uint64_t subWsSize = 0;
    ASSERT_EQ(ToHcclResult(HcommTeamCreate(worldTeam, &subDesc, &subTeam, &subWsSize)), HCCL_SUCCESS);

    // window 注册到 worldTeam
    HcommWindowHandle handle = nullptr;
    ASSERT_EQ(ToHcclResult(HcommTeamWindowRegister(worldTeam, &handle)), HCCL_SUCCESS);

    // worldTeam 首次 bind（worldMemberNum=4 维）
    std::vector<CommMem> worldMems(4);
    void *wAddr0 = malloc(1024);
    worldMems[0].addr = wAddr0;
    worldMems[0].size = 1024;
    worldMems[0].type = COMM_MEM_TYPE_DEVICE;
    HcommTeamBindWindowDesc worldDesc{};
    worldDesc.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    worldDesc.mems = worldMems.data();
    worldDesc.memberNum = 4;
    ASSERT_EQ(ToHcclResult(HcommTeamBindWindow(worldTeam, handle, &worldDesc)), HCCL_SUCCESS);

    // subTeam 二次 bind 同一 window（worldMemberNum=4 维，只填自己 member 的槽）
    std::vector<CommMem> subMems(4);
    void *sAddr2 = malloc(1024);
    subMems[2].addr = sAddr2; // subTeam 的 peer（world rank 2）对应 worldMemberId=2
    subMems[2].size = 1024;
    subMems[2].type = COMM_MEM_TYPE_DEVICE;
    HcommTeamBindWindowDesc subBindDesc{};
    subBindDesc.bindType = HCOMM_WINDOW_BIND_SYM_WIN;
    subBindDesc.mems = subMems.data();
    subBindDesc.memberNum = 4;
    EXPECT_EQ(ToHcclResult(HcommTeamBindWindow(subTeam, handle, &subBindDesc)), HCCL_SUCCESS);

    {
        auto &mgr = HcommTeamMgr::GetInstance();
        std::lock_guard<std::mutex> lock(mgr.mutex_);
        auto *winEntry = mgr.FindWindowByHandle(handle);
        ASSERT_NE(winEntry, nullptr);
        EXPECT_EQ(winEntry->hostWindow.memsNum, static_cast<uint64_t>(4));
        // worldTeam 填的槽 0 + subTeam 填的槽 2 都在，累加合并
        EXPECT_EQ(winEntry->hostMems[0].addr, wAddr0);
        EXPECT_EQ(winEntry->hostMems[2].addr, sAddr2);
    }

    free(wAddr0);
    free(sAddr2);
}
