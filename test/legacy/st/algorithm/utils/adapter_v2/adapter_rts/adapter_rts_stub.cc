/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2024-2024. All rights reserved.
 * Description: adaper rts stub
 * Author:
 * Create: 2025-05-29
 */

#include "adapter_rts.h"
#include "exception_util.h"
#include "runtime_api_exception.h"

#include "orion_adapter_hccp.h"
#include "rank_info_recorder.h"


using namespace std;
namespace Hccl {

constexpr u32 RA_TLV_REQUEST_UNAVAIL = 128308;

rtError_t rtGetSocVersion(char *version, const uint32_t maxLen)
{
    return RT_ERROR_NONE;
}

const std::unordered_map<std::string, DevType> SOC_VER_CONVERT{{"Ascend310P1", DevType::DEV_TYPE_V51_310_P1},
                                                               {"Ascend310P3", DevType::DEV_TYPE_V51_310_P3},
                                                               {"Ascend910", DevType::DEV_TYPE_910A},
                                                               {"Ascend910A", DevType::DEV_TYPE_910A},
                                                               {"Ascend910B", DevType::DEV_TYPE_910A},
                                                               {"Ascend910ProA", DevType::DEV_TYPE_910A},
                                                               {"Ascend910ProB", DevType::DEV_TYPE_910A},
                                                               {"Ascend910PremiumA", DevType::DEV_TYPE_910A},
                                                               {"Ascend910B1", DevType::DEV_TYPE_910A2},
                                                               {"Ascend910B2", DevType::DEV_TYPE_910A2},
                                                               {"Ascend910B3", DevType::DEV_TYPE_910A2},
                                                               {"Ascend910B4", DevType::DEV_TYPE_910A2},
                                                               {"Ascend910C1", DevType::DEV_TYPE_910A3},
                                                               {"Ascend910C2", DevType::DEV_TYPE_910A3},
                                                               {"Ascend910C3", DevType::DEV_TYPE_910A3},
                                                               {"Ascend910_9591", DevType::DEV_TYPE_950},
                                                               {"Ascend910_9599", DevType::DEV_TYPE_950},
                                                               {"Ascend910_9589", DevType::DEV_TYPE_950},
                                                               {"Ascend910_958a", DevType::DEV_TYPE_950},
                                                               {"Ascend910_958b", DevType::DEV_TYPE_950},
                                                               {"Ascend910_957b", DevType::DEV_TYPE_950},
                                                               {"Ascend910_957d", DevType::DEV_TYPE_950},
                                                               {"Ascend910_950z", DevType::DEV_TYPE_950},
                                                               {"nosoc", DevType::DEV_TYPE_NOSOC}};

// 添加编译宏，防止返回82类型芯片造成已有UT失效
HcclResult HrtGetDeviceType(DevType &deviceType)
{
    std::string chipVer;
    HcclResult ret = HrtGetSocVer(chipVer);
    if (ret != HCCL_SUCCESS) {
        return ret;
    }

    auto iter = SOC_VER_CONVERT.find(chipVer);
    if (iter == SOC_VER_CONVERT.end()) {
        HCCL_ERROR("[Get][DeviceType]errNo[0x%016llx] rtGetSocVersion get "
                   "illegal chipver, chip_ver[%s].",
                   HCCL_ERROR_CODE(HcclResult::HCCL_E_RUNTIME), chipVer.c_str());
        return HCCL_E_RUNTIME;
    }
    deviceType = iter->second;
    return HCCL_SUCCESS;
}

HcclResult HrtGetSocVer(std::string &socName)
{
    char targetChipVer[CHIP_VERSION_MAX_LEN] = {0};
    rtError_t ret = rtGetSocVersion(targetChipVer, CHIP_VERSION_MAX_LEN);
    if (ret != RT_ERROR_NONE) {
        HCCL_ERROR("[Get][SocVer]errNo[0x%016llx] rtGet deviceVer failed, "
                   "return value[%d].",
                   HCCL_ERROR_CODE((HcclResult::HCCL_E_RUNTIME)), ret);
        return HCCL_E_RUNTIME;
    }
    socName = targetChipVer;
    return HCCL_SUCCESS;
}

HcclResult HrtUbDevQueryInfo(rtUbDevQueryCmd cmd, void *devInfo)
{ (void)cmd; (void)devInfo; return HCCL_SUCCESS; }

HcclResult HrtGetDevicePhyIdByIndex(s32 deviceLogicId, DevId &devicePhyId)
{
    devicePhyId = deviceLogicId;
    return HCCL_SUCCESS;
}

HcclResult HrtMalloc(void **devPtr, u64 size, aclrtMemType_t memType)
{
    (void)size;
    (void)memType;
    *devPtr = (void*)0x01;
    return HCCL_SUCCESS;
}

HcclResult HrtFree(void *devPtr)
{
    (void)devPtr;
    return HCCL_SUCCESS;
}

HcclResult HrtMemcpy(void *dst, uint64_t destMax, const void *src, uint64_t count, rtMemcpyKind_t kind)
{
    (void)dst; (void)destMax; (void)src; (void)count; (void)kind;
    return HCCL_SUCCESS;
}

HcclResult HrtGetDevice(s32 &deviceLogicId)
{
    u32 rankid = checker::RankInfoRecorder::Global()->GetRankId();
    deviceLogicId = checker::RankInfoRecorder::Global()->rankId2phyId[rankid];
    return HCCL_SUCCESS;
}

HcclResult HrtGetMainboardId(uint32_t deviceLogicId, HcclMainboardId &hcclMainboardId)
{
    hcclMainboardId = HcclMainboardId::MAINBOARD_A_K_SERVER;
    return HcclResult::HCCL_SUCCESS;
}

struct ccu_mem_info {
    unsigned int long long mem_va;
    unsigned int mem_size;
    unsigned int resv[1];
};

struct ccu_mem_rsp {
    unsigned int die_id;
    unsigned int  num;
    struct ccu_mem_info list[64U];
};

HcclResult HrtGetCcuMemInfo(void* tlv_handle, uint32_t udieIdx, uint64_t memTypeBitmap, struct CcuMemInfo *memInfoList, uint32_t count) 
{
    for (size_t i = 0; i < count; ++i) { 
        memInfoList[i].memVa   = 0x123456789; 
        memInfoList[i].memSize = 1; 
    }
    return HcclResult::HCCL_SUCCESS;
}

void* HrtRaTlvInit(HRaTlvInitConfig  &cfg) 
{
    return nullptr; 
}

void HrtRaTlvDeInit(void* tlv_handle)
{
}


} // namespace Hccl
