/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
 * Description: ccu device jetty context manager v2 define file
 * Create: 2025-02-07
 */

#ifndef CCU_JETTY_CTX_MGR_V2_H
#define CCU_JETTY_CTX_MGR_V2_H

#include <vector>
#include <unordered_map>

#include "ccu_jetty_ctx_mgr.h"

#include "ip_address.h"
#include "ccu_res_specs.h"

namespace hcomm {

struct JettyCtxGroup {
    uint32_t startJettyCtxId{0};
    uint32_t startTaJettyId{0};
    uint32_t useCnt{0};  // 记录对应channel是否已经全部释放
    bool configured{false}; // 记录是否已经配置jettyCtx表
};

class CcuJettyCtxMgrV2 : public CcuJettyCtxMgr {
public:
    CcuJettyCtxMgrV2(const int32_t devLogicId, const uint8_t dieId, const uint32_t devPhyId);

    CcuJettyCtxMgrV2() = default;
    ~CcuJettyCtxMgrV2() override = default;
    
    HcclResult Init() override;
    HcclResult Alloc(const uint32_t feId, const uint32_t jettyNum, const uint32_t sqSize,
        std::vector<JettyInfo>& jettyInfos) final;
    HcclResult Config(const uint32_t feId, const std::vector<JettyInfo> &jettyInfos,
        const std::vector<JettyCfg>& jettyCfgs) final;
    HcclResult Release(const uint32_t feId, const std::vector<JettyInfo> &jettyInfos) final;

private:
    CcuChannelJettyMap channelJettyMap{8, 1}; // 默认配比8:1
    std::vector<JettyCtxGroup> ctxGroups_ {};
    HcclResult CheckCtxGroupsByFeId(const uint32_t feId);
};

}; // namespace hcomm

#endif
