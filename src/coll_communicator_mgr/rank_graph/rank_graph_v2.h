/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software; you can redistribute it and/or modify it under the terms of the CANN Open Software License Agreement.
 * rank_graph_v2.h: 新架构简化版RankGraphV2，继承自新架构RankGraph。
 * 支持两种构造方式：
 *   1. (rankTable, topoFile) - 从配置文件解析
 *   2. (void* rankGraphPtr) - 包装现有950 Communicator的RankGraph对象
 */
#ifndef RANK_GRAPH_V2_H
#define RANK_GRAPH_V2_H

#include "rank_graph.h"

namespace hccl {
class RankGraphV2 : public RankGraph {
public:
    RankGraphV2(const std::string& rankTable, const std::string& topoFile);
    RankGraphV2(void* rankGraphPtr);
    ~RankGraphV2() override = default;

    uint32_t GetRankId() const override;
    uint32_t GetRankSize() const override;

private:
    void ParseRankTable(const std::string& rankTable);
    void ParseTopoFile(const std::string& topoFile);
    void* rankGraphPtr_{nullptr};
};
}
#endif // RANK_GRAPH_V2_H
