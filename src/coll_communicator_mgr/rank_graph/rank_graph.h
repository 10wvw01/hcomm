/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software, you can redistribute it and/or modify it under the terms and conditions of
 * CANN Open Software License Agreement Version 2.0 (the License).
 * Please refer to the License for details. You may not use this file except in compliance with the License.
 * THIS SOFTWARE IS PROVIDED ON AN AS IS BASIS, WITHOUT WARRANTIES OF ANY KIND, EITHER EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT, MERCHANTABILITY OR FITNESS FOR A PARTICULAR PURPOSE.
 * See LICENSE in the root of the software repository for the full text of the License.
 */
#ifndef RANK_GRAPH_NEW_H
#define RANK_GRAPH_NEW_H

#include <memory>
#include <vector>
#include <string>
#include "hccl/hccl_res.h"
#include "hccl/hccl_rank_graph.h"

namespace hccl {
class RankGraph {
public:
    virtual ~RankGraph() = default;

    // Simplified core interface
    virtual uint32_t GetRankId() const = 0;
    virtual uint32_t GetRankSize() const = 0;

    // Compatibility wrappers for old-style API (non-virtual, delegate to new methods)
    HcclResult GetRankId(uint32_t *rank) {
        if (rank == nullptr) { return HCCL_E_PTR; }
        *rank = GetRankId();
        return HCCL_SUCCESS;
    }
    HcclResult GetRankSize(uint32_t *rankSize) {
        if (rankSize == nullptr) { return HCCL_E_PTR; }
        *rankSize = GetRankSize();
        return HCCL_SUCCESS;
    }

    // Stub implementations for old-style methods (return HCCL_E_NOT_SUPPORT)
    virtual HcclResult GetDevicePort(uint32_t rank, uint32_t *devPort) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetListenPort(uint32_t rank, uint32_t *listenPort, uint32_t locType) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetRankGraphInfo(uint32_t type, void **graph, uint32_t *len) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetLinks(uint32_t netLayer, uint32_t srcRank, uint32_t dstRank, CommLink **linkList, uint32_t *listSize) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetNetLayers(uint32_t **netLayers, uint32_t *netLayerNum) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetInstTopoTypeByNetLayer(uint32_t netLayer, CommTopo *topoType) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetInstSizeByNetLayer(uint32_t netLayer, uint32_t *rankNum) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetInstRanksByNetLayer(uint32_t netLayer, uint32_t **rankList, uint32_t *rankNum) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetInstSizeListByNetLayer(uint32_t netLayer, uint32_t **instSizeList, uint32_t *listSize) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetDeviceId(uint32_t rankId, uint32_t *deviceId) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetEndpointInfo(uint32_t rankId, const EndpointDesc *endPointDesc, EndpointAttr endpointAttr, uint32_t infoLen, void *info) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetTopoInstsByLayer(uint32_t netLayer, uint32_t **topoInsts, uint32_t *topoInstNum) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetTopoType(uint32_t netLayer, uint32_t topoInstId, CommTopo *topoType) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetRanksByTopoInst(uint32_t netLayer, uint32_t topoInstId, uint32_t **ranks, uint32_t *rankNum) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetEndpointNum(uint32_t netLayer, uint32_t topoInstId, uint32_t *num) { return HCCL_E_NOT_SUPPORT; }
    virtual HcclResult GetEndpointDesc(uint32_t netLayer, uint32_t topoInstId, uint32_t *descNum, EndpointDesc *endpointDesc) { return HCCL_E_NOT_SUPPORT; }

    static std::shared_ptr<RankGraph> CreateRankGraph(const std::string& rankTable,
        const std::string& topoFile = "");

protected:
    uint32_t myRankId_{};
    uint32_t totalRanks_{};
};
}
#endif // RANK_GRAPH_NEW_H
