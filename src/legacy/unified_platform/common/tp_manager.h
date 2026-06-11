/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the "License").
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef HCCLV2_TP_MANAGER_H
#define HCCLV2_TP_MANAGER_H

#include <cstdint>
#include <functional>
#include <mutex>
#include <vector>
#include <unordered_map>

#include "hccl_types.h"
#include "ip_address.h"
#include "orion_adapter_hccp.h"

namespace Hccl {

constexpr uint8_t TA_GEAR_INDEX_0 = 0;
constexpr uint8_t TA_GEAR_INDEX_1 = 1;
constexpr uint8_t TA_GEAR_INDEX_2 = 2;
constexpr uint8_t TA_GEAR_INDEX_3 = 3;

constexpr uint8_t TA_HW_GEAR0_BASE = 0;
constexpr uint8_t TA_HW_GEAR1_BASE = 8;
constexpr uint8_t TA_HW_GEAR2_BASE = 16;
constexpr uint8_t TA_HW_GEAR3_BASE = 24;

static constexpr uint32_t TA_TIMEOUT_MS_GEAR0 = 512;
static constexpr uint32_t TA_TIMEOUT_MS_GEAR1 = 1000;
static constexpr uint32_t TA_TIMEOUT_MS_GEAR2 = 8000;
static constexpr uint32_t TA_TIMEOUT_MS_GEAR3 = 32000;

constexpr uint8_t AT_GEAR_MIN = 0;
constexpr uint8_t AT_GEAR_MAX = 3;
constexpr uint8_t AT_GEAR_DEFAULT = 2;
constexpr uint32_t AT_TIMEOUT_MAP[4] = {16, 128, 1000, 4000};

/// 涓?GetTpInfo / ReleaseTpInfo 涓?info銆乺eq 涓ょ骇 map 鐨?qos 閿竴鑷达紙param.qos 浣?8 浣嶏級
using QosKey = uint32_t;

/*
 * TP淇℃伅锛屽綋鍓嶇敵璇稵pHandle锛屼笉鎰熺煡鍏蜂綋TP淇℃伅锛屽綋鍓嶄粎鏀寔TP涓嶤TP
 * tpHandle: 瀵瑰簲绠℃帶闈㈢殑TPID涓庣浉鍏宠祫婧愶紝URMA閫氳繃寮曠敤璁℃暟绠＄悊鐢宠鍜岄攢姣乀P
 */
using TpHandle = uint64_t;
struct TpInfo {
    TpHandle tpHandle{0};
    uint32_t mappedJettyPriority{0};
    bool hasMappedJettyPriority{false};

    TpInfo() = default;
    TpInfo(const TpHandle handle)
        : tpHandle(handle) {}
};

struct TpAttrInfo {
    struct TpAttr tpAttr{0};

    TpAttrInfo() = default;
    TpAttrInfo(const struct TpAttr &attr)
        : tpAttr(attr) {}
};

struct GetTpAttrParam {
    TpHandle tpHandle{0};
    uint32_t attrBitmap{0};

    GetTpAttrParam() = default;
    GetTpAttrParam(const TpHandle handle, const uint32_t bitmap)
        : tpHandle(handle), attrBitmap(bitmap) {}

    std::string Describe() const {
        return Hccl::StringFormat("GetTpAttrParam[tpHandle=0x%llx, attrBitmap=0x%x]",
            tpHandle, attrBitmap);
    }
};

class TpManager {
public:
    static TpManager &GetInstance(const int32_t deviceLogicId);
    void Init();
    /// `isSync==true`锛氫富浠?HostUb 鍚屾璺緞锛圙etByAddr + `RaUbGetTpInfo`锛夛紱榛樿 `false` 璧板紓姝?+ QoS/SL 閫昏緫銆?    HcclResult GetTpInfo(const RaUbGetTpInfoParam &param, TpInfo &tpInfo, bool isSync = false);
    // unimport jetty 浼?URMA 閿€姣?tp 璧勬簮锛宧ccl 閰嶅鍒犻櫎璁板綍
    HcclResult ReleaseTpInfo(const RaUbGetTpInfoParam &param, const TpInfo &tpInfo);
    HcclResult GetTpAttr(const GetTpAttrParam &param, TpAttrInfo &tpAttrInfo, RdmaHandle rdmaHandle);
    HcclResult ReleaseTpAttr(const TpHandle tpHandle, const TpAttrInfo &tpAttrInfo);

    static HcclResult GetTpTotalTimeout(const TpAttrInfo &tpAttrInfo, uint32_t &tpTimeOutMs);
    static uint8_t CalcTaTimeout(const TpAttrInfo &tpAttrInfo);
    static uint32_t TaHwValueToMs(uint8_t hwValue);
    static uint8_t FindMinTaHwValue(uint32_t tpTotalTimeoutMs);

    void SetIsHost();

private:
    bool initFlag{false};
    bool isHost{false};
    uint32_t devLogicId{0};
    uint32_t devPhyId{0};

    struct TpInfoCtx {
        TpInfo tpInfo{};
        uint32_t useCnt{0};

        TpInfoCtx() = default;
        TpInfoCtx(const TpInfo &info, const uint32_t cnt)
            : tpInfo(info), useCnt(cnt) {}
    };

    struct TpAttrCtx {
        TpAttrInfo tpAttrInfo{};
        uint32_t useCnt{0};
        
        TpAttrCtx() = default;
        TpAttrCtx(const TpAttrInfo &info, const uint32_t cnt)
            : tpAttrInfo(info), useCnt(cnt) {}
    };

    /*
    * Request涓婁笅鏂囷紝淇濆瓨鏌ヨTP淇℃伅鐩稿叧璋冪敤寮傛鎺ュ彛鍑哄弬
    * handle: 寮傛鎺ュ彛璋冪敤handle锛岀敤浜庢煡璇㈠鐞嗙粨鏋?    * tpInfoNum: 鏌ヨ鍒扮殑TP淇℃伅涓暟锛屽綋鍓嶄负澶嶇敤TP锛屽彧浼氱敵璇?涓?    * isSync: 涓庝富浠撲竴鑷达紱true 鏃惰蛋鍚屾 `RaUbGetTpInfo`锛屼笉鍙備笌寮傛 handle 杞銆?    * dataBuffer: 鏌ヨ鍒扮殑TP淇℃伅鏁版嵁锛屽師濮嬫暟鎹繚鐣欑紦鍐插尯
    */
    struct RequestCtx {
        enum class ReqPhase : uint8_t { WAIT_LIST = 0, WAIT_TP_ATTR = 1 };
        ReqPhase phase{ReqPhase::WAIT_LIST};
        RequestHandle handle{0};
        uint32_t tpInfoNum{0};
        bool isSync{false};
        std::vector<char_t> dataBuffer;
        TpAttr tpAttr{};
        uint32_t tpAttrBitmap{0};
    };

    struct TpAttrRequestCtx {
        RequestHandle handle{0};
        struct TpAttr tpAttr{0};
    };

    /// 涓夌骇绱㈠紩锛氬厛鎸夋湰绔?IP锛屽啀鎸夊绔?IP锛屾渶鍚庢寜 QoS 閿紙`QosKey`锛歚param.qos & 0xFF`锛屼笌 next `TpMgr` 涓€鑷达級銆?    using InfoQosMap = std::unordered_map<uint32_t, TpInfoCtx>;
    using InfoRmtMap = std::unordered_map<IpAddress, InfoQosMap>;
    using InfoCtxMap = std::unordered_map<IpAddress, InfoRmtMap>;
    using ReqQosMap = std::unordered_map<uint32_t, RequestCtx>;
    using ReqRmtMap = std::unordered_map<IpAddress, ReqQosMap>;
    using ReqCtxMap = std::unordered_map<IpAddress, ReqRmtMap>;

    using TpAttrCtxMap = std::unordered_map<TpHandle, TpAttrCtx>;
    using TpAttrReqCtxMap = std::unordered_map<TpHandle, TpAttrRequestCtx>;

    InfoCtxMap ctpInfoMap;
    ReqCtxMap  ctpReqMap;

    InfoCtxMap tpInfoMap;
    ReqCtxMap  tpReqMap;

    InfoCtxMap uboeInfoMap;
    ReqCtxMap  uboeReqMap;

    TpAttrCtxMap tpAttrCtxMap;
    TpAttrReqCtxMap tpAttrReqCtxMap;

    std::mutex ctpInfoMutex;
    std::mutex ctpReqMutex;

    std::mutex tpInfoMutex;
    std::mutex tpReqMutex;

    std::mutex uboeInfoMutex;
    std::mutex uboeReqMutex;

    std::mutex tpAttrCtxMutex;
    std::mutex tpAttrReqMutex;

    TpManager() = default;
    ~TpManager() = default;
    TpManager(const TpManager &that) = delete;
    TpManager &operator=(const TpManager &that) = delete;

    HcclResult FindAndGetTpInfo(const RaUbGetTpInfoParam &param, TpInfo &tpInfo);
    HcclResult PollGetTpInfoReqCtx(std::unique_lock<std::mutex> &reqCtxLock, const RaUbGetTpInfoParam &param,
        TpInfo &tpInfo, bool isSync);
    HcclResult AdvanceDeviceWaitListPhase(const RaUbGetTpInfoParam &param, RequestCtx &reqCtx, ReqQosMap &qosReqMap,
        ReqQosMap::iterator it, std::unique_lock<std::mutex> &reqCtxLock, TpInfo &tpInfo);
    HcclResult FinishGetTpInfoFromReq(ReqQosMap &qosReqMap, ReqQosMap::iterator it,
        std::unique_lock<std::mutex> &reqCtxLock, const RaUbGetTpInfoParam &param, TpInfo &tpInfo, bool withSlPolicy);
    void StartGetTpInfoListRequest(const RaUbGetTpInfoParam &param, RequestCtx &reqCtx, bool isSync) const;
    HcclResult FindAndGetTpAttr(const TpHandle tpHandle, TpAttrInfo &tpAttrInfo);
    HcclResult StartGetTpAttrRequest(const GetTpAttrParam &param, TpAttrRequestCtx &reqCtx, RdmaHandle rdmaHandle) const;
    HcclResult HandleCompletedTpAttrRequest(const TpAttrRequestCtx reqCtx, const TpHandle tpHandle,
        TpAttrInfo &tpAttrInfo);

    void StartGetTpAttrForFirstTpDevice(const RaUbGetTpInfoParam &param, RequestCtx &reqCtx);
    HcclResult HandleCompletedRequest(RequestCtx reqCtx, const RaUbGetTpInfoParam &param, TpInfo &tpInfo,
        bool withSlPolicy);
    HcclResult MapTpInfoFromTpAttr(const RaUbGetTpInfoParam &param, const RequestCtx &reqCtx, TpInfo &outTpInfo);

    bool CheckRequestResult(RequestHandle &reqHandle) const;
    InfoCtxMap &GetInfoCtxMap(const TpProtocol tpProtocol);
    ReqCtxMap  &GetReqCtxMap(const TpProtocol tpProtocol);
    std::mutex &GetInfoCtxMutex(const TpProtocol tpProtocol);
    std::mutex &GetReqCtxMutex(const TpProtocol tpProtocol);
};

} // namespace Hccl

#endif // HCCLV2_TP_MANAGER_H
