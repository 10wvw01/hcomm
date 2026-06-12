/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software; you can redistribute it and/or modify it under the terms of the CANN Open Software License Agreement.
 * rank_graph_v1.h: 新架构简化版RankGraphV1，继承自新架构RankGraph。
 */
#ifndef RANK_GRAPH_V1_H
#define RANK_GRAPH_V1_H

#include "rank_graph.h"

namespace hccl {
class RankGraphV1 : public RankGraph {
public:
    explicit RankGraphV1(const std::string& rankTable);
    ~RankGraphV1() override = default;

    uint32_t GetRankId() const override;
    uint32_t GetRankSize() const override;

private:
    void ParseRankTable(const std::string& rankTable);
};
}
#endif // RANK_GRAPH_V1_H
