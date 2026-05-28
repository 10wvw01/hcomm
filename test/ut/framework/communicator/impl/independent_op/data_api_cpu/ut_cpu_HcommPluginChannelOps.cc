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

#include "hccl_api_data.h"
#include "hcomm_nic_plugin.h"
#include "hcomm_primitives.h"
#include "nic_plugin_manager.h"

namespace {
struct FakePluginChannelState {
    uint32_t writeCalls = 0;
    uint32_t writeReduceCalls = 0;
    uint32_t writeWithNotifyCalls = 0;
    uint32_t writeReduceWithNotifyCalls = 0;
    uint32_t readCalls = 0;
    uint32_t readReduceCalls = 0;
    uint32_t writeNbiCalls = 0;
    uint32_t writeWithNotifyNbiCalls = 0;
    uint32_t readNbiCalls = 0;
    uint32_t batchTransferCalls = 0;
    uint32_t notifyRecordCalls = 0;
    uint32_t notifyWaitCalls = 0;
    uint32_t fenceCalls = 0;
    uint32_t writeNbiNtCalls = 0;
    uint32_t writeWithNotifyNbiNtCalls = 0;
    uint32_t readNbiNtCalls = 0;
    uint32_t notifyRecordNtCalls = 0;
    uint32_t notifyWaitNtCalls = 0;
    uint32_t fenceNtCalls = 0;
};

HcommNicChannelOps g_fakeChannelOps{};
HcommNicChannelOps g_unsupportedChannelOps{};
FakePluginChannelState g_fakeState{};
hcomm::PluginChannelCtx g_fakePluginChannel{&g_fakeChannelOps, &g_fakeState, nullptr};
hcomm::PluginChannelCtx g_unsupportedPluginChannel{&g_unsupportedChannelOps, &g_fakeState, nullptr};

constexpr ThreadHandle FAKE_THREAD = 0x1357U;
constexpr uint32_t FAKE_NOTIFY_IDX = 3U;
constexpr uint32_t FAKE_TIMEOUT = 100U;

int32_t FakeWrite(void *ctx, ThreadHandle thread, void *dst, const void *src, uint64_t len)
{
    (void)thread;
    (void)dst;
    (void)src;
    (void)len;
    static_cast<FakePluginChannelState *>(ctx)->writeCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeWriteReduce(void *ctx, ThreadHandle thread, void *dst, const void *src, uint64_t count,
    int32_t dataType, int32_t reduceOp)
{
    (void)thread;
    (void)dst;
    (void)src;
    (void)count;
    (void)dataType;
    (void)reduceOp;
    static_cast<FakePluginChannelState *>(ctx)->writeReduceCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeWriteWithNotify(void *ctx, ThreadHandle thread, void *dst, const void *src, uint64_t len,
    uint32_t remoteNotifyIdx)
{
    (void)thread;
    (void)dst;
    (void)src;
    (void)len;
    (void)remoteNotifyIdx;
    static_cast<FakePluginChannelState *>(ctx)->writeWithNotifyCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeWriteReduceWithNotify(void *ctx, ThreadHandle thread, void *dst, const void *src, uint64_t count,
    int32_t dataType, int32_t reduceOp, uint32_t remoteNotifyIdx)
{
    (void)thread;
    (void)dst;
    (void)src;
    (void)count;
    (void)dataType;
    (void)reduceOp;
    (void)remoteNotifyIdx;
    static_cast<FakePluginChannelState *>(ctx)->writeReduceWithNotifyCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeRead(void *ctx, ThreadHandle thread, void *dst, const void *src, uint64_t len)
{
    (void)thread;
    (void)dst;
    (void)src;
    (void)len;
    static_cast<FakePluginChannelState *>(ctx)->readCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeReadReduce(void *ctx, ThreadHandle thread, void *dst, const void *src, uint64_t count,
    int32_t dataType, int32_t reduceOp)
{
    (void)thread;
    (void)dst;
    (void)src;
    (void)count;
    (void)dataType;
    (void)reduceOp;
    static_cast<FakePluginChannelState *>(ctx)->readReduceCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeWriteNbi(void *ctx, ThreadHandle thread, void *dst, const void *src, uint64_t len)
{
    (void)thread;
    (void)dst;
    (void)src;
    (void)len;
    static_cast<FakePluginChannelState *>(ctx)->writeNbiCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeWriteWithNotifyNbi(void *ctx, ThreadHandle thread, void *dst, const void *src, uint64_t len,
    uint32_t remoteNotifyIdx)
{
    (void)thread;
    (void)dst;
    (void)src;
    (void)len;
    (void)remoteNotifyIdx;
    static_cast<FakePluginChannelState *>(ctx)->writeWithNotifyNbiCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeReadNbi(void *ctx, ThreadHandle thread, void *dst, const void *src, uint64_t len)
{
    (void)thread;
    (void)dst;
    (void)src;
    (void)len;
    static_cast<FakePluginChannelState *>(ctx)->readNbiCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeBatchTransfer(void *ctx, ThreadHandle thread, const HcommBatchTransferDesc *descs, uint32_t num)
{
    (void)thread;
    (void)descs;
    (void)num;
    static_cast<FakePluginChannelState *>(ctx)->batchTransferCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeNotifyRecord(void *ctx, ThreadHandle thread, uint32_t remoteNotifyIdx)
{
    (void)thread;
    (void)remoteNotifyIdx;
    static_cast<FakePluginChannelState *>(ctx)->notifyRecordCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeNotifyWait(void *ctx, ThreadHandle thread, uint32_t localNotifyIdx, uint32_t timeout)
{
    (void)thread;
    (void)localNotifyIdx;
    (void)timeout;
    static_cast<FakePluginChannelState *>(ctx)->notifyWaitCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeFence(void *ctx, ThreadHandle thread)
{
    (void)thread;
    static_cast<FakePluginChannelState *>(ctx)->fenceCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeWriteNbiNt(void *ctx, void *dst, const void *src, uint64_t len)
{
    (void)dst;
    (void)src;
    (void)len;
    static_cast<FakePluginChannelState *>(ctx)->writeNbiNtCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeWriteWithNotifyNbiNt(void *ctx, void *dst, const void *src, uint64_t len, uint32_t remoteNotifyIdx)
{
    (void)dst;
    (void)src;
    (void)len;
    (void)remoteNotifyIdx;
    static_cast<FakePluginChannelState *>(ctx)->writeWithNotifyNbiNtCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeReadNbiNt(void *ctx, void *dst, const void *src, uint64_t len)
{
    (void)dst;
    (void)src;
    (void)len;
    static_cast<FakePluginChannelState *>(ctx)->readNbiNtCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeNotifyRecordNt(void *ctx, uint32_t remoteNotifyIdx)
{
    (void)remoteNotifyIdx;
    static_cast<FakePluginChannelState *>(ctx)->notifyRecordNtCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeNotifyWaitNt(void *ctx, uint32_t localNotifyIdx, uint32_t timeout)
{
    (void)localNotifyIdx;
    (void)timeout;
    static_cast<FakePluginChannelState *>(ctx)->notifyWaitNtCalls++;
    return HCCL_SUCCESS;
}

int32_t FakeFenceNt(void *ctx)
{
    static_cast<FakePluginChannelState *>(ctx)->fenceNtCalls++;
    return HCCL_SUCCESS;
}

ChannelHandle MakeFakePluginChannelHandle()
{
    return MAKE_PLUGIN_CH_HANDLE(&g_fakePluginChannel);
}

ChannelHandle MakeUnsupportedPluginChannelHandle()
{
    return MAKE_PLUGIN_CH_HANDLE(&g_unsupportedPluginChannel);
}

void InitFakeChannelOps()
{
    g_fakeChannelOps = {};
    g_fakeChannelOps.write = FakeWrite;
    g_fakeChannelOps.writeReduce = FakeWriteReduce;
    g_fakeChannelOps.writeWithNotify = FakeWriteWithNotify;
    g_fakeChannelOps.writeReduceWithNotify = FakeWriteReduceWithNotify;
    g_fakeChannelOps.read = FakeRead;
    g_fakeChannelOps.readReduce = FakeReadReduce;
    g_fakeChannelOps.writeNbi = FakeWriteNbi;
    g_fakeChannelOps.writeWithNotifyNbi = FakeWriteWithNotifyNbi;
    g_fakeChannelOps.readNbi = FakeReadNbi;
    g_fakeChannelOps.batchTransfer = FakeBatchTransfer;
    g_fakeChannelOps.notifyRecord = FakeNotifyRecord;
    g_fakeChannelOps.notifyWait = FakeNotifyWait;
    g_fakeChannelOps.fence = FakeFence;
    g_fakeChannelOps.writeNbiNt = FakeWriteNbiNt;
    g_fakeChannelOps.writeWithNotifyNbiNt = FakeWriteWithNotifyNbiNt;
    g_fakeChannelOps.readNbiNt = FakeReadNbiNt;
    g_fakeChannelOps.notifyRecordNt = FakeNotifyRecordNt;
    g_fakeChannelOps.notifyWaitNt = FakeNotifyWaitNt;
    g_fakeChannelOps.fenceNt = FakeFenceNt;
}
} // namespace

class UtCpuHcommPluginChannelOps : public testing::Test {
protected:
    void SetUp() override
    {
        g_fakeState = {};
        InitFakeChannelOps();
        g_unsupportedChannelOps = {};
    }

    char srcBuf[8]{};
    char dstBuf[8]{};
    void *dst = dstBuf;
    const void *src = srcBuf;
    uint64_t len = sizeof(srcBuf);
    uint64_t count = 1;
    HcommBatchTransferDesc desc{};
};

TEST_F(UtCpuHcommPluginChannelOps, Ut_PluginChannel_When_WriteOpsCalled_Expect_DispatchToPluginOps)
{
    ChannelHandle channel = MakeFakePluginChannelHandle();

    EXPECT_EQ(HcommWriteOnThread(FAKE_THREAD, channel, dst, src, len), HCCL_SUCCESS);
    EXPECT_EQ(HcommWriteReduceOnThread(FAKE_THREAD, channel, dst, src, count, HCOMM_DATA_TYPE_FP32, HCOMM_REDUCE_SUM),
        HCCL_SUCCESS);
    EXPECT_EQ(HcommWriteWithNotifyOnThread(FAKE_THREAD, channel, dst, src, len, FAKE_NOTIFY_IDX), HCCL_SUCCESS);
    EXPECT_EQ(HcommWriteReduceWithNotifyOnThread(FAKE_THREAD, channel, dst, src, count, HCOMM_DATA_TYPE_FP32,
        HCOMM_REDUCE_SUM, FAKE_NOTIFY_IDX), HCCL_SUCCESS);

    EXPECT_EQ(g_fakeState.writeCalls, 1U);
    EXPECT_EQ(g_fakeState.writeReduceCalls, 1U);
    EXPECT_EQ(g_fakeState.writeWithNotifyCalls, 1U);
    EXPECT_EQ(g_fakeState.writeReduceWithNotifyCalls, 1U);
}

TEST_F(UtCpuHcommPluginChannelOps, Ut_PluginChannel_When_ReadOpsCalled_Expect_DispatchToPluginOps)
{
    ChannelHandle channel = MakeFakePluginChannelHandle();

    EXPECT_EQ(HcommReadOnThread(FAKE_THREAD, channel, dst, src, len), HCCL_SUCCESS);
    EXPECT_EQ(HcommReadReduceOnThread(FAKE_THREAD, channel, dst, src, count, HCOMM_DATA_TYPE_FP32, HCOMM_REDUCE_SUM),
        HCCL_SUCCESS);

    EXPECT_EQ(g_fakeState.readCalls, 1U);
    EXPECT_EQ(g_fakeState.readReduceCalls, 1U);
}

TEST_F(UtCpuHcommPluginChannelOps, Ut_PluginChannel_When_NbiOpsCalled_Expect_DispatchToPluginOps)
{
    ChannelHandle channel = MakeFakePluginChannelHandle();

    EXPECT_EQ(HcommWriteNbiOnThread(FAKE_THREAD, channel, dst, src, len), HCCL_SUCCESS);
    EXPECT_EQ(HcommWriteWithNotifyNbiOnThread(FAKE_THREAD, channel, dst, src, len, FAKE_NOTIFY_IDX), HCCL_SUCCESS);
    EXPECT_EQ(HcommReadNbiOnThread(FAKE_THREAD, channel, dst, src, len), HCCL_SUCCESS);
    EXPECT_EQ(HcommWriteNbi(channel, dst, src, len), HCCL_SUCCESS);
    EXPECT_EQ(HcommWriteWithNotifyNbi(channel, dst, src, len, FAKE_NOTIFY_IDX), HCCL_SUCCESS);
    EXPECT_EQ(HcommReadNbi(channel, dst, src, len), HCCL_SUCCESS);

    EXPECT_EQ(g_fakeState.writeNbiCalls, 1U);
    EXPECT_EQ(g_fakeState.writeWithNotifyNbiCalls, 1U);
    EXPECT_EQ(g_fakeState.readNbiCalls, 1U);
    EXPECT_EQ(g_fakeState.writeNbiNtCalls, 1U);
    EXPECT_EQ(g_fakeState.writeWithNotifyNbiNtCalls, 1U);
    EXPECT_EQ(g_fakeState.readNbiNtCalls, 1U);
}

TEST_F(UtCpuHcommPluginChannelOps, Ut_PluginChannel_When_NotifyAndFenceOpsCalled_Expect_DispatchToPluginOps)
{
    ChannelHandle channel = MakeFakePluginChannelHandle();

    EXPECT_EQ(HcommChannelNotifyRecordOnThread(FAKE_THREAD, channel, FAKE_NOTIFY_IDX), HCCL_SUCCESS);
    EXPECT_EQ(HcommChannelNotifyWaitOnThread(FAKE_THREAD, channel, FAKE_NOTIFY_IDX, FAKE_TIMEOUT), HCCL_SUCCESS);
    EXPECT_EQ(HcommChannelNotifyRecord(channel, FAKE_NOTIFY_IDX), HCCL_SUCCESS);
    EXPECT_EQ(HcommChannelNotifyWait(channel, FAKE_NOTIFY_IDX, FAKE_TIMEOUT), HCCL_SUCCESS);
    EXPECT_EQ(CommFence(FAKE_THREAD, channel), HCCL_SUCCESS);
    EXPECT_EQ(HcommChannelFenceOnThread(FAKE_THREAD, channel), HCCL_SUCCESS);
    EXPECT_EQ(HcommChannelFence(channel), HCCL_SUCCESS);

    EXPECT_EQ(g_fakeState.notifyRecordCalls, 1U);
    EXPECT_EQ(g_fakeState.notifyWaitCalls, 1U);
    EXPECT_EQ(g_fakeState.notifyRecordNtCalls, 1U);
    EXPECT_EQ(g_fakeState.notifyWaitNtCalls, 1U);
    EXPECT_EQ(g_fakeState.fenceCalls, 2U);
    EXPECT_EQ(g_fakeState.fenceNtCalls, 1U);
}

TEST_F(UtCpuHcommPluginChannelOps, Ut_PluginChannel_When_BatchTransferCalled_Expect_DispatchToPluginOps)
{
    ChannelHandle channel = MakeFakePluginChannelHandle();
    desc.transType = HCOMM_TRANSFER_TYPE_WRITE;
    desc.transferInfo.write.dst = dst;
    desc.transferInfo.write.src = const_cast<void *>(src);
    desc.transferInfo.write.len = len;

    EXPECT_EQ(HcommBatchTransferOnThread(FAKE_THREAD, channel, &desc, 1), HCCL_SUCCESS);

    EXPECT_EQ(g_fakeState.batchTransferCalls, 1U);
}

TEST_F(UtCpuHcommPluginChannelOps, Ut_PluginChannel_When_OpUnsupported_Expect_NotSupport)
{
    ChannelHandle channel = MakeUnsupportedPluginChannelHandle();

    EXPECT_EQ(HcommWriteOnThread(FAKE_THREAD, channel, dst, src, len), HCCL_E_NOT_SUPPORT);
    EXPECT_EQ(HcommWriteNbi(channel, dst, src, len), HCCL_E_NOT_SUPPORT);
    EXPECT_EQ(HcommChannelNotifyRecord(channel, FAKE_NOTIFY_IDX), HCCL_E_NOT_SUPPORT);
    EXPECT_EQ(HcommChannelFence(channel), HCCL_E_NOT_SUPPORT);
}
