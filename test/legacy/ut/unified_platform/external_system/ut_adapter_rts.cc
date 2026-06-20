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
#include <mockcpp/mokc.h>
#include <mockcpp/mockcpp.hpp>
#define private public
#define protected public
#include "kernel_param_lite.h"
#include "not_support_exception.h"
#include "orion_adapter_rts.h"
#include "runtime_api_exception.h"
#include "invalid_params_exception.h"
#include "null_ptr_exception.h"
#undef protected
#undef private
using namespace Hccl;

static constexpr int32_t RT_NOT_SUPPORT = 207000;

rtError_t rtDevBinaryUnRegister(void *hdl);

class AdapterRtsTest : public testing::Test {
protected:
    static void SetUpTestCase()
    {
        std::cout << "AdapterRts tests set up." << std::endl;
    }

    static void TearDownTestCase()
    {
        std::cout << "AdapterRts tests tear down." << std::endl;
    }

    virtual void SetUp()
    {
        std::cout << "A Test case in AdapterRts SetUP" << std::endl;
    }

    virtual void TearDown()
    {
        GlobalMockObject::verify();
        std::cout << "A Test case in AdapterRts TearDown" << std::endl;
    }
};

TEST_F(AdapterRtsTest, HrtGetSocVer_return_nok)
{
    MOCKER(aclrtGetSocName).stubs().will(returnValue((const char*)NULL));

    std::string socName;
    EXPECT_NE(HrtGetSocVer(socName), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtGetDeviceType_return_nok)
{
    // Given
    MOCKER(HrtGetSocVer).stubs().with(mockcpp::any()).will(returnValue(HCCL_E_RUNTIME));

    // when

    // then
    DevType devType;
    EXPECT_NE(HrtGetDeviceType(devType), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtGetDevicePhyIdByIndex_return_zero)
{
    // Given
    DevType fakeDeviceType = DevType::DEV_TYPE_NOSOC;
    MOCKER(HrtGetDeviceType).stubs().with(outBound(fakeDeviceType)).will(returnValue(HCCL_SUCCESS));

    // when
    u32 deviceLogicId = 1;
    DevId devicePhyId;
    HcclResult ret = HrtGetDevicePhyIdByIndex(deviceLogicId, devicePhyId);

    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(0u, devicePhyId);
}

TEST_F(AdapterRtsTest, HrtGetDevicePhyIdByIndex_return_ok)
{
    // Given
    DevType fakeDeviceType = DevType::DEV_TYPE_910A2;
    MOCKER(HrtGetDeviceType).stubs().with(outBound(fakeDeviceType)).will(returnValue(HCCL_SUCCESS));

    int32_t fakeDevicePhyId = 0;
    MOCKER(aclrtGetPhyDevIdByLogicDevId)
        .stubs()
        .with(mockcpp::any(), outBoundP(&fakeDevicePhyId, sizeof(fakeDevicePhyId)))
        .will(returnValue(RT_ERROR_NONE));
    // when
    int32_t deviceLogicId = 1;
    DevId devicePhyId;
    HcclResult ret = HrtGetDevicePhyIdByIndex(deviceLogicId, devicePhyId);

    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(devicePhyId, static_cast<DevId>(fakeDevicePhyId));
}

TEST_F(AdapterRtsTest, HrtGetDevicePhyIdByIndex_return_nok)
{
    // Given
    MOCKER(aclrtGetPhyDevIdByLogicDevId).stubs().will(returnValue(1));

    // when

    // then
    DevId phyId;
    EXPECT_NE(HrtGetDevicePhyIdByIndex(32, phyId), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtDeviceGetBareTgid_return_ok)
{
    // Given
    int32_t fakePid = 123;
    MOCKER(aclrtDeviceGetBareTgid).stubs().with(outBoundP(&fakePid, sizeof(fakePid))).will(returnValue(RT_ERROR_NONE));

    // when
    s32 pid;
    HcclResult ret = HrtDeviceGetBareTgid(pid);

    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakePid, pid);
}

TEST_F(AdapterRtsTest, HrtDeviceGetBareTgid_return_nok)
{
    // Given
    MOCKER(aclrtDeviceGetBareTgid).stubs().will(returnValue(1));

    // when

    // then
    s32 pid;
    EXPECT_NE(HrtDeviceGetBareTgid(pid), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtGetDevice_return_ok)
{
    // Given
    s32 fakeDeviceLogicId = 123;
    MOCKER(aclrtGetDevice)
        .stubs()
        .with(outBoundP(&fakeDeviceLogicId, sizeof(fakeDeviceLogicId)))
        .will(returnValue(RT_ERROR_NONE));

    // when
    s32 deviceLogicId;
    HcclResult ret = HrtGetDevice(deviceLogicId);

    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakeDeviceLogicId, deviceLogicId);
}

TEST_F(AdapterRtsTest, HrtGetDevice_return_nok)
{
    // Given
    MOCKER(aclrtGetDevice).stubs().will(returnValue(1));

    // when

    // then
    s32 id;
    EXPECT_NE(HrtGetDevice(id), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtSetDevice_return_nok)
{
    // Given
    MOCKER(aclrtSetDevice).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtSetDevice(123), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtResetDevice_return_nok)
{
    // Given
    MOCKER(aclrtResetDevice).stubs().with(mockcpp::any()).will(returnValue(1));

    // then
    EXPECT_NE(HrtResetDevice(1), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtGetDeviceCount_return_ok)
{
    // Given
    u32 fakeCount = 2;
    MOCKER(aclrtGetDeviceCount).stubs().with(outBoundP(&fakeCount, sizeof(fakeCount))).will(returnValue(RT_ERROR_NONE));

    // when
    u32 count;
    HcclResult ret = HrtGetDeviceCount(count);

    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakeCount, count);
}

TEST_F(AdapterRtsTest, HrtGetDeviceCount_return_nok)
{
    u32 fakeCount = 2;
    // Given
    MOCKER(aclrtGetDeviceCount).stubs().with(mockcpp::any()).will(returnValue(1));

    // then
    u32 count;
    EXPECT_NE(HrtGetDeviceCount(count), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtIpcSetNotifyName_return_ok)
{
    // Given
    char_t fakeName[128] = "fakeName";
    MOCKER(HrtGetDeviceType).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));
    MOCKER(aclrtNotifyGetExportKey)
        .stubs()
        .with(mockcpp::any(), outBoundP(fakeName, sizeof(fakeName)), mockcpp::any())
        .will(returnValue(ACL_SUCCESS));

    // when
    char_t name[128] = {0};
    EXPECT_EQ(HrtIpcSetNotifyName(nullptr, name, 128), HCCL_SUCCESS);

    // then
    EXPECT_EQ(0, strcmp(name, fakeName));
}

TEST_F(AdapterRtsTest, HrtIpcSetNotifyName_return_nok)
{
    // Given
    MOCKER(HrtGetDeviceType).stubs().with(mockcpp::any()).will(returnValue(HCCL_SUCCESS));
    MOCKER(aclrtNotifyGetExportKey).stubs().will(returnValue(1));

    // when
    EXPECT_NE(HrtIpcSetNotifyName(nullptr, "xxx", 128), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtGetNotifyID_return_ok)
{
    // Given
    u32 fakeNotifyID = 123;
    MOCKER(aclrtGetNotifyId)
        .stubs()
        .with(mockcpp::any(), outBoundP(&fakeNotifyID, sizeof(fakeNotifyID)))
        .will(returnValue(ACL_SUCCESS));

    // when
    u32 notifyID;
    HcclResult ret = HrtGetNotifyID(nullptr, notifyID);

    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(notifyID, fakeNotifyID);
}

TEST_F(AdapterRtsTest, HrtGetNotifyID_return_nok)
{
    // Given
    MOCKER(aclrtGetNotifyId).stubs().will(returnValue(1));

    // when

    // then
    u32 id;
    EXPECT_NE(HrtGetNotifyID(nullptr, id), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtGetStreamId_return_ok)
{
    // Given
    s32 fakeStreamId = 123;
    MOCKER(aclrtStreamGetId)
        .stubs()
        .with(mockcpp::any(), outBoundP(&fakeStreamId, sizeof(fakeStreamId)))
        .will(returnValue(ACL_SUCCESS));

    // when
    s32 streamId;
    HcclResult ret = HrtGetStreamId(nullptr, streamId);
    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(streamId, fakeStreamId);
}

TEST_F(AdapterRtsTest, HrtGetStreamId_return_nok)
{
    // Given
    MOCKER(aclrtStreamGetId).stubs().will(returnValue(1));

    // when

    // then
    s32 id;
    EXPECT_NE(HrtGetStreamId(nullptr, id), HCCL_SUCCESS);
}


TEST_F(AdapterRtsTest, HrtStreamGetMode_return_nok)
{
    // Given
    MOCKER(aclrtStreamGetId).stubs().will(returnValue(1));

    // then
    u64 mode;
    EXPECT_NE(HrtStreamGetMode(nullptr, mode), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtStreamSetMode_streamPtrIsNull_return_nok)
{
    // Given
    // then
    EXPECT_NE(HrtStreamSetMode(nullptr, 3), HCCL_SUCCESS);
}


TEST_F(AdapterRtsTest, HrtStreamSetMode_return_nok)
{
    // Given
    MOCKER(aclrtStreamGetId).stubs().will(returnValue(0));
    MOCKER(aclrtSetStreamAttribute).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtStreamSetMode((void*)1, 3), HCCL_SUCCESS);
}


TEST_F(AdapterRtsTest, HrtStreamDestroy_return_nok)
{
    // Given
    rtStream_t ptr = (rtStream_t *)0x1000000;
    MOCKER(aclrtDestroyStreamForce).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtStreamDestroy(ptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HcclStreamSynchronize_return_nok)
{
    // Given
    rtStream_t ptr = (rtStream_t *)0x1000000;
    MOCKER(aclrtSynchronizeStreamWithTimeout).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HcclStreamSynchronize(ptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HcclStreamSynchronize_streamPtrIsNull_return_nok)
{
    // Given
    // then
    EXPECT_NE(HcclStreamSynchronize(nullptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtMalloc_return_ok)
{
    // Given
    void *fakeDevPtr = nullptr;
    MOCKER(aclrtMallocWithCfg).stubs().with(outBoundP(&fakeDevPtr, sizeof(fakeDevPtr))).will(returnValue(ACL_SUCCESS));

    // when
    u64 size = 100;
    aclrtMemType_t memType = 2;
    void *devPtr;
    HcclResult ret = HrtMalloc(&devPtr, size, memType);
    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakeDevPtr, devPtr);
}

TEST_F(AdapterRtsTest, HrtMalloc_return_nok)
{
    // Given
    MOCKER(aclrtMallocWithCfg).stubs().will(returnValue(1));
    u64 size = 100;
    aclrtMemType_t memType = 2;
    // then
    void *ptr;
    EXPECT_NE(HrtMalloc(&ptr, size, memType), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtFree_return_nok)
{
    // Given
    MOCKER(aclrtFree).stubs().will(returnValue(1));
    // then
    EXPECT_NE(HrtFree(nullptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtMemcpy_d2d_return_nok)
{
    // Given
    MOCKER(aclmdlRICaptureThreadExchangeMode).stubs().will(returnValue(0));
    MOCKER(aclrtMemcpy).stubs().will(returnValue(1));
    // then
    EXPECT_NE(HrtMemcpy(nullptr, 64, nullptr, 64, Hccl::rtMemcpyKind_t::RT_MEMCPY_DEVICE_TO_DEVICE),
              HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtMemcpy_h2h_return_nok)
{
    // Given
    MOCKER(aclmdlRICaptureThreadExchangeMode).stubs().will(returnValue(0));
    MOCKER(aclrtMemcpy).stubs().will(returnValue(1));
    // then
    EXPECT_NE(HrtMemcpy(nullptr, 64, nullptr, 64, Hccl::rtMemcpyKind_t::RT_MEMCPY_HOST_TO_HOST),
              HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtMemcpy_reserved_return_nok)
{
    // Given
    MOCKER(aclmdlRICaptureThreadExchangeMode).stubs().will(returnValue(0));
    MOCKER(aclrtMemcpy).stubs().will(returnValue(1));
    // then
    EXPECT_NE(HrtMemcpy(nullptr, 64, nullptr, 64, Hccl::rtMemcpyKind_t::RT_MEMCPY_RESERVED),
              HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtIpcSetMemoryName_return_nok)
{
    // Given
    MOCKER(aclrtIpcMemGetExportKey).stubs().with(mockcpp::any()).will(returnValue(1));

    // then
    char_t fakeName[16] = "fakeName";
    EXPECT_NE(Hccl::HrtIpcSetMemoryName(nullptr, &fakeName[0], 32, 32), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtIpcDestroyMemoryName_return_nok)
{
    // Given
    MOCKER(aclrtIpcMemClose).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtIpcDestroyMemoryName(nullptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtIpcOpenMemory_return_ok)
{
    // Given
    void *ptr = nullptr;
    char_t fakeName[128] = "fakeName";
    MOCKER(aclrtIpcMemImportByKey).stubs().with(outBoundP(&ptr, sizeof(ptr))).will(returnValue(ACL_SUCCESS));
    // when
    void *result;
    HcclResult ret = HrtIpcOpenMemory(&result, fakeName);
    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(ptr, result);
}

TEST_F(AdapterRtsTest, HrtIpcOpenMemory_return_nok)
{
    // Given
    MOCKER(aclrtIpcMemImportByKey).stubs().will(returnValue(1));
    // then
    char_t fakeName[128] = "fakeName";
    void *ptr;
    EXPECT_NE(HrtIpcOpenMemory(&ptr, fakeName), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtIpcCloseMemory_return_nok)
{
    // Given
    MOCKER(aclrtIpcMemClose).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtIpcCloseMemory(nullptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtIpcSetMemoryPid_return_nok)
{
    // Given
    MOCKER(aclrtIpcMemSetImportPid).stubs().will(returnValue(1));
    // then
    EXPECT_NE(HrtIpcSetMemoryPid(nullptr, 100), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtMallocHost_return_ok)
{
    // Given
    void *fakehostPtr = nullptr;
    MOCKER(aclrtMallocHostWithCfg)
        .stubs()
        .with(outBoundP(&fakehostPtr, sizeof(fakehostPtr)))
        .will(returnValue(ACL_SUCCESS));

    // when
    void *result;
    HcclResult ret = HrtMallocHost(&result, 64);
    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakehostPtr, result);
}

TEST_F(AdapterRtsTest, HrtMallocHost_return_nok)
{
    // Given
    MOCKER(aclrtMallocHostWithCfg).stubs().will(returnValue(1));

    // then
    void *ptr;
    EXPECT_NE(HrtMallocHost(&ptr, 64), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtFreeHost_return_nok)
{
    // Given
    MOCKER(aclrtFreeHost).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtFreeHost(nullptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtNotifyCreate_return_ok)
{
    // Given
    aclrtNotify fakeRtsNotify = (aclrtNotify)0x1000000;
    MOCKER(aclrtCreateNotify)
        .stubs()
        .with(outBoundP(&fakeRtsNotify, sizeof(fakeRtsNotify)), mockcpp::any())
        .will(returnValue(RT_ERROR_NONE));

    // when
    aclrtNotify rtNotify;
    HcclResult ret = HrtNotifyCreate(&rtNotify, 100);

    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakeRtsNotify, rtNotify);
}

TEST_F(AdapterRtsTest, HrtNotifyCreate_return_nok)
{
    // Given
    MOCKER(aclrtCreateNotify).stubs().will(returnValue(1));

    // then
    aclrtNotify notify;
    EXPECT_NE(HrtNotifyCreate(&notify, 100), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtNotifyDestroy_return_nok)
{
    // Given
    MOCKER(aclrtDestroyNotify).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtNotifyDestroy(nullptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtStreamActive_return_nok)
{
    // Given
    rtStream_t ptr = (rtStream_t *)0x1000000;
    MOCKER(aclrtActiveStream).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtStreamActive(nullptr, nullptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtPointerGetAttributes_return_ok)
{
    aclrtPtrAttributes ptrAttr
        = {.location = {.id = 0, .type = aclrtMemLocationType::ACL_MEM_LOCATION_TYPE_DEVICE}, .pageSize = 32 };
    // Given
    MOCKER(aclrtPointerGetAttributes).stubs().with(mockcpp::any(), outBoundP(&ptrAttr, sizeof(ptrAttr))).will(
        returnValue(ACL_SUCCESS));

    // when
    aclrtPtrAttributes result;
    HcclResult ret = HrtPointerGetAttributes(nullptr, result);

    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(ptrAttr.location.id, result.location.id);
    EXPECT_EQ(ptrAttr.location.type, result.location.type);
    EXPECT_EQ(ptrAttr.pageSize, result.pageSize);
}

TEST_F(AdapterRtsTest, HrtPointerGetAttributes_return_nok)
{
    // Given
    MOCKER(aclrtPointerGetAttributes).stubs().will(returnValue(1));

    // then
    aclrtPtrAttributes ptrAttr;
    EXPECT_NE(HrtPointerGetAttributes(nullptr, ptrAttr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, PrintMemoryAttr_run)
{
    aclrtPtrAttributes ptrAttr
        = {.location = {.id = 0, .type = aclrtMemLocationType::ACL_MEM_LOCATION_TYPE_DEVICE}, .pageSize = 1};
    // Given
    MOCKER(HrtPointerGetAttributes).stubs().with(mockcpp::any(), outBound(ptrAttr)).will(returnValue(HCCL_SUCCESS));
    PrintMemoryAttr(nullptr);
}

TEST_F(AdapterRtsTest, HrtDevMemAlignWithPage_pagesize_zero)
{
    // Given
    aclrtPtrAttributes ptrAttr
        = {.location = {.id = 0, .type = aclrtMemLocationType::ACL_MEM_LOCATION_TYPE_DEVICE}, .pageSize = 0};
    MOCKER(HrtPointerGetAttributes).stubs().with(mockcpp::any(), outBound(ptrAttr)).will(returnValue(HCCL_SUCCESS));

    // when
    void *ptr = nullptr;
    u64 size = 64;
    void *ipcPtr = nullptr;
    u64 ipcSize = 64;
    u64 ipcOff;
    EXPECT_EQ(HrtDevMemAlignWithPage(ptr, size, ipcPtr, ipcSize, ipcOff), HCCL_SUCCESS);
    // then
    EXPECT_EQ(0, ipcOff);
}

TEST_F(AdapterRtsTest, HrtDevMemAlignWithPage_pargesize_nzero)
{
    // Given
    aclrtPtrAttributes ptrAttr
        = {.location = {.id = 0, .type = aclrtMemLocationType::ACL_MEM_LOCATION_TYPE_DEVICE}, .pageSize = 32};
    MOCKER(HrtPointerGetAttributes).stubs().with(mockcpp::any(), outBound(ptrAttr)).will(returnValue(HCCL_SUCCESS));
    // when
    void *ptr = (void *)4;
    u64 size = 64;
    void *ipcPtr = (void *)8;
    u64 ipcSize = 64;
    u64 ipcOff;
    EXPECT_EQ(HrtDevMemAlignWithPage(ptr, size, ipcPtr, ipcSize, ipcOff), HCCL_SUCCESS);
    // then
    EXPECT_NE(0, ipcOff);
}

TEST_F(AdapterRtsTest, HrtDevMemAlignWithPage_return_nok)
{
    // Given
    MOCKER(aclrtPointerGetAttributes).stubs().will(returnValue(1));

    // then
    void *ptr = nullptr;
    u64 size = 64;
    void *ipcPtr = nullptr;
    u64 ipcSize = 64;
    u64 ipcOff = 4;
    EXPECT_NE(HrtDevMemAlignWithPage(ptr, size, ipcPtr, ipcSize, ipcOff), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtNotifyGetAddr_return_ok)
{
    // Given
    uint64_t fakeAddr = 1;
    MOCKER(rtGetNotifyAddress)
        .stubs()
        .with(mockcpp::any(), outBoundP(&fakeAddr, sizeof(fakeAddr)))
        .will(returnValue(RT_ERROR_NONE));

    // when
    RtNotify_t ptr = (RtNotify_t *)0x1000000;
    u64 addr;
    HcclResult ret = HrtNotifyGetAddr(ptr, addr);
    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakeAddr, addr);
}

TEST_F(AdapterRtsTest, HrtNotifyGetAddr_return_nok)
{
    // Given
    MOCKER(rtGetNotifyAddress).stubs().will(returnValue(1));

    // then
    u64 addr;
    EXPECT_NE(HrtNotifyGetAddr(nullptr, addr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtSetIpcNotifyPid_return_nok)
{
    // Given
    MOCKER(aclrtNotifySetImportPid).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtSetIpcNotifyPid(nullptr, 100), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtIpcOpenNotify_return_ok)
{
    // Given
    RtNotify_t fakePtr = nullptr;
    MOCKER(aclrtNotifySetImportPid).stubs().with(outBoundP(&fakePtr, sizeof(fakePtr)), mockcpp::any(), mockcpp::any()).will(returnValue(RT_ERROR_NONE));

    // when
    RtNotify_t ptr;
    HcclResult ret = HrtIpcOpenNotify(&ptr, nullptr);
    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakePtr, ptr);
}

TEST_F(AdapterRtsTest, HrtIpcOpenNotify_return_nok)
{
    // Given
    MOCKER(aclrtNotifyImportByKey).stubs().will(returnValue(1));

    // then
    RtNotify_t notify;
    EXPECT_NE(HrtIpcOpenNotify(&notify, nullptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtNotifyGetOffset_return_ok)
{
    // Given
    u32 fakeOffset = 0;
    // when
    u32 offset;
    HcclResult ret = HrtNotifyGetOffset(nullptr, offset);
    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakeOffset, offset);
}

TEST_F(AdapterRtsTest, HrtNotifyGetOffset_return_nok)
{
    // Given
    MOCKER(aclrtGetNotifyId).stubs().will(returnValue(1));

    // then
    u32 offset;
    EXPECT_NE(HrtNotifyGetOffset(nullptr, offset), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtNotifyWaitWithTimeOut_return_nok)
{
    // Given
    MOCKER(aclrtWaitAndResetNotify).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtNotifyWaitWithTimeOut(nullptr, nullptr, 1), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtNotifyRecord_return_nok)
{
    // Given
    MOCKER(aclrtRecordNotify).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtNotifyRecord(nullptr, nullptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtMemAsyncCopy_return_nok)
{
    // Given
    MOCKER(aclrtMemcpyAsync).stubs().will(returnValue(1));
    // then
    EXPECT_NE(HrtMemAsyncCopy(nullptr, 64, nullptr, 64, aclrtMemcpyKind::ACL_MEMCPY_DEVICE_TO_DEVICE, nullptr),
              HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtReduceAsync_return_nok)
{
    // Given
    MOCKER(aclrtReduceAsync).stubs().will(returnValue(1));
    // then
    EXPECT_NE(HrtReduceAsync(nullptr, 64, nullptr, 64, aclrtReduceKind::ACL_RT_MEMCPY_SDMA_AUTOMATIC_MIN,
                                aclDataType::ACL_INT16, nullptr),
              HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtRDMASend_return_nok)
{
    // Given
    MOCKER(rtRDMASend).stubs().will(returnValue(1));
    // then
    EXPECT_NE(HrtRDMASend(32, 32, nullptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtRDMADBSend_return_nok)
{
    // Given
    MOCKER(rtRDMADBSend).stubs().will(returnValue(1));
    // then
    EXPECT_NE(HrtRDMADBSend(32, 32, nullptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtGetTaskIdAndStreamID_return_nok)
{
    // Given
    MOCKER(rtGetTaskIdAndStreamID).stubs().will(returnValue(1));
    // when
    u32 taskId;
    u32 streamId;
    // then
    EXPECT_NE(HrtGetTaskIdAndStreamID(taskId, streamId), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtCntNotifyCreate_return_nok)
{
    // Given
    MOCKER(aclrtCntNotifyCreate).stubs().will(returnValue(static_cast<aclError>(1)));
    // when
    u32 deviceID = 1;

    // then
    aclrtCntNotify handle;
    EXPECT_NE(HrtCntNotifyCreate(&handle, deviceID), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtGetCntNotifyId_return_nok)
{
    // Given
    MOCKER(aclrtCntNotifyGetId).stubs().will(returnValue(static_cast<aclError>(1)));
    // when
    u32 deviceID = 1;

    // then
    u32 id;
    EXPECT_NE(HrtGetCntNotifyId(nullptr, id), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtUbDbSend_run_exception_NotSupportException)
{
    // Given
    rtNotify_t ptr = (rtNotify_t *)0x1000000;

    HrtUbDbInfo info;
    info.dbNum = 2;
    info.wrCqe = 2;

    HrtUbDbDetailInfo hrtUbDbDetailInfo1;
    hrtUbDbDetailInfo1.functionId = 0;
    hrtUbDbDetailInfo1.dieId      = 0;
    hrtUbDbDetailInfo1.rsv        = 0;
    hrtUbDbDetailInfo1.jettyId    = 0;
    hrtUbDbDetailInfo1.piValue    = 0;

    info.info[0] = hrtUbDbDetailInfo1;

    // then
    EXPECT_EQ(HrtUbDbSend(info, ptr), HCCL_E_NOT_SUPPORT);
}

TEST_F(AdapterRtsTest, HrtUbDirectSend_run_exception_NotSupportException)
{
    // Given
    rtNotify_t ptr = (rtNotify_t *)0x1000000;

    HrtUbWqeInfo info;
    info.wrCqe      = 0;
    info.functionId = 0;
    info.dieId      = 0;
    info.jettyId    = 18;
    info.wqePtrLen  = 128;
    info.wqeSize    = 1;

    // then
    EXPECT_EQ(HrtUbDirectSend(info, ptr), HCCL_E_NOT_SUPPORT);
}

TEST_F(AdapterRtsTest, test_HrtNotifyCreateWithFlag_return_ok)
{
    // Given
    aclrtNotify fakeRtsNotify = (aclrtNotify)0x1000000;
    MOCKER(aclrtCreateNotify)
        .stubs()
        .with(outBoundP(&fakeRtsNotify, sizeof(fakeRtsNotify)), mockcpp::any())
        .will(returnValue(RT_ERROR_NONE));

    // when
    aclrtNotify rtNotify;
    HcclResult ret = HrtNotifyCreateWithFlag(&rtNotify, 100, 100);

    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakeRtsNotify, rtNotify);
}

TEST_F(AdapterRtsTest, HrtNotifyCreateWithFlag_return_nok)
{
    // Given
    MOCKER(aclrtCreateNotify).stubs().with(mockcpp::any(), mockcpp::any(), mockcpp::any()).will(returnValue(1));

    // then
    aclrtNotify notify;
    EXPECT_NE(HrtNotifyCreateWithFlag(&notify, 100, 100), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, test_HrtAicpuLaunchKernelWithHostArgs_ok)
{
    // Given
    MOCKER(aclrtLaunchKernelWithHostArgs).stubs().will(returnValue(0));

    const char_t *name = "aaa";
    rtAicpuArgsEx_t argsInfo;
    argsInfo.args = (void *)name;
    argsInfo.soNameAddrOffset = 0;
    argsInfo.kernelNameAddrOffset = 0;
    aclrtFuncHandle funcHandle;
    constexpr u32 numBlocks = 1;
    aclrtStream stream;
    aclrtLaunchKernelCfg cfg;
    HcclKernelParamLite kernel;
    aclrtPlaceHolderInfo placeHolderArray;
    constexpr std::size_t placeHolderNum = 0;
    EXPECT_EQ(HrtAicpuLaunchKernelWithHostArgs(funcHandle, numBlocks, stream,
                                     &cfg, &kernel, sizeof(HcclKernelParamLite)),
              HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, test_HrtAicpuLaunchKernelWithHostArgs_nok)
{
    // Given
    MOCKER(aclrtLaunchKernelWithHostArgs).stubs().will(returnValue(1));

    aclrtFuncHandle funcHandle;
    constexpr u32 numBlocks = 1;
    aclrtStream stream;
    aclrtLaunchKernelCfg cfg;
    HcclKernelParamLite kernel;
    aclrtPlaceHolderInfo placeHolderArray;
    constexpr std::size_t placeHolderNum = 0;
    EXPECT_NE(HrtAicpuLaunchKernelWithHostArgs(funcHandle, numBlocks, stream,
                                                    &cfg, &kernel, sizeof(HcclKernelParamLite)),
              HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, test_HrtStreamGetSqId_ok)
{
    u32 fakeSqId = 100;
    // Given
    MOCKER(rtStreamGetSqid).stubs().with(mockcpp::any(), outBoundP(&fakeSqId, sizeof(fakeSqId))).will(returnValue(0));
    u32 res;
    HcclResult ret = HrtStreamGetSqId((void *)100, res);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakeSqId, res);
}

TEST_F(AdapterRtsTest, test_HrtStreamGetSqId_nok)
{
    // Given
    MOCKER(rtStreamGetSqid).stubs().with(mockcpp::any(), mockcpp::any()).will(returnValue(1));
    u32 sqId;
    EXPECT_NE(HrtStreamGetSqId((void *)100, sqId), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, test_HrtIpcOpenNotifyWithFlag_nok)
{
    MOCKER(aclrtNotifyImportByKey).stubs().will(returnValue(1));
    RtNotify_t notify;
    EXPECT_NE(HrtIpcOpenNotifyWithFlag(&notify, "test", 100), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, test_HrtIpcOpenNotifyWithFlag_ok)
{
    // Given
    RtNotify_t fakePtr = nullptr;
    MOCKER(aclrtNotifyImportByKey)
        .stubs()
        .with(outBoundP(&fakePtr, sizeof(fakePtr)), mockcpp::any(), mockcpp::any())
        .will(returnValue(RT_ERROR_NONE));
    RtNotify_t res;
    HcclResult ret = HrtIpcOpenNotifyWithFlag(&res, "test", 100);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(res, fakePtr);
}

TEST_F(AdapterRtsTest, HrtCcuLaunch_run_fail)
{
    // Given
    rtCcuTaskInfo_t taskInfo;
    aclrtStream ptr = (aclrtStream *)0x1000000;

    MOCKER(rtCCULaunch).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtCcuLaunch(taskInfo, ptr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtUbDevQueryInfo_run_fail)
{
    // Given
    rtUbDevQueryCmd cmd = QUERY_PROCESS_TOKEN;
    rtMemUbTokenInfo devInfo;
    devInfo.va = 0x1000;;
    devInfo.size = 10;

    MOCKER(rtUbDevQueryInfo).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtUbDevQueryInfo(cmd, &devInfo), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtUbDevQueryInfo_run_ok)
{
    // Given
    rtUbDevQueryCmd cmd = QUERY_PROCESS_TOKEN;
    rtMemUbTokenInfo devInfo;
    devInfo.va = 0x1000;;
    devInfo.size = 10;

    MOCKER(rtUbDevQueryInfo).stubs().will(returnValue(0));

    // then
    EXPECT_EQ(HrtUbDevQueryInfo(cmd, &devInfo), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtGetDevResAddress_run_fail)
{
    // Given
    HrtDevResInfo resInfo;

    MOCKER(rtGetDevResAddress).stubs().will(returnValue(1));

    // then
    HrtDevResAddrInfo addrInfo;
    EXPECT_NE(HrtGetDevResAddress(resInfo, addrInfo), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtReleaseDevResAddress_run_fail)
{
    HrtDevResInfo resInfo;

    MOCKER(rtReleaseDevResAddress).stubs().will(returnValue(1));

    EXPECT_NE(HrtReleaseDevResAddress(resInfo), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtEventCreateWithFlag_return_ok)
{
    // Given
    RtEvent_t fakePtr = nullptr;
    MOCKER(aclrtCreateEventWithFlag).stubs().with(outBoundP(&fakePtr, sizeof(fakePtr)), mockcpp::any()).will(returnValue(RT_ERROR_NONE));

    // when
    aclrtEvent ptr;
    HcclResult ret = HrtEventCreateWithFlag(&ptr, 2);
    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(fakePtr, ptr);
}

TEST_F(AdapterRtsTest, HrtEventCreateWithFlag_return_nok)
{
    // Given
    MOCKER(aclrtCreateEventWithFlag).stubs().will(returnValue(1));

    // then
    aclrtEvent ptr;
    EXPECT_NE(HrtEventCreateWithFlag(&ptr, 1), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtEventDestroy_return_ok)
{
    // Given
    RtEvent_t fakePtr = nullptr;
    MOCKER(aclrtDestroyEvent).stubs().will(returnValue(RT_ERROR_NONE));

    // then
    EXPECT_EQ(HrtEventDestroy(fakePtr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtEventDestroy_return_nok)
{
    // Given
    RtEvent_t fakePtr = nullptr;
    MOCKER(aclrtDestroyEvent).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtEventDestroy(fakePtr), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtEventRecord_return_ok)
{
    // Given
    RtEvent_t fakePtr = nullptr;
    rtStream_t stream = nullptr;
    MOCKER(aclrtRecordEvent).stubs().will(returnValue(ACL_SUCCESS));

    // then
    EXPECT_EQ(HrtEventRecord(fakePtr, stream), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtEventRecord_return_nok)
{
    // Given
    RtEvent_t fakePtr = nullptr;
    rtStream_t stream = nullptr;
    MOCKER(aclrtRecordEvent).stubs().will(returnValue(1));

    // then
    EXPECT_NE(HrtEventRecord(fakePtr, stream), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtEventQueryStatus_return_init_ok)
{
    // Given
    RtEvent_t fakePtr = nullptr;
    aclrtEventWaitStatus status = ACL_EVENT_WAIT_STATUS_NOT_READY;
    MOCKER(aclrtQueryEventWaitStatus).stubs()
        .with(mockcpp::any(), outBoundP(&status, sizeof(status)))
        .will(returnValue(ACL_SUCCESS));

    // then
    HrtEventStatus eventStatus;
    HcclResult ret = HrtEventQueryStatus(fakePtr, eventStatus);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(eventStatus, HrtEventStatus::EVENT_INIT);
}

TEST_F(AdapterRtsTest, HrtEventQueryStatus_return_recorded_ok)
{
    // Given
    RtEvent_t fakePtr = nullptr;
    aclrtEventWaitStatus status = ACL_EVENT_WAIT_STATUS_COMPLETE;
    MOCKER(aclrtQueryEventWaitStatus).stubs()
        .with(mockcpp::any(), outBoundP(&status, sizeof(status)))
        .will(returnValue(ACL_SUCCESS));

    // then
    HrtEventStatus eventStatus;
    HcclResult ret = HrtEventQueryStatus(fakePtr, eventStatus);
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(eventStatus, HrtEventStatus::EVENT_RECORDED);
}

TEST_F(AdapterRtsTest, HrtEventQueryStatus_return_nok)
{
    // Given
    RtEvent_t fakePtr = nullptr;
    MOCKER(aclrtQueryEventWaitStatus).stubs().will(returnValue(1));

    // then
    HrtEventStatus status;
    EXPECT_NE(HrtEventQueryStatus(fakePtr, status), HCCL_SUCCESS);
}

TEST_F(AdapterRtsTest, HrtWriteValue_run_fail)
{
    EXPECT_EQ(HrtWriteValue(0, 0, nullptr), HCCL_E_NOT_SUPPORT);
}

TEST_F(AdapterRtsTest, HrtUbDevQueryToken_run_OK)
{
    rtMemUbTokenInfo info;
    info.tokenId  = 0xaaaaa;
    info.tokenValue  = 20;
    // Given
    MOCKER(rtUbDevQueryInfo).stubs()
        .with(mockcpp::any(), outBoundP(static_cast<void *>(&info), sizeof(rtMemUbTokenInfo)))
        .will(returnValue(RT_ERROR_NONE));
    // then
    std::pair<u32, u32> res = HrtUbDevQueryToken(0xffff, 20);
    EXPECT_EQ(res.first, info.tokenId >> 8);
    EXPECT_EQ(res.second, info.tokenValue);
}

TEST_F(AdapterRtsTest, HrtUbDevQueryToken_run_NOK)
{
    rtMemUbTokenInfo info;
    info.tokenId  = 0xaaaaa;
    info.tokenValue  = 20;
    // Given
    MOCKER(rtUbDevQueryInfo).stubs()
        .with(mockcpp::any(), outBoundP(static_cast<void *>(&info), sizeof(info)))
        .will(returnValue(1));
    // then
    std::pair<u32, u32> res = HrtUbDevQueryToken(0xffff, 20);
    EXPECT_EQ(res.first, 0);
    EXPECT_EQ(res.second, 0);
}

TEST_F(AdapterRtsTest, HrtGetDeviceType_950_return_ok)
{
    // Given
    const char targetChipVer[CHIP_VERSION_MAX_LEN] = "Ascend950DT_9591";
    // std::string targetChipVer = "Ascend950DT_9591";
    MOCKER(aclrtGetSocName)
        .stubs()
        .will(returnValue(&targetChipVer[0]));

    // when
    DevType devType;
    HcclResult ret = HrtGetDeviceType(devType);

    // then
    EXPECT_EQ(ret, HCCL_SUCCESS);
    EXPECT_EQ(devType, DevType::DEV_TYPE_950);
}
