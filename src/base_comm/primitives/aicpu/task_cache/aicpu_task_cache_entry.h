/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */

#ifndef HCOMM_AICPU_TASK_CACHE_ENTRY_H
#define HCOMM_AICPU_TASK_CACHE_ENTRY_H

#include <cstdint>
#include <vector>
#include <unordered_map>

#include "ub_conn_lite.h"
#include "udma_data_struct.h"
#include "ub_transport_lite_impl.h"
#include "rtsq_a5.h"
#include "profiling_handler_lite.h"
#include "aicpu_ts_thread.h"
#include "sqe.h"

using Hccl::RtsqA5;
using hccl::AicpuTsThread;
using Hccl::UbConnLite;
using Hccl::UbTransportLiteImpl;
using Hccl::WqeTask;
using Hccl::DbSqeProfInfo;
using Hccl::TaskParamType;
using Hccl::AC_SQE_SIZE;

using Hccl::Rt91095StarsSqeType;
using Hccl::Rt91095StarsSqeHeader;
using Hccl::Rt91095StarsMemcpySqe;
using Hccl::Rt91095StarsWriteValueSqe;
using Hccl::Rt91095StarsUbdmaDBmodeSqe;
using Hccl::UdmaSqOpcode;
using Hccl::UdmaSqeCommon;
using Hccl::UdmaSqeWriteWithNotify;
using Hccl::UdmaSqeWrite;
using Hccl::UdmaSqeRead;
using Hccl::StreamLite;

namespace hcomm {

// 注意: 与ub_conn_lite.cc保持一致
constexpr uint32_t WRITE_WITH_NOTIFY_OPCODE = 0x5;

// 记录wqeTaskArrayInfos_中的每一段WQE数组, 对应的DbSqe在sqeArrayInfos_中的位置
struct DbSqeLocation {
    uint32_t sqeArrayIdx = 0; // sqeArrayInfos_中第几个SQE数组
    uint32_t dbSqeIdx = 0; // sqeArrayInfos_[sqeArrayIdx]数组中第几个SQE是DbSqe

    bool operator==(const DbSqeLocation& other) const
    {
        return sqeArrayIdx == other.sqeArrayIdx && dbSqeIdx == other.dbSqeIdx;
    }
};

} // namespace hcomm

namespace std {
    template<>
    struct hash<hcomm::DbSqeLocation> {
        inline size_t operator()(const hcomm::DbSqeLocation& loc) const noexcept {
            return (static_cast<size_t>(loc.sqeArrayIdx) << 32) | loc.dbSqeIdx;
        }
    };
} // namespace std

namespace hcomm {

enum class TaskArrayType : uint8_t {
    kTaskArrayTypeInvalid = 0,
    kTaskArrayTypeSqe = 1,
    kTaskArrayTypeWqe = 2,
};

struct AddrRefreshInfo {
    explicit AddrRefreshInfo();
    explicit AddrRefreshInfo(const uint32_t curMemIdx);
    explicit AddrRefreshInfo(const AddrRefreshInfo& other);
    ~AddrRefreshInfo();

    const AddrRefreshInfo& operator=(const AddrRefreshInfo& other); // 拷贝赋值操作符

    bool needRefresh = false; // false: fixed memory (例如硬件地址, ccl buffer); true: dynamic memory (e.g., user memory)
    uint32_t memIdx = 0; // 第几个memory range (cachedBaseAddrs_ + cachedSizes_)
    size_t offset = 0; // 刷新地址的偏移
};

struct SqeArrayInfo {
    uint8_t* sqeArray = nullptr;
    RtsqA5* rtsqPtr = nullptr;
    AicpuTsThread* aicpuTsThreadPtr = nullptr;
    uint64_t sqeCount = 0;
    std::vector<AddrRefreshInfo> srcAddrRefreshInfoArray;
    std::vector<AddrRefreshInfo> dstAddrRefreshInfoArray;

    uint64_t GetSize() const {
        return sqeCount * AC_SQE_SIZE + sizeof(RtsqA5*) + sizeof(AicpuTsThread*) + sizeof(uint64_t) +
            sizeof(AddrRefreshInfo) * sqeCount + sizeof(AddrRefreshInfo) * sqeCount;
    }
};

struct WqeTaskArrayInfo {
    std::vector<WqeTask> wqeTaskArray;
    UbConnLite* ubConnLitePtr = nullptr;
    UbTransportLiteImpl* ubTransportLiteImplPtr = nullptr;
    DbSqeLocation dbSqeLocation; // 根据DbSqeLocation定位对应的SQE数组和其中的DbSqe
    std::vector<AddrRefreshInfo> locAddrRefreshInfoArray;
    std::vector<AddrRefreshInfo> rmtAddrRefreshInfoArray;

    uint64_t GetSize() const {
        return wqeTaskArray.size() * sizeof(WqeTask) + sizeof(UbConnLite*) + sizeof(UbTransportLiteImpl*) +
            sizeof(DbSqeLocation) + sizeof(AddrRefreshInfo) * wqeTaskArray.size() +
            sizeof(AddrRefreshInfo) * wqeTaskArray.size();
    }
};

// DbSqe的临时信息, 用于cache miss时构造DbSqeLocation (DbSqe所在的SQE数组插入缓存时才能确定)
struct DbSqeTmpInfo {
    uint32_t wqeArrayIdx = 0;
    uint32_t dbSqeIdx = 0;
    bool isReportTask = false;
    DbSqeProfInfo dbSqeProfInfo;
};

// DbSqe的profiling信息, 用于cache hit时构造profiling TaskParam
struct DbSqeProfAndRefreshInfo {
    DbSqeProfInfo dbSqeProfInfo;

    // 用于刷新DbSqeProfInfo中的地址, SubmitCacheEntry时设置, RefreshAndLaunch时使用
    AddrRefreshInfo srcAddrRefreshInfo;
    AddrRefreshInfo dstAddrRefreshInfo;

    uint32_t wqeArrayIdx; // 反向定位DbSqe对应的WQE数组
};

struct TokenInfo {
    bool needLocTokenIdFlag = false;
    uint32_t locTokenId = 0;

    bool needRmtTokenIdAndValueFlag = false;
    uint32_t rmtTokenId = 0;
    uint32_t rmtTokenValue = 0;
};

// aicpu task cache单向依赖RtsqA5/UbConnLite, 下发SQE/WQE
// aicpu task cache单向依赖UbTransportLiteImpl, 获取token id/value
// aicpu task cache单向依赖AicpuTsThread/UbTransportLiteImpl, 按需构造TaskParam并上报profiling
// 注意: aicpu task cache通过在RtsqA5/UbConnLite注册回调函数, 捕捉下发的SQE/WQE并插入缓存
class AicpuTaskCacheEntry {
public:
    explicit AicpuTaskCacheEntry();
    ~AicpuTaskCacheEntry();

    // Cache admission (cache miss)
    HcclResult InitCacheEntry(const uint64_t* baseAddrs, const uint64_t* memSizes, const uint32_t count); // 算子展开前保存地址信息
    HcclResult AddSqeArray(RtsqA5* rtsqPtr, AicpuTsThread* aicpuTsThreadPtr, const uint64_t sqeCount,
        const uint8_t* sqeArray, const uint32_t streamId);
    HcclResult AddWqeArray(UbConnLite* ubConnLitePtr, UbTransportLiteImpl* ubTransportLiteImplPtr,
        const std::vector<WqeTask>& wqeTasks, const uint32_t streamId, const uint32_t dbSqeIdx, const bool isReportTask,
        const DbSqeProfInfo& dbSqeProfInfo);
    HcclResult SubmitCacheEntry(); // 算子展开后, 更新AddrRefreshInfo和token信息
    inline uint64_t GetEntryBytes() const { return entryBytes_; }

    // Cache hit
    // 注意: 如果需要支持profiling, 参考AicpuTsThread和UbTransportLiteImpl构建TaskParam并调用profiling callback
    // 注意: inplace刷新缓存的task, 下发完成后需要更新缓存的user input/output memory range
    HcclResult RefreshAndLaunch(const uint64_t* baseAddrs, const uint64_t* memSizes, const uint32_t count);

private:
    typedef void* UbTransportLiteImplHandle; // UbTransportLiteImpl*

    inline static void CombineUint32ToUint64(uint64_t& addr, const uint32_t high, const uint32_t low)
    {
        constexpr uint64_t uintBitWidth = 32;
        addr = (static_cast<uint64_t>(high) << uintBitWidth) | static_cast<uint64_t>(low);
        return;
    }

    inline static void SplitUint64ToUint32(const uint64_t addr, uint32_t& high, uint32_t& low)
    {
        constexpr uint64_t uintBitWidth = 32;
        high = static_cast<uint32_t>(addr >> uintBitWidth);
        low = static_cast<uint32_t>(addr & 0xFFFFFFFFULL);
        return;
    }

    inline static HcclResult InRange(const uint64_t baseAddr, const uint64_t memSize,
        const uint64_t addr, bool& isInRange)
    {
        // 获得endAddr
        uint64_t endAddr = 0;
        CHK_PRT_RET(baseAddr + memSize < baseAddr,
            HCCL_ERROR("[AicpuTaskCacheEntry][InRange] baseAddr[0x%016llx] + memSize[%llu] overflows", baseAddr, memSize),
            HCCL_E_INTERNAL);
        endAddr = baseAddr + memSize;

        isInRange = (addr >= baseAddr && addr < endAddr);
        return HCCL_SUCCESS;
    }

    inline HcclResult AddSqeArray_(
        uint8_t *newSqeArray, const size_t sqeBytes, const uint8_t *sqeArray, const uint32_t streamId);

    // 插入WQE/SQE数组时, 更新AddrRefreshInfo
    HcclResult UpdateSqeAddrRefreshInfo_(const uint8_t *sqePtr, AddrRefreshInfo &srcAddrRefreshInfo,
        AddrRefreshInfo &dstAddrRefreshInfo) const;
    HcclResult UpdateWqeAddrRefreshInfoAndTokenInfo_(const WqeTask& wqeTask, AddrRefreshInfo& locAddrRefreshInfo,
        AddrRefreshInfo& rmtAddrRefreshInfo, std::vector<TokenInfo>& tokenInfos);
    inline HcclResult UpdateAddrRefreshInfo_(const uint32_t addrLow, const uint32_t addrHigh,
        AddrRefreshInfo& addrRefreshInfo) const {
        // 拼接地址
        uint64_t addr = 0;
        AicpuTaskCacheEntry::CombineUint32ToUint64(addr, addrHigh, addrLow);
        return UpdateAddrRefreshInfo_(addr, addrRefreshInfo);
    }
    HcclResult UpdateAddrRefreshInfo_(const uint64_t addr, AddrRefreshInfo& addrRefreshInfo) const;

    // 刷新下发SQE
    inline HcclResult RefreshSqeTasks_(const SqeArrayInfo &sqeArrayInfo, const uint64_t *baseAddrs, const uint64_t *memSizes,
        const uint32_t count);
    inline HcclResult LaunchSqeTasks_(const SqeArrayInfo &sqeArrayInfo);

    // 刷新下发WQE, 并刷新对应的DbSqe
    inline HcclResult RefreshWqeTasks_(WqeTaskArrayInfo &wqeTaskArrayInfo, const uint64_t* baseAddrs, const uint64_t* memSizes,
        const uint32_t count);
    inline HcclResult LaunchWqeTasks_(WqeTaskArrayInfo &wqeTaskArrayInfo);
    inline HcclResult RefreshDbSqe_(WqeTaskArrayInfo &wqeTaskArrayInfo);

    // 根据AddrRefreshInfo刷新WQE/SQE地址字段
    inline HcclResult RefreshTaskAddr_(uint32_t& addrLow, uint32_t& addrHigh, const AddrRefreshInfo& addrRefreshInfo,
        const uint64_t* baseAddrs, const uint64_t* memSizes, const uint32_t count, uint64_t* refreshedAddr = nullptr) const;

    // 根据刷新后的新地址, 按需刷新WQE的token id/value
    inline HcclResult RefreshWqeLocTokenId_(uint32_t& tokenId, const AddrRefreshInfo& addrRefreshInfo,
        UbTransportLiteImpl* ubTransportLitePtr) const;
    inline HcclResult RefreshWqeRmtTokenIdAndValue_(uint32_t& tokenId, uint32_t& tokenValue,
        const AddrRefreshInfo& addrRefreshInfo, UbTransportLiteImpl* ubTransportLitePtr) const;

    // 使能profiling时, 对每个刷新的SQE构造profiling TaskParam并上报
    HcclResult ReportSqeArrayProfiling_(size_t arrayIdx, const uint64_t *baseAddrs,
        const uint64_t *memSizes, const uint32_t count, u64 beginTime);
    HcclResult ReportSqeProfiling_(uint8_t *sqePtr, size_t arrayIdx, uint32_t sqeIdx, const uint64_t *baseAddrs,
        const uint64_t *memSizes, const uint32_t count, u64 beginTime);
    HcclResult ReportDbSqeProfiling_(uint8_t *dbSqePtr, size_t arrayIdx, uint32_t dbSqeIdx, const uint64_t *baseAddrs,
        const uint64_t *memSizes, const uint32_t count, Hccl::TaskParam *taskParam);

    // 统计当前cache entry的bytes开销
    uint64_t entryBytes_ = 0;

    // AddWqeArray时临时记录该段WQE数组对应的DbSqe的streamId, sqeIdx, 和profInfo;
    // 后续AddSqeArray时, 根据streamId才能确定对应的DbSqe在sqeArrayInfos_中的arrayIdx,
    //     从而确定DbSqeLocation并更新dbSqeLocInfoMap_;
    // 注意: 只有第一次cache miss时, 才会使用该map; 第一次算子展开完成后, 该map一定为空, 因此无需更新entryBytes_
    std::unordered_map<uint32_t, std::vector<DbSqeTmpInfo>> streamIdToDbSqeTmpInfoMap_;

    // 多段SQE数组: 每段SQE数组对应一次LaunchTask, 以及相应的RtsqA5指针
    std::vector<SqeArrayInfo> sqeArrayInfos_;

    // 多段WQE数组: 每段WQE数组对应多次ProcessOneWqe/ProcessOneWqeWithNotify (按256MiB切分, 但始终只对应**一个**DbSqe),
    //     以及相应的ubConnLite指针和DbSqeLocation
    std::vector<WqeTaskArrayInfo> wqeTaskArrayInfos_;

    // 维护DbSqeLocation-DbSqeProfAndRefreshInfo的映射 (只有profiling使能时, 才需要维护)
    // 注意: dbSqeLocInfoMap_不计入entryBytes_, 避免开启profiling与关闭profiling时aicpu task cache行为不一致
    std::unordered_map<DbSqeLocation, DbSqeProfAndRefreshInfo> dbSqeLocInfoMap_; // AddSqeArray时更新

    // 下发顺序
    std::vector<TaskArrayType> launchOrder_; // 大小一定为SQE+WQE数组之和

    // Cached memory ranges
    std::vector<uint64_t> cachedBaseAddrs_;
    std::vector<uint64_t> cachedMemSizes_;

    // 每个UbTransportLiteImplHandle 每段动态内存 对应的token信息
    std::unordered_map<UbTransportLiteImplHandle, std::vector<TokenInfo>> tokenInfosMap_;

    // 合并task-level config debug日志打印判断 (构造cache entry时设置)
    bool isTaskConfigDebug_ = false;
};

inline HcclResult AicpuTaskCacheEntry::RefreshSqeTasks_(
    const SqeArrayInfo &sqeArrayInfo, const uint64_t *baseAddrs, const uint64_t *memSizes, const uint32_t count)
{
    // sqe数组
    uint8_t *sqeArrayPtr = sqeArrayInfo.sqeArray;
    CHK_PTR_NULL(sqeArrayPtr);
    uint64_t sqeCount = sqeArrayInfo.sqeCount;
    RtsqA5 *rtsqA5Ptr = sqeArrayInfo.rtsqPtr;
    CHK_PTR_NULL(rtsqA5Ptr);
    const std::vector<AddrRefreshInfo>& sqeSrcAddrRefreshInfoArray = sqeArrayInfo.srcAddrRefreshInfoArray;
    const std::vector<AddrRefreshInfo>& sqeDstAddrRefreshInfoArray = sqeArrayInfo.dstAddrRefreshInfoArray;
    if (UNLIKELY(isTaskConfigDebug_)) {
        HCCL_CONFIG_DEBUG(HCCL_TASK, "[AicpuTaskCacheEntry][RefreshSqeTasks_] dump %llu cached SQEs in stream[%u]",
            sqeCount, rtsqA5Ptr->GetStreamId());
    }
    for (size_t sqeIdx = 0; sqeIdx < sqeCount; ++sqeIdx) {
        // 获取当前SQE的信息
        Rt91095StarsSqeHeader *sqeHeaderPtr = (Rt91095StarsSqeHeader *)sqeArrayPtr;
        const Rt91095StarsSqeType sqeType = static_cast<Rt91095StarsSqeType>(sqeHeaderPtr->type);
        const AddrRefreshInfo& srcAddrRefreshInfo = sqeSrcAddrRefreshInfoArray[sqeIdx];
        const AddrRefreshInfo& dstAddrRefreshInfo = sqeDstAddrRefreshInfoArray[sqeIdx];
        // 根据SQE type进行对应刷新 (task id始终要刷新; addr相关字段有条件刷新)
        switch (sqeType) {
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_WAIT:
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_NOTIFY_RECORD:
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_UBDMA:
                // 无地址字段, 直接跳过
                break;
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_SDMA: {
                Rt91095StarsMemcpySqe *memcpySqePtr = (Rt91095StarsMemcpySqe *)sqeArrayPtr;
                // 刷新地址
                if (srcAddrRefreshInfo.needRefresh) {
                    CHK_RET(RefreshTaskAddr_(memcpySqePtr->u.strideMode0.srcAddrLow, memcpySqePtr->u.strideMode0.srcAddrHigh,
                        srcAddrRefreshInfo, baseAddrs, memSizes, count, nullptr));
                }
                if (dstAddrRefreshInfo.needRefresh) {
                    CHK_RET(RefreshTaskAddr_(memcpySqePtr->u.strideMode0.dstAddrLow, memcpySqePtr->u.strideMode0.dstAddrHigh,
                        dstAddrRefreshInfo, baseAddrs, memSizes, count, nullptr));
                }
                break;
            }
            case Rt91095StarsSqeType::RT_91095_SQE_TYPE_WRITE_VALUE: {
                Rt91095StarsWriteValueSqe *writeValueSqePtr = (Rt91095StarsWriteValueSqe *)sqeArrayPtr;
                // 刷新地址
                if (dstAddrRefreshInfo.needRefresh) {
                    uint32_t addrLow = writeValueSqePtr->writeAddrLow;
                    uint32_t addrHigh = writeValueSqePtr->writeAddrHigh;
                    CHK_RET(RefreshTaskAddr_(addrLow, addrHigh,
                        dstAddrRefreshInfo, baseAddrs, memSizes, count, nullptr));
                    writeValueSqePtr->writeAddrLow = addrLow;
                    writeValueSqePtr->writeAddrHigh = addrHigh;
                }                
                break;
            }
            default:
                // sqe_build_a5.h中未使用的SQE类型, 告警后报错
                HCCL_ERROR("[AicpuTaskCacheEntry][RefreshSqeTasks_] unexpected sqeType[%u]", sqeType);
                return HCCL_E_INTERNAL;
        }

        // 刷新streamId, taskId
        rtsqA5Ptr->RefreshSqeHeaderTaskField(sqeHeaderPtr);

        // 按需打印刷新后的SQE内容
        if (UNLIKELY(isTaskConfigDebug_)) {
            HCCL_CONFIG_DEBUG(HCCL_TASK, "[AicpuTaskCacheEntry][RefreshSqeTasks_] %uth cached SQE in stream[%u]",
                sqeIdx, rtsqA5Ptr->GetStreamId());
            CHK_RET(AicpuTaskUtils::DumpSqeContent(sqeArrayPtr));
        }

        // 切换至下一个SQE
        sqeArrayPtr += AC_SQE_SIZE;
    }

    return HCCL_SUCCESS;
}

inline HcclResult AicpuTaskCacheEntry::RefreshTaskAddr_(uint32_t& addrLow, uint32_t& addrHigh,
    const AddrRefreshInfo& addrRefreshInfo, const uint64_t* baseAddrs, const uint64_t* memSizes, const uint32_t count,
    uint64_t* refreshedAddr) const
{
    CHK_PRT_RET(!addrRefreshInfo.needRefresh,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshTaskAddr_] addrRefreshInfo.needRefresh[%u] should be true",
            addrRefreshInfo.needRefresh),
        HCCL_E_PARA);

    // 拼接地址
    uint64_t addr = 0;
    AicpuTaskCacheEntry::CombineUint32ToUint64(addr, addrHigh, addrLow);

    // 校验memIdx
    const uint32_t memIdx = addrRefreshInfo.memIdx;
    CHK_PRT_RET(memIdx >= cachedBaseAddrs_.size() || memIdx >= cachedMemSizes_.size() || memIdx >= count,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshTaskAddr_] memIdx[%u] >= cachedBaseAddrs_.size[%u] / "
            "cachedMemSizes_.size[%u] / count[%u]",
            memIdx, cachedBaseAddrs_.size(), cachedMemSizes_.size(), count),
        HCCL_E_INTERNAL);

    // 校验memSize
    CHK_PRT_RET(cachedMemSizes_[memIdx] != memSizes[memIdx],
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshTaskAddr_] cachedMemSize[%u] != memSize[%u]",
            cachedMemSizes_[memIdx], memSizes[memIdx]),
        HCCL_E_INTERNAL);

    // 计算newAddr
    const uint64_t newAddr = baseAddrs[memIdx] + addrRefreshInfo.offset;
    AicpuTaskCacheEntry::SplitUint64ToUint32(newAddr, addrHigh, addrLow);

    HCCL_INFO("[AicpuTaskCacheEntry][RefreshTaskAddr_] refresh addr[0x%016llx] in memRange[0x%016llx, 0x%016llx] "
        "to newAddr[0x%016llx] in newMemRange[0x%016llx, 0x%016llx]",
        addr, cachedBaseAddrs_[memIdx], cachedBaseAddrs_[memIdx] + cachedMemSizes_[memIdx],
        newAddr, baseAddrs[memIdx], baseAddrs[memIdx] + memSizes[memIdx]);

    // 注意: 如果需要刷新地址, 刷新后的地址一定不是0
    CHK_PRT_RET(newAddr == 0,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshTaskAddr_] newAddr[0x%016llx] is 0", newAddr),
        HCCL_E_INTERNAL);

    // 按需返回newAddr
    if (refreshedAddr != nullptr) {
        *refreshedAddr = newAddr;
        HCCL_INFO("[AicpuTaskCacheEntry][RefreshTaskAddr_] set *refreshedAddr as newAddr[0x%016llx]", newAddr);
    }

    return HCCL_SUCCESS;
}

inline HcclResult AicpuTaskCacheEntry::LaunchSqeTasks_(const SqeArrayInfo &sqeArrayInfo)
{
    RtsqA5 *rtsqA5Ptr = sqeArrayInfo.rtsqPtr;
    CHK_PTR_NULL(rtsqA5Ptr);
    CHK_PTR_NULL(sqeArrayInfo.sqeArray);
    rtsqA5Ptr->LaunchNewTask(sqeArrayInfo.sqeArray, (u32)sqeArrayInfo.sqeCount);
    return HCCL_SUCCESS;
}

inline HcclResult AicpuTaskCacheEntry::RefreshWqeTasks_(WqeTaskArrayInfo &wqeTaskArrayInfo, const uint64_t* baseAddrs,
    const uint64_t* memSizes, const uint32_t count)
{
    // 逐个刷新地址
    std::vector<WqeTask>& wqeTasks = wqeTaskArrayInfo.wqeTaskArray;
    const std::vector<AddrRefreshInfo>& wqeLocAddrRefreshInfoArray = wqeTaskArrayInfo.locAddrRefreshInfoArray;
    const std::vector<AddrRefreshInfo>& wqeRmtAddrRefreshInfoArray = wqeTaskArrayInfo.rmtAddrRefreshInfoArray;
    UbTransportLiteImpl* ubTransportLitePtr = wqeTaskArrayInfo.ubTransportLiteImplPtr;
    CHK_PTR_NULL(ubTransportLitePtr);
    const uint64_t wqeCount = wqeTasks.size();
    if (UNLIKELY(isTaskConfigDebug_)) {
        HCCL_CONFIG_DEBUG(HCCL_TASK, "[AicpuTaskCacheEntry][RefreshWqeTasks_] dump %llu cached WQEs in jetty[%u, %u, %u]",
            wqeCount, wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetDieId(),
            wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetFuncId(),
            wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetJettyId());
    }
    for (size_t wqeIdx = 0; wqeIdx < wqeCount; wqeIdx++) {
        WqeTask& wqeTask = wqeTasks[wqeIdx];
        const AddrRefreshInfo& locAddrRefreshInfo = wqeLocAddrRefreshInfoArray[wqeIdx];
        const AddrRefreshInfo& rmtAddrRefreshInfo = wqeRmtAddrRefreshInfoArray[wqeIdx];

        // 根据WQE类型刷新对应地址字段及token id/value
        UdmaSqeCommon* wqeCommonPtr = (UdmaSqeCommon*)(&wqeTask);
        const uint8_t wqeCode = static_cast<uint8_t>(wqeCommonPtr->opcode); // opcode来自于UdmaSqOpcode, 一定在uint8范围内
        switch (wqeCode) {
            case UdmaSqOpcode::UDMA_OPC_READ: // UdmaSqeWrite
                // normal read

                // 如果需要刷新loc地址信息
                if (locAddrRefreshInfo.needRefresh) {
                    // 刷新loc addr
                    uint64_t newLocAddr = 0;
                    CHK_RET(RefreshTaskAddr_(wqeTask.wqeWrite.u.sge.dataAddrLow, wqeTask.wqeWrite.u.sge.dataAddrHigh,
                        locAddrRefreshInfo, baseAddrs, memSizes, count, &newLocAddr));
                    
                    // 根据刷新后的loc addr, 刷新loc token id (注意: loc不需要刷新token value)
                    CHK_RET(RefreshWqeLocTokenId_(wqeTask.wqeWrite.u.sge.tokenId, locAddrRefreshInfo, ubTransportLitePtr));
                }

                // 如果需要刷新rmt地址信息
                if (rmtAddrRefreshInfo.needRefresh) {
                    // 刷新rmt addr
                    uint64_t newRmtAddr = 0;
                    CHK_RET(RefreshTaskAddr_(wqeTask.wqeWrite.comm.rmtAddrLow, wqeTask.wqeWrite.comm.rmtAddrHigh,
                        rmtAddrRefreshInfo, baseAddrs, memSizes, count, &newRmtAddr));

                    // 根据刷新后的rmt addr, 刷新rmt token id/value
                    uint32_t rmtObjId = wqeTask.wqeWrite.comm.rmtObjId;
                    uint32_t rmtTokenValue = wqeTask.wqeWrite.comm.rmtTokenValue;
                    CHK_RET(RefreshWqeRmtTokenIdAndValue_(rmtObjId, rmtTokenValue,
                        rmtAddrRefreshInfo, ubTransportLitePtr));
                    wqeTask.wqeWrite.comm.rmtObjId = rmtObjId;
                    wqeTask.wqeWrite.comm.rmtTokenValue = rmtTokenValue;
                }

                break;
            case UdmaSqOpcode::UDMA_OPC_WRITE: { // UdmaSqeWrite
                const uint32_t inlineEn = wqeTask.wqeWrite.comm.inlineEn;
                if (inlineEn) { // inline write
                    // 注意: inline write使用WriteWqe实现notify功能 (类似A3使用WriteValue实现notify功能)
                    // 因为notify token id/value以及notify addr不会改变, 因此inline write无需刷新WQE
                    if (UNLIKELY(rmtAddrRefreshInfo.needRefresh)) {
                        // 打印地址刷新信息
                        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeTasks_] inline write should not refresh rmt addr: "
                            "rmtAddrRefreshInfo.needRefresh[%d] rmtAddrRefreshInfo.memIdx[%u]",
                            rmtAddrRefreshInfo.needRefresh, rmtAddrRefreshInfo.memIdx);

                        // 校验memIdx
                        CHK_PRT_RET(rmtAddrRefreshInfo.memIdx >= cachedBaseAddrs_.size() ||
                            rmtAddrRefreshInfo.memIdx >= cachedMemSizes_.size(),
                            HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeTasks_] invalid memIdx[%u] >= "
                                "cachedBaseAddrs_.size[%u] or cachedMemSizes_.size[%u]",
                                rmtAddrRefreshInfo.memIdx, cachedBaseAddrs_.size(), cachedMemSizes_.size()),
                            HCCL_E_INTERNAL);

                        // 打印地址信息
                        uint64_t rmtAddr = 0;
                        AicpuTaskCacheEntry::CombineUint32ToUint64(rmtAddr, wqeTask.wqeWrite.comm.rmtAddrHigh,
                            wqeTask.wqeWrite.comm.rmtAddrLow);
                        const uint64_t cachedBaseAddr = cachedBaseAddrs_[rmtAddrRefreshInfo.memIdx];
                        const uint64_t cachedMemSize = cachedMemSizes_[rmtAddrRefreshInfo.memIdx];
                        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeTasks_] rmtAddr[0x%016llx] "
                            "cachedBaseAddr[0x%016llx] endAddr[0x%016llx] memSize[%llu]",
                            rmtAddr, cachedBaseAddr, cachedBaseAddr + cachedMemSize, cachedMemSize);
                        
                        return HCCL_E_INTERNAL;
                    }
                } else { // normal write or write reduce
                    // 如果需要刷新loc地址信息
                    if (locAddrRefreshInfo.needRefresh) {
                        // 刷新loc addr
                        uint64_t newLocAddr = 0;
                        CHK_RET(RefreshTaskAddr_(wqeTask.wqeWrite.u.sge.dataAddrLow, wqeTask.wqeWrite.u.sge.dataAddrHigh,
                            locAddrRefreshInfo, baseAddrs, memSizes, count, &newLocAddr));

                        // 根据刷新后的loc addr, 刷新loc token id (注意: loc不需要刷新token value)
                        CHK_RET(RefreshWqeLocTokenId_(wqeTask.wqeWrite.u.sge.tokenId, locAddrRefreshInfo, ubTransportLitePtr));
                    }

                    // 如果需要刷新rmt地址信息
                    if (rmtAddrRefreshInfo.needRefresh) {
                        // 刷新rmt addr
                        uint64_t newRmtAddr = 0;
                        CHK_RET(RefreshTaskAddr_(wqeTask.wqeWrite.comm.rmtAddrLow, wqeTask.wqeWrite.comm.rmtAddrHigh,
                            rmtAddrRefreshInfo, baseAddrs, memSizes, count, &newRmtAddr));

                        // 根据刷新后的rmt addr, 刷新rmt token id/value
                        uint32_t rmtObjId = wqeTask.wqeWrite.comm.rmtObjId;
                        uint32_t rmtTokenValue = wqeTask.wqeWrite.comm.rmtTokenValue;
                        CHK_RET(RefreshWqeRmtTokenIdAndValue_(rmtObjId, rmtTokenValue,
                            rmtAddrRefreshInfo, ubTransportLitePtr));
                        wqeTask.wqeWrite.comm.rmtObjId = rmtObjId;
                        wqeTask.wqeWrite.comm.rmtTokenValue = rmtTokenValue;
                    }
                }

                break;
            }
            case WRITE_WITH_NOTIFY_OPCODE: // UdmaSqeWriteWithNotify
                // write with notify (对于给定slice的最后一个UB chunk)

                // 如果需要刷新loc地址信息
                if (locAddrRefreshInfo.needRefresh) {
                    // 刷新loc addr
                    uint64_t newLocAddr = 0;
                    CHK_RET(RefreshTaskAddr_(wqeTask.wqeWriteWithNotify.localU.sge.dataAddrLow,
                        wqeTask.wqeWriteWithNotify.localU.sge.dataAddrHigh,
                        locAddrRefreshInfo, baseAddrs, memSizes, count, &newLocAddr));
                    
                    // 根据刷新后的loc addr, 刷新loc token id (注意: loc不需要刷新token value)
                    CHK_RET(RefreshWqeLocTokenId_(wqeTask.wqeWriteWithNotify.localU.sge.tokenId, locAddrRefreshInfo,
                        ubTransportLitePtr));
                }

                // 如果需要刷新rmt地址信息
                if (rmtAddrRefreshInfo.needRefresh) {
                    // 刷新rmt addr
                    uint64_t newRmtAddr = 0;
                    CHK_RET(RefreshTaskAddr_(wqeTask.wqeWriteWithNotify.comm.rmtAddrLow,
                        wqeTask.wqeWriteWithNotify.comm.rmtAddrHigh,
                        rmtAddrRefreshInfo, baseAddrs, memSizes, count, &newRmtAddr));

                    // 根据刷新后的rmt addr, 刷新rmt token id/value
                    uint32_t rmtObjId = wqeTask.wqeWriteWithNotify.comm.rmtObjId;
                    uint32_t rmtTokenValue = wqeTask.wqeWriteWithNotify.comm.rmtTokenValue;
                    CHK_RET(RefreshWqeRmtTokenIdAndValue_(rmtObjId, rmtTokenValue,
                        rmtAddrRefreshInfo, ubTransportLitePtr));
                    wqeTask.wqeWriteWithNotify.comm.rmtObjId = rmtObjId;
                    wqeTask.wqeWriteWithNotify.comm.rmtTokenValue = rmtTokenValue;
                }

                break;
            default:
                // ub_conn_lite.cc中未使用的WQE类型, 告警后报错
                HCCL_ERROR("[AicpuTaskCacheEntry][UpdateWqeAddrRefreshInfo_] unexpected wqeCode[%u]", wqeCode);
                return HCCL_E_INTERNAL;
        } // switch(wqeCode)

        // 按需打印刷新后的WQE内容
        if (UNLIKELY(isTaskConfigDebug_)) {
            HCCL_CONFIG_DEBUG(HCCL_TASK, "[AicpuTaskCacheEntry][SubmitCacheEntry] %uth cached WQE in jetty[%u, %u, %u]",
                wqeIdx, wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetDieId(),
                wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetFuncId(),
                wqeTaskArrayInfo.ubConnLitePtr->GetUbJettyLiteId().GetJettyId());
            CHK_RET(AicpuTaskUtils::DumpWqeContent(reinterpret_cast<const uint8_t*>(&wqeTask)));
        }
    }

    return HCCL_SUCCESS;
}

inline HcclResult AicpuTaskCacheEntry::RefreshWqeLocTokenId_(uint32_t& tokenId, const AddrRefreshInfo& addrRefreshInfo,
    UbTransportLiteImpl* ubTransportLitePtr) const
{
    CHK_PRT_RET(!addrRefreshInfo.needRefresh,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeLocTokenId_] addrRefreshInfo.needRefresh[%u] should be true",
            addrRefreshInfo.needRefresh),
        HCCL_E_PARA);

    CHK_PTR_NULL(ubTransportLitePtr);

    // 当前UbTransportLiteImpl在对应内存上, 一定已经提前获取了locTokenId
    std::unordered_map<UbTransportLiteImplHandle, std::vector<TokenInfo>>::const_iterator constIter =
        tokenInfosMap_.find(ubTransportLitePtr);
    CHK_PRT_RET(constIter == tokenInfosMap_.end(),
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeLocTokenId_] ubTransportLitePtr[%p] not found in tokenInfosMap_",
            ubTransportLitePtr),
        HCCL_E_INTERNAL);
    const TokenInfo& tokenInfo = constIter->second[addrRefreshInfo.memIdx];

    CHK_PRT_RET(!tokenInfo.needLocTokenIdFlag,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeLocTokenId_] needLocTokenIdFlag is false"),
        HCCL_E_INTERNAL);

    // 刷新loc token id
    HCCL_INFO("[AicpuTaskCacheEntry][RefreshWqeLocTokenId_] refresh loc tokenId from %u to %u",
        tokenId, tokenInfo.locTokenId);
    tokenId = tokenInfo.locTokenId;

    return HCCL_SUCCESS;
}

inline HcclResult AicpuTaskCacheEntry::RefreshWqeRmtTokenIdAndValue_(uint32_t& tokenId, uint32_t& tokenValue,
    const AddrRefreshInfo& addrRefreshInfo, UbTransportLiteImpl* ubTransportLitePtr) const
{
    CHK_PRT_RET(!addrRefreshInfo.needRefresh,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeRmtTokenIdAndValue_] addrRefreshInfo.needRefresh[%u] should be true",
            addrRefreshInfo.needRefresh),
        HCCL_E_PARA);

    // 当前UbTransportLiteImpl在对应内存上, 一定已经提前获取了rmtTokenId/Value
    std::unordered_map<UbTransportLiteImplHandle, std::vector<TokenInfo>>::const_iterator constIter =
        tokenInfosMap_.find(ubTransportLitePtr);
    CHK_PRT_RET(constIter == tokenInfosMap_.end(),
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeRmtTokenIdAndValue_] ubTransportLitePtr[%p] not found in tokenInfosMap_",
            ubTransportLitePtr),
        HCCL_E_INTERNAL);
    const TokenInfo& tokenInfo = constIter->second[addrRefreshInfo.memIdx];
    CHK_PRT_RET(!tokenInfo.needRmtTokenIdAndValueFlag,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshWqeRmtTokenIdAndValue_] needRmtTokenIdAndValueFlag is false"),
        HCCL_E_INTERNAL);

    // 刷新remote token id/value
    HCCL_INFO("[AicpuTaskCacheEntry][RefreshWqeRmtTokenIdAndValue_] refresh rmt tokenId from %u to %u, "
        "rmt tokenValue from %u to %u",
        tokenId, tokenInfo.rmtTokenId, tokenValue, tokenInfo.rmtTokenValue);
    tokenId = tokenInfo.rmtTokenId;
    tokenValue = tokenInfo.rmtTokenValue;

    return HCCL_SUCCESS;
}

inline HcclResult AicpuTaskCacheEntry::LaunchWqeTasks_(WqeTaskArrayInfo &wqeTaskArrayInfo)
{
    // 逐个下发WQE
    std::vector<WqeTask>& wqeTasks = wqeTaskArrayInfo.wqeTaskArray;
    UbConnLite* ubConnLitePtr = wqeTaskArrayInfo.ubConnLitePtr; // 注意: AddWqeArray时已校验非空
    const size_t wqeCount = wqeTasks.size();
    for (size_t wqeIdx = 0; wqeIdx < wqeCount; wqeIdx++) {
        WqeTask& wqeTask = wqeTasks[wqeIdx];

        // 根据WQE类型下发 (下发过程中会更新ubConnLitePtr中的pi)
        UdmaSqeCommon* wqeCommonPtr = (UdmaSqeCommon*)(&wqeTask);
        const uint8_t wqeCode = static_cast<uint8_t>(wqeCommonPtr->opcode); // opcode来自于UdmaSqOpcode, 一定在uint8范围内
        switch (wqeCode) {
            case UdmaSqOpcode::UDMA_OPC_READ: // UdmaSqeWrite
                // normal read
                ubConnLitePtr->LaunchOneWqe(&wqeTask.wqeWrite, UdmaSqOpcode::UDMA_OPC_READ);
                break;
            case UdmaSqOpcode::UDMA_OPC_WRITE: // UdmaSqeWrite
                // inline write, normal write, or write reduce
                ubConnLitePtr->LaunchOneWqe(&wqeTask.wqeWrite, UdmaSqOpcode::UDMA_OPC_WRITE);
                break;
            case WRITE_WITH_NOTIFY_OPCODE: // UdmaSqeWriteWithNotify
                // write with notify (对于给定slice的最后一个UB chunk)
                ubConnLitePtr->LaunchOneWqeWithNotify(&wqeTask.wqeWriteWithNotify, WRITE_WITH_NOTIFY_OPCODE);
                break;
            default:
                // ub_conn_lite.cc中未使用的WQE类型, 告警后报错
                HCCL_ERROR("[AicpuTaskCacheEntry][LaunchWqeTasks_] unexpected wqeCode[%u]", wqeCode);
                return HCCL_E_INTERNAL;
        }
    }

    return HCCL_SUCCESS;
}

inline HcclResult AicpuTaskCacheEntry::RefreshDbSqe_(WqeTaskArrayInfo &wqeTaskArrayInfo)
{
    // 获取pi
    UbConnLite* ubConnLitePtr = wqeTaskArrayInfo.ubConnLitePtr; // 注意: AddWqeArray时已校验非空
    const uint16_t pi = ubConnLitePtr->GetPi();

    // 校验dbSqeLocation
    const DbSqeLocation& dbSqeLocation = wqeTaskArrayInfo.dbSqeLocation;
    CHK_PRT_RET(dbSqeLocation.sqeArrayIdx >= sqeArrayInfos_.size(),
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshDbSqe_] dbSqeLocation.sqeArrayIdx[%u] >= sqeArrayInfos_.size[%u]",
            dbSqeLocation.sqeArrayIdx, sqeArrayInfos_.size()),
        HCCL_E_PARA);
    const uint64_t sqeCount = sqeArrayInfos_[dbSqeLocation.sqeArrayIdx].sqeCount;
    CHK_PRT_RET(dbSqeLocation.dbSqeIdx >= sqeCount,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshDbSqe_] dbSqeLocation.dbSqeIdx[%u] >= sqeCount[%u]",
            dbSqeLocation.dbSqeIdx, sqeCount),
        HCCL_E_PARA);
    
    // 校验SQE type
    CHK_PTR_NULL(sqeArrayInfos_[dbSqeLocation.sqeArrayIdx].sqeArray);
    uint8_t* sqePtr = sqeArrayInfos_[dbSqeLocation.sqeArrayIdx].sqeArray + dbSqeLocation.dbSqeIdx * AC_SQE_SIZE;
    Rt91095StarsSqeHeader* sqeHeaderPtr = (Rt91095StarsSqeHeader*)sqePtr;
    const Rt91095StarsSqeType sqeType = static_cast<Rt91095StarsSqeType>(sqeHeaderPtr->type);
    CHK_PRT_RET(sqeType != Rt91095StarsSqeType::RT_91095_SQE_TYPE_UBDMA,
        HCCL_ERROR("[AicpuTaskCacheEntry][RefreshDbSqe_] dbSqeLocation[%u, %u] sqeType[%u] != RT_91095_SQE_TYPE_UBDMA",
            dbSqeLocation.sqeArrayIdx, dbSqeLocation.dbSqeIdx, static_cast<uint8_t>(sqeType)),
        HCCL_E_PARA);

    // 更新SQE pi value
    Rt91095StarsUbdmaDBmodeSqe *dbSqePtr = (Rt91095StarsUbdmaDBmodeSqe *)sqePtr;
    dbSqePtr->piValue1 = pi;

    // 注意: UbTransportLiteImpl只针对WQE按需构造TaskParam上报profiling, DB SQE无需上报profiling

    HCCL_INFO("[AicpuTaskCacheEntry][RefreshDbSqe_] update pi[%u] at dbSqeLocation[%u, %u]",
        pi, dbSqeLocation.sqeArrayIdx, dbSqeLocation.dbSqeIdx);

    return HCCL_SUCCESS;
}

} // namespace hcomm

#endif // HCOMM_AICPU_TASK_CACHE_ENTRY_H
