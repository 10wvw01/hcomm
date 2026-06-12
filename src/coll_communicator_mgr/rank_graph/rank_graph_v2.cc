/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software; you can redistribute it and/or modify it under the terms of the CANN Open Software License Agreement.
 */
#include "rank_graph_v2.h"
#include "hccl/hccl_res.h"

namespace hccl {
RankGraphV2::RankGraphV2(const std::string& rankTable, const std::string& topoFile) {
    ParseRankTable(rankTable);
    ParseTopoFile(topoFile);
}

RankGraphV2::RankGraphV2(void* rankGraphPtr) : rankGraphPtr_(rankGraphPtr) {
    // 包装现有950 Communicator的RankGraph对象
    // rankId和rankSize通过rankGraphPtr_查询获取
}

void RankGraphV2::ParseRankTable(const std::string& rankTable) {
    // 解析rankTable文件
}

void RankGraphV2::ParseTopoFile(const std::string& topoFile) {
    // 解析topoFile
}

uint32_t RankGraphV2::GetRankId() const {
    if (rankGraphPtr_ != nullptr) {
        // 通过950 Communicator的RankGraph对象获取rankId
        // TODO: 实现从void*到950 RankGraph接口的调用
        uint32_t rankId = 0;
        return rankId;
    }
    return myRankId_;
}

uint32_t RankGraphV2::GetRankSize() const {
    if (rankGraphPtr_ != nullptr) {
        // 通过950 Communicator的RankGraph对象获取rankSize
        // TODO: 实现从void*到950 RankGraph接口的调用
        uint32_t rankSize = 0;
        return rankSize;
    }
    return totalRanks_;
}
}
