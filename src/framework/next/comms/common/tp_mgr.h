/**
聽* Copyright (c) 2025 Huawei Technologies Co., Ltd.
聽* This program is free software, you can redistribute it and/or modify it under the terms and conditions of
聽* CANN Open Software License Agreement Version 2.0 (the "License").
聽* Please refer to the License for details. You may not use this file except in compliance with the License.
聽* THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
聽* INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY, OR FITNESS FOR A PARTICULAR PURPOSE.
聽* See LICENSE in the root of the software repository for the full text of the License.
聽*/

#ifndef TP_MGR_H
#define TP_MGR_H

#include <cstdint>
#include <functional>
#include <mutex>
#include <vector>
#include <unordered_map>

#include "hccl_types.h"
#include "hcomm_adapter_hccp.h"
#include "hccp_tp.h"
#include "orion_adpt_utils.h"
#include "env_config/env_config.h"

namespace hcomm {

// ==================== TA 妗ｄ綅鏄犲皠琛?====================
// TA 鑺墖鎸′綅 = hw_value / 8
// 鎸′綅 0 (0-7):   512ms
// 鎸′綅 1 (8-15):  1000ms (1s)
// 鎸′綅 2 (16-23): 8000ms (8s)
// 鎸′綅 3 (24-31): 32000ms (32s)
// 鍚勬尅浣嶅搴旂殑鏈€灏忕‖浠堕厤缃€?constexpr uint8_t TA_HW_GEAR0_BASE = 0;
constexpr uint8_t TA_HW_GEAR1_BASE = 8;
constexpr uint8_t TA_HW_GEAR2_BASE = 16;
constexpr uint8_t TA_HW_GEAR3_BASE = 24;

constexpr uint8_t TA_GEAR_INDEX_0 = 0;
constexpr uint8_t TA_GEAR_INDEX_1 = 1;
constexpr uint8_t TA_GEAR_INDEX_2 = 2;
constexpr uint8_t TA_GEAR_INDEX_3 = 3;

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

using GetTpInfoParam = struct GetTpInfoParamDef {
    CommAddr locAddr{};
    CommAddr rmtAddr{};
    TpProtocol tpProtocol{TpProtocol::CTP};
    /// 鍙備笌 TP/SL 鍒嗙粍涓庣紦瀛橀敭锛?鈥?锛夛紝杩炴帴渚у凡褰掍竴鍖?    uint32_t qos{EnvConfig::UB_QOS_DEFAULT};
    /// 闈?0 鏃朵笌 sl_available 鎺ㄥ鐨?M 鍙?min 浣滀负鍙敤妗ｄ綅鏁颁笂闄?    uint32_t slLevelCount{0};
    /// 鐜洖绛夊満鏅細棣?TPID + 鎺╃爜鍐呮渶灏?SL
    bool loopFirstTpLowestSl{false};
    /// 浠?CCU 璁惧鐜洖 GetTpInfo锛氫笌閫氫俊鍩?hcclQos 瑙ｈ€︼紝SL 鏉ヨ嚜 GetTpAttr.slBitmap锛涘啓鍥?SL 缁?HrtRaSetTpAttrAsync锛圚DC锛?    bool ccuLoopbackGetTpInfo{false};

    explicit GetTpInfoParamDef() = default;
    GetTpInfoParamDef(const CommAddr &locAddr, const CommAddr &rmtAddr, TpProtocol tpProtocol)
        : locAddr(locAddr), rmtAddr(rmtAddr), tpProtocol(tpProtocol) {}

    std::string Describe() const {
        Hccl::IpAddress locIpAddr{}, rmtIpAddr{};
        (void)CommAddrToIpAddress(locAddr, locIpAddr);
        (void)CommAddrToIpAddress(rmtAddr, rmtIpAddr);
        return Hccl::StringFormat(
            "RaUbGetTpInfoParam[locAddr=%s, rmtAddr=%s, tpProtocol=%s, qos=%u, loopFirstTpLowestSl=%d, ccuLoop=%d]",
            locIpAddr.Describe().c_str(), rmtIpAddr.Describe().c_str(), tpProtocol.Describe().c_str(), qos,
            static_cast<int>(loopFirstTpLowestSl), static_cast<int>(ccuLoopbackGetTpInfo));
    }
};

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
    explicit TpInfo(const TpHandle handle)
        : tpHandle(handle) {}
};

struct TpAttrInfo {
    struct TpAttr tpAttr{0};

    TpAttrInfo() = default;
    TpAttrInfo(const struct TpAttr &attr)
        : tpAttr(attr) {}
};

using GetTpAttrParam = struct GetTpAttrParamDef {
    TpHandle tpHandle{0};
    uint32_t attrBitmap{0};

    explicit GetTpAttrParamDef() = default;
    GetTpAttrParamDef(const TpHandle tpHandle, const uint32_t attrBitmap)
        : tpHandle(tpHandle), attrBitmap(attrBitmap){};

    std::string Describe() const {
        return Hccl::StringFormat("GetTpAttrParam[tpHandle=0x%llx, attrBitmap=0x%x]",
            tpHandle, attrBitmap);
    }
};


class TpMgr {
public:
    static TpMgr &GetInstance(const uint32_t devicePhyId);
    HcclResult GetTpInfo(const GetTpInfoParam &param, TpInfo &tpInfo);
    HcclResult GetTpAttr(const GetTpAttrParam &param, TpAttrInfo &tpAttrInfo, CtxHandle ctxHandle);
    // unimport jetty 浼?URMA 閿€姣?tp 璧勬簮锛宧ccl 閰嶅鍒犻櫎璁板綍
    HcclResult ReleaseTpInfo(const GetTpInfoParam &param, const TpInfo &tpInfo);
    HcclResult ReleaseTpAttr(const TpHandle tpHandle, const TpAttrInfo &tpAttrInfo);
    static HcclResult GetTpTotalTimeout(const TpAttrInfo &tpAttrInfo, uint32_t &tpTimeOutMs);
    static uint8_t CalcTaTimeout(const TpAttrInfo &tpAttrInfo);

private:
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
    * handle: 寮傛鎺ュ彛璋冪敤handle锛岀敤浜庢煡璇㈠鐞嗙粨鏋?    * tpInfoNum: 鏌ヨ鍒扮殑TP淇℃伅涓暟锛屽綋鍓嶄负澶嶇敤TP锛屽彧浼氱敵璇?涓?    * dataBuffer: 鏌ヨ鍒扮殑TP淇℃伅鏁版嵁锛屽師濮嬫暟鎹繚鐣欑紦鍐插尯
    */
    enum class ReqPhase : uint8_t { WAIT_LIST = 0, WAIT_TP_ATTR = 1 };

    struct RequestCtx {
        ReqPhase phase{ReqPhase::WAIT_LIST};
        RequestHandle handle{0};
        uint32_t tpInfoNum{0};
        std::vector<char> dataBuffer;
        TpAttr tpAttr{};
        uint32_t tpAttrBitmap{0};
    };

    struct TpAttrRequestCtx {
        RequestHandle handle{0};
        struct TpAttr tpAttr{0};
    };

    using TpAttrCtxMap = std::unordered_map<TpHandle, TpAttrCtx>;
    using TpAttrReqCtxMap = std::unordered_map<TpHandle, TpAttrRequestCtx>;

    /// 涓夌骇绱㈠紩锛氬厛鎸夋湰绔?IP锛屽啀鎸夊绔?IP锛屾渶鍚庢寜 QoS 妗ｏ紙0鈥?锛屼笌 GetTpInfo/TP-SL 绛栫暐閲岀敤鐨勬。浣嶄竴鑷达級銆?    using InfoQosMap = std::unordered_map<uint32_t, TpInfoCtx>;
    using InfoRmtMap = std::unordered_map<Hccl::IpAddress, InfoQosMap>;
    using InfoCtxMap = std::unordered_map<Hccl::IpAddress, InfoRmtMap>;
    using ReqQosMap = std::unordered_map<uint32_t, RequestCtx>;
    using ReqRmtMap = std::unordered_map<Hccl::IpAddress, ReqQosMap>;
    using ReqCtxMap = std::unordered_map<Hccl::IpAddress, ReqRmtMap>;

private:
    TpMgr() = default;
    ~TpMgr() = default;
    TpMgr(const TpMgr &that) = delete;
    TpMgr &operator=(const TpMgr &that) = delete;

    HcclResult FindAndGetTpInfo(const GetTpInfoParam &param, TpInfo &tpInfo);
    HcclResult FindAndGetTpAttr(const TpHandle tpHandle, TpAttrInfo &tpAttrInfo);
    HcclResult LookupInfoCtxEntry(InfoCtxMap &infoMap, const Hccl::IpAddress &locAddr, const Hccl::IpAddress &rmtAddr,
        QosKey qosKey, InfoCtxMap::iterator &lit, InfoRmtMap::iterator &rit, InfoQosMap::iterator &qosIt) const;
    HcclResult PollGetTpInfoReqCtx(std::unique_lock<std::mutex> &reqCtxLock, const GetTpInfoParam &param, TpInfo &tpInfo);
    HcclResult BeginGetTpInfoListRequest(const GetTpInfoParam &param, ReqQosMap &qosMap, QosKey qosKey);
    HcclResult AdvanceGetTpInfoWaitList(const GetTpInfoParam &param, RequestCtx &reqCtx, ReqQosMap &qosMap,
        ReqQosMap::iterator it, std::unique_lock<std::mutex> &reqCtxLock, TpInfo &tpInfo);

    HcclResult StartGetTpInfoListRequest(const GetTpInfoParam &param, RequestCtx &reqCtx) const;
    HcclResult StartGetTpAttrForFirstTp(const GetTpInfoParam &param, RequestCtx &reqCtx) const;
    HcclResult StartGetTpAttrRequest(const GetTpAttrParam &param, TpAttrRequestCtx &reqCtx, CtxHandle ctxHandle) const;
    HcclResult BuildTpInfoAndCommitQosAttr(const GetTpInfoParam &param, const RequestCtx &reqCtx,
        const struct HccpTpInfo *baseInfoPtr, uint32_t tpListIndex, uint32_t mappedSl, TpInfo &tmpTpInfo);
    HcclResult CommitTpInfoToCache(const GetTpInfoParam &param, TpInfo tmpTpInfo, TpInfo &tpInfo);
    HcclResult HandleCompletedRequest(RequestCtx reqCtx, const GetTpInfoParam &param, TpInfo &tpInfo);
    HcclResult HandleCompletedTpAttrRequest(const TpAttrRequestCtx reqCtx, const TpHandle tpHandle,
        TpAttrInfo &tpAttrInfo);

    InfoCtxMap &GetInfoCtxMap(const TpProtocol tpProtocol);
    ReqCtxMap  &GetReqCtxMap(const TpProtocol tpProtocol);
    std::mutex &GetInfoCtxMutex(const TpProtocol tpProtocol);
    std::mutex &GetReqCtxMutex(const TpProtocol tpProtocol);

private:
    bool initFlag_{false};
    uint32_t devPhyId_{0};

    InfoCtxMap ctpInfoMap_;
    ReqCtxMap  ctpReqMap_;

    InfoCtxMap rtpInfoMap_;
    ReqCtxMap  rtpReqMap_;

    InfoCtxMap uboeInfoMap_;
    ReqCtxMap  uboeReqMap_;

    TpAttrCtxMap tpAttrCtxMap_;
    TpAttrReqCtxMap tpAttrReqCtxMap_;

    std::mutex ctpInfoMutex_;
    std::mutex ctpReqMutex_;

    std::mutex rtpInfoMutex_;
    std::mutex rtpReqMutex_;

    std::mutex uboeInfoMutex_;
    std::mutex uboeReqMutex_;

    std::mutex tpAttrCtxMutex_;
    std::mutex tpAttrReqMutex_;
};

} // namespace hcomm

#endif // TP_MGR_H
