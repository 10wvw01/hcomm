/**
 * Copyright (c) 2025 Huawei Technologies Co., Ltd.
 * This program is free software; you can redistribute it and/or modify it under the terms of the CANN Open Software License Agreement.
 */
#include "rank_graph.h"
#include "rank_graph_v1.h"
#include "rank_graph_v2.h"

namespace hccl {
std::shared_ptr<RankGraph> RankGraph::CreateRankGraph(const std::string &rankTable, const std::string &topoFile)
{
    if (topoFile.empty()) {
        return std::make_shared<RankGraphV1>(rankTable);
    } else {
        return std::make_shared<RankGraphV2>(rankTable, topoFile);
    }
}
}
