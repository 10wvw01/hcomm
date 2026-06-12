/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software; you can redistribute it and/or modify it under the terms of the CANN Open Software License Agreement.
 */
#include "rank_graph_v1.h"

namespace hccl {
RankGraphV1::RankGraphV1(const std::string& rankTable) {
    ParseRankTable(rankTable);
}

void RankGraphV1::ParseRankTable(const std::string& rankTable) {
    // 解析rankTable文件
}

uint32_t RankGraphV1::GetRankId() const {
    return myRankId_;
}

uint32_t RankGraphV1::GetRankSize() const {
    return totalRanks_;
}
}
