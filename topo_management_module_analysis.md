# HCCL 拓扑管理模块分析文档

## 元数据

- **分析日期**：2026-06-24
- **分析版本**：v1.0
- **核心代码路径**：
  - `src/coll_communicator_mgr/rank_graphs/rank_graph_v2.h` / `rank_graph_v2.cc`
  - `src/coll_communicator_mgr/rank_graphs/rank_graph_base.h`
  - `src/legacy/ascend950/interface/rank_graph_interface.h` / `rank_graph_interface.cc`
  - `src/legacy/ascend950/framework/topo/new_topo_builder/rank_graph/rank_gph.h`
  - `include/hccl/hccl_rank_graph.h`
  - `src/coll_communicator_mgr/api_c_adpt/coll_comm_rank_graph_a_adpt.cc`
- **关联文档**：`new_topo_builder_analysis.md`（拓扑构建子系统分析）
- **平台**：Ascend 950 (CANN)

---

## 目录

- [1. 模块概述](#1-模块概述)
- [2. 分层架构](#2-分层架构)
- [3. 核心类与委托关系](#3-核心类与委托关系)
- [4. RankGraph 对外提供的接口](#4-rankgraph-对外提供的接口)
- [5. 接口输入输出详解](#5-接口输入输出详解)
- [6. RankGraph 的创建与生命周期](#6-rankgraph-的创建与生命周期)
- [7. 外部模块调用分析](#7-外部模块调用分析)
- [8. 两种消费模式](#8-两种消费模式)
- [9. 关键类型映射](#9-关键类型映射)
- [10. 时序图](#10-时序图)
- [11. 总结](#11-总结)

---

## 1. 模块概述

HCCL 拓扑管理模块是集合通信库中负责**拓扑信息的存储、查询与暴露**的子系统。它在 `new_topo_builder`（拓扑构建子系统，详见 `new_topo_builder_analysis.md`）产出的逻辑 Rank 图之上，封装了一层**抽象接口**，供 HCCL 通信运行时、DFX（诊断）模块以及用户态 API 共享同一份拓扑数据。

本文在 `new_topo_builder_analysis.md` 已有的拓扑构建流程基础上，重点补充：

1. `RankGraph`（特指 `hccl::RankGraphV2`）对外提供的接口及其输入输出；
2. 其他模块调用这些接口的具体位置与使用方式；
3. 拓扑管理模块在构建层与消费层之间的桥接设计。

> **术语约定**：本文中 `Hccl::RankGraph`（命名空间 `Hccl`）指 `new_topo_builder` 模块产出的核心逻辑图数据结构（`rank_gph.h`）；`hccl::RankGraph`（命名空间 `hccl`）指对外抽象基类（`rank_graph_base.h`）；`hccl::RankGraphV2` 指该基类在 A5/950 平台的具体实现。三者通过 pImpl 模式串联。

---

## 2. 分层架构

拓扑管理模块采用**分层委托**设计，从底层数据到用户 API 共 6 层：

| 层次 | 类/文件 | 命名空间 | 职责 |
|---|---|---|---|
| ① 核心逻辑图 | `Hccl::RankGraph`<br>`rank_gph.h` | `Hccl` | 拓扑构建产物，持有 peers/netInstances/links，提供路径查找、子图创建等核心查询 |
| ② 接口适配器 | `Hccl::IRankGraph`<br>`rank_graph_interface.h/.cc` | `Hccl` | 包装 `Hccl::RankGraph*`（void\*），将内部类型（NetType/TopoType/Path）转换为外部类型（CommTopo/CommLink） |
| ③ 抽象基类 | `hccl::RankGraph`<br>`rank_graph_base.h` | `hccl` | 定义对外接口契约（纯虚函数），屏蔽平台差异 |
| ④ 具体实现 | `hccl::RankGraphV2`<br>`rank_graph_v2.h/.cc` | `hccl` | A5/950 平台实现，pImpl 委托给 `Hccl::IRankGraph` |
| ⑤ C API 适配 | `coll_comm_rank_graph_a_adpt.cc` | 全局 | 实现 `HcclRankGraph*` 系列 C 函数，从通信域获取 `RankGraph*` 并调用虚接口 |
| ⑥ 用户 C API | `HcclRankGraphGet*`<br>`hccl_rank_graph.h` | extern "C" | 对外发布的拓扑查询 API |

```
用户代码
   │  调用 HcclRankGraphGetLinks / HcclRankGraphGetLayers / ...
   ▼
⑥  HcclRankGraphGet* (include/hccl/hccl_rank_graph.h)
   │
   ▼
⑤  coll_comm_rank_graph_a_adpt.cc   ── 从 HcclComm 取出 hccl::RankGraph*
   │
   ▼
④  hccl::RankGraphV2 (rank_graph_v2.cc)   ── pImpl 转发
   │
   ▼
③  hccl::RankGraph 抽象基类 (rank_graph_base.h)
   │
   ▼
②  Hccl::IRankGraph (rank_graph_interface.cc)   ── void* 还原 + 类型转换
   │
   ▼
①  Hccl::RankGraph (rank_gph.h)   ── new_topo_builder 产物，真正的图查询
```

### 2.1 与 new_topo_builder 的衔接

`new_topo_builder` 模块（`RankGraphBuilder::Build`）产出的是 ① 层的 `Hccl::RankGraph` 对象。拓扑管理模块通过 `HcclCommunicator::GetRankGraphV2` 将其以 `void*` 形式导出，再由 `RankGraphV2` 构造函数包装为 ③④ 层的抽象接口对象，实现"构建一次、多处消费"。

---

## 3. 核心类与委托关系

### 3.1 hccl::RankGraph（抽象基类）

定义于 `rank_graph_base.h:23`，是所有平台拓扑查询接口的契约。关键设计：

- 定义 3 个网络层常量：`HCCL_NETLAYER_0/1/2`（服务器内 / 服务器间 / 超节点间）。
- 纯虚接口（必须实现）：`GetRankGraphInfo`、`GetLinks`、`GetNetLayers`、`GetInstTopoTypeByNetLayer`、`GetInstSizeByNetLayer`、`GetInstRanksByNetLayer`、`GetInstSizeListByNetLayer`、`GetDeviceId`、`GetEndpointInfo`。
- 带默认实现接口（返回 `HCCL_E_NOT_SUPPORT`）：`GetRankId`、`GetRankSize`、`GetDevicePort`、`GetListenPort`、`GetHeterogMode`。
- `Init` 为遗留接口（V1 使用），V2 通过构造函数注入。

### 3.2 hccl::RankGraphV2（A5/950 实现）

定义于 `rank_graph_v2.h:16`，继承 `hccl::RankGraph`，采用 **pImpl 惯用法**：

```cpp
class RankGraphV2 : public RankGraph {
private:
    std::unique_ptr<Hccl::IRankGraph> pImpl;   // 桥接到 new_topo_builder 产物
};
```

- 构造函数 `RankGraphV2(void *rankGraphPtr)` 接收 `Hccl::RankGraph*` 裸指针（以 void\* 传递，跨模块解耦）。
- 所有接口方法仅做一行转发：`return pImpl->XXX(...)`，自身不含业务逻辑。
- `GetListenPort` 是唯一有分支逻辑的方法：根据 `EndpointLocType`（DEVICE/HOST）分别调用 `pImpl->GetDevicePort` 或 `pImpl->GetHostPort`（`rank_graph_v2.cc:35`）。
- 额外暴露 4 个 V2 专属接口（非基类虚函数）：`GetTopoInstsByLayer`、`GetTopoType`、`GetRanksByTopoInst`、`GetEndpointNum`、`GetEndpointDesc`，C API 适配层通过 `static_cast<RankGraphV2*>` 调用。

### 3.3 Hccl::IRankGraph（接口适配器）

定义于 `rank_graph_interface.h:20`，是真正的"翻译层"。其核心职责：

1. **指针还原**：`static_cast<RankGraph *>(rankGraphPtr_)` 将 void\* 还原为 `Hccl::RankGraph*`。
2. **类型映射**：将内部枚举 `Hccl::NetType` / `Hccl::TopoType` 映射为对外枚举 `CommTopo`。
3. **数据结构转换**：将 `Hccl::NetInstance::Path`（含 Link/ConnInterface）转换为扁平的 `CommLink` 数组（含 EndpointDesc/CommAddr），见 `InsertInnerLink` / `InsertClosLinks`。
4. **内存托管**：内部维护多个 `std::vector`（`linkListVec_`、`rankListVec_`、`netLayersVec_` 等）作为输出缓冲，返回 `.data()` 指针给调用方，保证指针在对象生命周期内有效（但重复调用会使前次结果失效，参见 API 文档约束）。

---

## 4. RankGraph 对外提供的接口

下表汇总 `hccl::RankGraphV2` 的全部 public 接口。标记"基类"表示在 `rank_graph_base.h` 中声明为虚函数；"V2 专属"表示仅 `RankGraphV2` 提供，需 `static_cast` 调用。

| # | 接口 | 基类/V2专属 | 简述 |
|---|---|---|---|
| 1 | `GetRankId` | 基类 | 获取本 rank 的 ID |
| 2 | `GetRankSize` | 基类 | 获取通信域总 rank 数 |
| 3 | `GetLinks` | 基类 | 查询指定网络层两 rank 间的通信链路列表 |
| 4 | `GetRankGraphInfo` | 基类 | 获取底层 RankGraph 原始指针（用于 DFX 直访） |
| 5 | `GetNetLayers` | 基类 | 获取本 rank 参与的所有网络层编号 |
| 6 | `GetInstTopoTypeByNetLayer` | 基类 | 查询指定层的网络拓扑类型 |
| 7 | `GetInstSizeByNetLayer` | 基类 | 查询本 rank 在指定层所在 netInstance 的 rank 数 |
| 8 | `GetInstRanksByNetLayer` | 基类 | 查询本 rank 在指定层所在 netInstance 的全部 rank 列表 |
| 9 | `GetInstSizeListByNetLayer` | 基类 | 查询指定层所有 netInstance 的 size 列表 |
| 10 | `GetDevicePort` | 基类 | 查询指定 rank 的设备端通信端口 |
| 11 | `GetListenPort` | 基类 | 查询指定 rank 的监听端口（按设备/主机位置） |
| 12 | `GetDeviceId` | 基类 | 查询指定 rank 的物理设备 ID |
| 13 | `GetTopoInstsByLayer` | V2 专属 | 查询本 rank 在指定层的拓扑实例 ID 列表 |
| 14 | `GetTopoType` | V2 专属 | 查询指定拓扑实例的拓扑类型 |
| 15 | `GetRanksByTopoInst` | V2 专属 | 查询指定拓扑实例包含的 rank 列表 |
| 16 | `GetEndpointNum` | V2 专属 | 查询指定拓扑实例的端点数量 |
| 17 | `GetEndpointDesc` | V2 专属 | 查询指定拓扑实例的端点描述符列表 |
| 18 | `GetEndpointInfo` | 基类 | 查询指定端点的拓扑属性（带宽系数/Die ID/位置） |

---

## 5. 接口输入输出详解

### 5.1 GetRankId

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetRankId(uint32_t *rank)` |
| 输入 | 无 |
| 输出 | `rank`：本 rank 的全局 rank ID |
| 委托链 | `IRankGraph::GetRankId` → `Hccl::RankGraph::GetMyRank()` |
| 代码位置 | `rank_graph_v2.cc:48`；`rank_graph_interface.cc:19` |

### 5.2 GetRankSize

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetRankSize(uint32_t *rankSize)` |
| 输入 | 无 |
| 输出 | `rankSize`：通信域内 rank 总数 |
| 委托链 | `IRankGraph::GetRankSize` → `Hccl::RankGraph::GetRankSize()` |
| 代码位置 | `rank_graph_v2.cc:24`；`rank_graph_interface.cc:27` |

### 5.3 GetLinks

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetLinks(uint32_t netLayer, uint32_t srcRank, uint32_t dstRank, CommLink **linkList, uint32_t *listSize)` |
| 输入 | `netLayer`：网络层编号；`srcRank`：源 rank；`dstRank`：目的 rank |
| 输出 | `linkList`：`CommLink` 数组指针（库内托管，勿释放）；`listSize`：链路数 |
| 委托链 | `IRankGraph::GetLinks` → `Hccl::RankGraph::GetPaths(netLayer, src, dst)` → 逐 Path 调用 `InsertInnerLink`（Peer2Peer）或 `InsertClosLinks`（CLOS）转换为 `CommLink` |
| 转换逻辑 | 对每条 `NetInstance::Link` 的每个 `LinkProtocol` 生成一个 `CommLink`，填充 src/dst 的 `EndpointDesc`（IP 地址、协议、位置、设备物理 ID）和 `linkAttr`（协议、跳数） |
| 代码位置 | `rank_graph_v2.cc:53`；`rank_graph_interface.cc:312` |
| 约束 | 同一通信域重复调用会使前次 `linkList` 失效，调用方应及时拷贝 |

### 5.4 GetRankGraphInfo

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetRankGraphInfo(GraphType type, void **graph, uint32_t *len)` |
| 输入 | `type`：图类型枚举（`RANK_GRAPH_910_93` / `RANK_GRAPH_910_95`，定义于 `hccl_independent_common.h:22`） |
| 输出 | `graph`：底层 `Hccl::RankGraph*` 原始指针（以 void\* 返回）；`len`：`sizeof(Hccl::RankGraph)` |
| 委托链 | `IRankGraph::GetRankGraphInfo` → 直接返回 `rankGraphPtr_`（注意：V2 实现忽略了 `type` 参数） |
| 用途 | 供 DFX 模块（集群监控、任务异常）绕过抽象层直接访问底层图细节 |
| 代码位置 | `rank_graph_v2.cc:59`；`rank_graph_interface.cc:57` |

### 5.5 GetNetLayers

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetNetLayers(uint32_t **netLayers, uint32_t *netLayerNum)` |
| 输入 | 无 |
| 输出 | `netLayers`：网络层编号数组（库内托管）；`netLayerNum`：层数 |
| 委托链 | `IRankGraph::GetNetLayers` → `Hccl::RankGraph::GetLevels(myRank)`（返回 set）→ 转为 vector |
| 代码位置 | `rank_graph_v2.cc:69`；`rank_graph_interface.cc:78` |

### 5.6 GetInstTopoTypeByNetLayer

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetInstTopoTypeByNetLayer(uint32_t netLayer, CommTopo *topoType)` |
| 输入 | `netLayer`：网络层编号 |
| 输出 | `topoType`：`CommTopo` 枚举（CLOS / 1DMESH / 910_93 / A2AXSERVER / CUSTOM） |
| 委托链 | → `Hccl::RankGraph::GetNetType(netLayer)` → 通过 `netTypeMap` 将 `NetType` 映射为 `CommTopo` |
| 映射表 | CLOS→COMM_TOPO_CLOS；MESH_1D→COMM_TOPO_1DMESH；A3_SERVER→COMM_TOPO_910_93；A2_AX_SERVER→COMM_TOPO_A2AXSERVER；TOPO_FILE_DESC→COMM_TOPO_CUSTOM |
| 代码位置 | `rank_graph_v2.cc:74`；`rank_graph_interface.cc:91` |

### 5.7 GetInstSizeByNetLayer

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetInstSizeByNetLayer(uint32_t netLayer, uint32_t *rankNum)` |
| 输入 | `netLayer` |
| 输出 | `rankNum`：本 rank 在该层所在 netInstance 的 rank 总数 |
| 委托链 | → `Hccl::RankGraph::GetLocalInstSize(netLayer)` |
| 代码位置 | `rank_graph_v2.cc:79`；`rank_graph_interface.cc:118` |

### 5.8 GetInstRanksByNetLayer

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetInstRanksByNetLayer(uint32_t netLayer, uint32_t **rankList, uint32_t *rankNum)` |
| 输入 | `netLayer` |
| 输出 | `rankList`：rank ID 数组（库内托管）；`rankNum`：数量 |
| 委托链 | → `Hccl::RankGraph::GetLocalInstRanks(netLayer, rankListVec_, num)` |
| 代码位置 | `rank_graph_v2.cc:84`；`rank_graph_interface.cc:133` |

### 5.9 GetInstSizeListByNetLayer

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetInstSizeListByNetLayer(uint32_t netLayer, uint32_t **instSizeList, uint32_t *listSize)` |
| 输入 | `netLayer` |
| 输出 | `instSizeList`：该层每个 netInstance 的 size 组成的数组（库内托管）；`listSize`：netInstance 个数 |
| 委托链 | → `Hccl::RankGraph::GetNetInstanceList(netLayer, instSizeVec_, size)` |
| 代码位置 | `rank_graph_v2.cc:89`；`rank_graph_interface.cc:151` |

### 5.10 GetDevicePort

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetDevicePort(const uint32_t rank, uint32_t *devPort)` |
| 输入 | `rank`：目标 rank ID |
| 输出 | `devPort`：该 rank 的设备侧通信端口 |
| 委托链 | `IRankGraph::GetDevicePort` → `Hccl::RankGraph::GetPeer(rank)->GetDevicePort()` |
| 代码位置 | `rank_graph_v2.cc:29`；`rank_graph_interface.cc:35` |

### 5.11 GetListenPort

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetListenPort(const uint32_t rank, uint32_t *listenPort, EndpointLocType locType)` |
| 输入 | `rank`：目标 rank ID；`locType`：端点位置（`ENDPOINT_LOC_TYPE_DEVICE` / `ENDPOINT_LOC_TYPE_HOST`） |
| 输出 | `listenPort`：监听端口 |
| 实现逻辑 | `RankGraphV2` 自身分发：DEVICE→`pImpl->GetDevicePort`；HOST→`pImpl->GetHostPort`（后者调用 `GetPeer(rank)->GetHostPort()`） |
| 代码位置 | `rank_graph_v2.cc:35` |

### 5.12 GetDeviceId

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetDeviceId(uint32_t rankId, uint32_t *deviceId)` |
| 输入 | `rankId` |
| 输出 | `deviceId`：物理设备 ID |
| 委托链 | → `Hccl::RankGraph::GetPeer(rankId)->GetDeviceId()` |
| 代码位置 | `rank_graph_v2.cc:64`；`rank_graph_interface.cc:66` |

### 5.13 GetTopoInstsByLayer（V2 专属）

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetTopoInstsByLayer(uint32_t netLayer, uint32_t** topoInsts, uint32_t* topoInstNum)` |
| 输入 | `netLayer` |
| 输出 | `topoInsts`：本 rank 在该层的拓扑实例 ID 数组（库内托管）；`topoInstNum`：数量 |
| 委托链 | → `Hccl::RankGraph::GetTopoInstsByLayer(netLayer, topoInstsVec_, num)` |
| 代码位置 | `rank_graph_v2.cc:94`；`rank_graph_interface.cc:357` |

### 5.14 GetTopoType（V2 专属）

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetTopoType(const uint32_t netLayer, const uint32_t topoInstId, CommTopo* topoType)` |
| 输入 | `netLayer`；`topoInstId`：拓扑实例 ID |
| 输出 | `topoType`：`CommTopo` 枚举 |
| 委托链 | → `Hccl::RankGraph::GetTopoType(netLayer, topoInstId, type)` → 通过 `topoTypeMap` 将 `Hccl::TopoType` 映射为 `CommTopo` |
| 代码位置 | `rank_graph_v2.cc:99`；`rank_graph_interface.cc:375` |

### 5.15 GetRanksByTopoInst（V2 专属）

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetRanksByTopoInst(const uint32_t netLayer, const uint32_t topoInstId, uint32_t** ranks, uint32_t* rankNum)` |
| 输入 | `netLayer`；`topoInstId` |
| 输出 | `ranks`：该拓扑实例包含的 rank ID 数组（库内托管）；`rankNum`：数量 |
| 委托链 | → `Hccl::RankGraph::GetRanksByTopoInst(netLayer, topoInstId, ranksVec_, num)` |
| 代码位置 | `rank_graph_v2.cc:104`；`rank_graph_interface.cc:406` |

### 5.16 GetEndpointNum（V2 专属）

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetEndpointNum(uint32_t netLayer, uint32_t topoInstId, uint32_t *num)` |
| 输入 | `netLayer`；`topoInstId` |
| 输出 | `num`：端点数量 |
| 委托链 | → `Hccl::RankGraph::GetEndpointNum(netLayer, topoInstId, num)` |
| 代码位置 | `rank_graph_v2.cc:109`；`rank_graph_interface.cc:428` |

### 5.17 GetEndpointDesc（V2 专属）

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetEndpointDesc(uint32_t netLayer, uint32_t topoInstId, uint32_t *descNum, EndpointDesc *endpointDesc)` |
| 输入 | `netLayer`；`topoInstId`；`descNum`：调用方期望获取的数量（须先由 `GetEndpointNum` 得到）；`endpointDesc`：调用方分配的数组 |
| 输出 | `descNum`：实际填充数量；`endpointDesc`：端点描述符数组 |
| 内存约定 | 数组内存由调用方管理（与其它返回指针的接口不同） |
| 委托链 | → `Hccl::RankGraph::GetEndpointDesc(netLayer, topoInstId, descNum, endpointDesc)` |
| 代码位置 | `rank_graph_v2.cc:114`；`rank_graph_interface.cc:446` |

### 5.18 GetEndpointInfo

| 项 | 内容 |
|---|---|
| 签名 | `HcclResult GetEndpointInfo(uint32_t rankId, const EndpointDesc *endPointDesc, EndpointAttr endpointAttr, uint32_t infoLen, void *info)` |
| 输入 | `rankId`：所属 rank；`endPointDesc`：端点描述符（由 `GetEndpointDesc` 获取）；`endpointAttr`：属性类型（`ENDPOINT_ATTR_BW_COEFF` / `ENDPOINT_ATTR_DIE_ID` / `ENDPOINT_ATTR_LOCATION`）；`infoLen`：缓冲区大小（须等于属性类型大小） |
| 输出 | `info`：属性值缓冲区 |
| 委托链 | → `Hccl::RankGraph::GetEndpointInfo(rankId, endPointDesc, endpointAttr, infoLen, info)` |
| 代码位置 | `rank_graph_v2.cc:119`；`rank_graph_interface.cc:480` |

---

## 6. RankGraph 的创建与生命周期

拓扑管理模块的"构建侧"与"消费侧"通过 `void*` 指针衔接，整体生命周期如下：

### 6.1 构建侧（new_topo_builder → Hccl::RankGraph）

1. `CommunicatorImpl::InitRankGraph(const RankTableInfo &ranktable)`（`communicator_impl.cc:1353`）：
   - 读取 `topo_file_path`；
   - 实例化 `RankGraphBuilder`，调用 `Build(ranktable, topoPath, myRank)`；
   - 产出 `std::shared_ptr<Hccl::RankGraph> rankGraph`，存于 `CommunicatorImpl` 成员。
2. 恢复路径：`CommunicatorImpl::RecoverRankGraphData`（`communicator_impl.cc:2347`）调用 `RecoverBuild` 从序列化快照重建。

### 6.2 导出侧（HcclCommunicator → void\*）

3. `HcclCommunicator::GetRankGraphV2(void *&rankGraph)`（`hccl_communicator.cc:406`）：
   ```cpp
   shared_ptr<RankGraph> rankGraphShPtr = pimpl->GetRankGraph();
   rankGraph = static_cast<void *>(rankGraphShPtr.get());
   ```
   将 `Hccl::RankGraph*` 以 `void*` 返回（所有权仍由 `shared_ptr` 管理）。
4. `HcclGetRankGraphV2(HcclComm *comm, void **rankGraph)`（`op_base_v2.cc:2835`）：封装上述调用，供 910 legacy 代码（`op_base.cc`、`hcom_common.cc`）跨模块调用。

### 6.3 消费侧（RankGraphV2 包装）

5. `CollComm::InitFullMode(void* rankGraph, ...)`（`coll_comm.cc:160`）：
   ```cpp
   rankgraph_ = new RankGraphV2(rankGraph);   // 包装为抽象接口对象
   ```
   `CollComm` 持有 `hccl::RankGraph* rankgraph_` 成员，通信运行时通过它查询拓扑。
6. SimpleMode（A2/A3）：`coll_comm.cc:135` 直接 `static_cast<RankGraph*>(rankGraph)`，复用外部已构造的对象，不负责释放。

### 6.4 生命周期归属

| 对象 | 所有者 | 释放方 |
|---|---|---|
| `Hccl::RankGraph`（核心图） | `CommunicatorImpl` 的 `shared_ptr` | `CommunicatorImpl` 析构 |
| `hccl::RankGraphV2`（FullMode） | `CollComm::rankgraph_`（裸指针） | `CollComm` 析构（需 `delete`） |
| `hccl::RankGraph`（SimpleMode） | `hccl::Communicator` 静态对象 | `CollComm` 不负责释放 |

---

## 7. 外部模块调用分析

下表列出生产代码中调用 `RankGraph` 接口的所有位置（不含测试代码），按模块归类。

### 7.1 C API 适配层（用户 API 实现）

文件：`src/coll_communicator_mgr/api_c_adpt/coll_comm_rank_graph_a_adpt.cc`

该文件实现 `include/hccl/hccl_rank_graph.h` 中声明的全部 `HcclRankGraph*` C 函数。统一模式：通过 `GetRankGraphFromComm` 从 `HcclComm` 取出 `hccl::RankGraph*`，再调用对应虚接口。V2 专属接口用 `static_cast<RankGraphV2*>` 下转。

| C API 函数 | 调用的 RankGraph 接口 | 行号 |
|---|---|---|
| `HcclGetRankGraph` | `GetRankGraphInfo` | `:39` |
| `HcclRankGraphGetLinks` | `GetLinks` | `:79` |
| `HcclRankGraphGetLayers` | `GetNetLayers` | `:106` |
| `HcclRankGraphGetTopoTypeByLayer` | `GetInstTopoTypeByNetLayer` | `:129` |
| `HcclRankGraphGetRankSizeByLayer` | `GetInstSizeByNetLayer` | `:153` |
| `HcclRankGraphGetRanksByLayer` | `GetInstRanksByNetLayer` | `:177` |
| `HcclRankGraphGetInstSizeListByLayer` | `GetInstSizeListByNetLayer` | `:201` |
| `HcclRankGraphGetTopoInstsByLayer` | `GetTopoInstsByLayer`（V2） | `:225` |
| `HcclRankGraphGetTopoType` | `GetTopoType`（V2） | `:245` |
| `HcclRankGraphGetRanksByTopoInst` | `GetRanksByTopoInst`（V2） | `:264` |
| `HcclRankGraphGetEndpointNum` | `GetEndpointNum`（V2） | `:282` |
| `HcclRankGraphGetEndpointDesc` | `GetEndpointDesc`（V2） | `:301` |
| `HcclRankGraphGetEndpointInfo` | `GetEndpointInfo` | `:321`/`:327` |
| `HcclGetRankSize` | `GetRankSize` | `:360` |
| `HcclGetRankId` | `GetRankId` | `:381` |

> 注：每个 C API 内部用 `HCCLV2_FUNC_RUN` 宏先尝试 V2 路径（调用 `RankGraphV2`），失败后回退到 legacy `hcclComm` 路径，实现新旧平台兼容。

### 7.2 通信运行时（CollComm / MyRank）

**CollComm**（`src/coll_communicator_mgr/communicator/coll_comm.cc`）：

| 调用位置 | 接口 | 用途 |
|---|---|---|
| `coll_comm.cc:139` | `GetRankSize` | SimpleMode 初始化时获取 rank 总数 |
| `coll_comm.cc:163` | `GetRankSize` | FullMode 初始化时获取 rank 总数 |
| `coll_comm.h:78` | `GetRankSize` | `GetRankSize()` 内联方法，供其它模块查询 |

**MyRank**（`src/coll_communicator_mgr/resource_mgr/local/my_rank/my_rank.cc`）：

| 调用位置 | 接口 | 用途 |
|---|---|---|
| `my_rank.cc:239` | `GetListenPort` | 建链时查询对端 rank 的监听端口（按设备/主机位置），用于 Socket 建链 |
| `my_rank.cc:369-370` | `GetDeviceId` | `BatchServerInitForChannels` 中获取本端与对端物理设备 ID，传递给 `EndpointPair::ServerInit` |
| `my_rank.cc:402-403` | `GetDeviceId` | `BatchGetSocketsForChannels` 中获取物理设备 ID，传递给 `GetConnectedSocket` |

> MyRank 是拓扑信息在通信建链流程中的主要消费方：通过 `GetListenPort`/`GetDevicePort` 决定 Socket 监听端口，通过 `GetDeviceId` 确定设备物理 ID 用于建链参数。

### 7.3 DFX 集群监控（ClusterMonitor）

文件：`src/coll_communicator_mgr/dfx/cluster_monitor/cluster_monitor.cc`

ClusterMonitor 同时使用**两种消费模式**：

| 调用位置 | 访问方式 | 接口 | 用途 |
|---|---|---|---|
| `cluster_monitor.cc:93` | `GetRankGraphV2` → void\* | （获取底层指针） | 拿到 `Hccl::RankGraph*` 供后续直访 |
| `cluster_monitor.cc:58` | 直访 `Hccl::RankGraph` | `GetNetInstanceByRankId(0, rankId)` | 查询 rank 在 layer-0 的 netInstance，获取 netInstId 用于生成集群唯一 UID |
| `cluster_monitor.cc:63` | 直访 `Hccl::RankGraph` | `GetLocalId(rankId)` | 根据 rank 查 localId，用于 UID 格式化 |
| `cluster_monitor.cc:152` | 通过 `CollComm::GetRankGraph()` | `GetDevicePort(remoteRank)` | 查询对端 rank 设备端口，用于心跳 Socket 建链 |
| `cluster_monitor.cc:175` | 通过 `CollComm::GetRankGraph()` | `GetDevicePort(myRankId)` | 查询本端 rank 设备端口，决定监听端 |
| `cluster_monitor.cc:51,159` | C API | `HcclRankGraphGetRanksByLayer` / `HcclRankGraphGetLinks` | 获取每层 rank 列表与链路信息，构建心跳拓扑环 |

> 用途总结：ClusterMonitor 利用拓扑信息构建**集群心跳监控拓扑**——按网络层逐层枚举 rank，用 `GetLinks` 获取链路端点地址，按"IP 小者作为 server"的策略建立 Socket 心跳连接，形成监控环。

### 7.4 DFX 任务异常处理（TaskExceptionHost / CcuTaskException）

文件：
- `src/coll_communicator_mgr/dfx/taskException/host/hcclCommTaskException.cc`
- `src/coll_communicator_mgr/dfx/taskException/host/ccuTaskException.cc`

两者模式一致，均通过 `GetRankGraphV2` 获取底层 `Hccl::RankGraph*` 后直访：

| 调用位置 | 直访接口 | 用途 |
|---|---|---|
| `hcclCommTaskException.cc:284` | `GetLocalId(rankid)` | AICPU CQE 异常时，将远端 userRank 转换为 localId 上报 |
| `hcclCommTaskException.cc:311` | `GetNetInstanceByRankId(0, rankid)->GetNetInstId()` | 获取 netInstanceId，上报集群监控 |
| `ccuTaskException.cc:1003` | `GetLocalId(rankid)` | CCU CQE 异常时，远端 rank → localId 转换 |
| `ccuTaskException.cc:1030` | `GetNetInstanceByRankId(0, rankid)->GetNetInstId()` | 获取 netInstanceId 上报 |

> 用途总结：任务异常处理模块在硬件 CQE（完成队列错误）发生时，需要将错误信息中的远端 userRank 映射为物理拓扑维度信息（localId + netInstanceId），以便定位故障节点并上报集群监控。

### 7.5 Legacy 入口（910 平台跨模块获取）

| 调用位置 | 调用 | 用途 |
|---|---|---|
| `op_base.cc:553` | `HcclGetRankGraphV2(commV2, &rankGraph)` | OpBase 初始化通信域时获取 rankGraph 指针，传给 `InitCollComm` |
| `hcom_common.cc:212` | `HcclGetRankGraphV2(commV2, &rankGraph)` | Hcom 初始化通信域时获取 rankGraph 指针，传给 `InitCollComm` |

这两个是 910 legacy 代码通过 weak 符号调用 950 的 `HcclGetRankGraphV2`，将构建侧产出的 `Hccl::RankGraph*` 传递给消费侧 `CollComm`。

---

## 8. 两种消费模式

通过以上调用分析，可归纳出外部模块消费 RankGraph 的两种模式：

### 模式一：通过抽象接口（hccl::RankGraph 虚函数）

适用于**通用的、跨平台兼容的**拓扑查询。调用方持有 `hccl::RankGraph*`（由 `CollComm::GetRankGraph()` 返回），调用基类虚函数。

- **优点**：屏蔽底层实现，V1（910B）/V2（950）透明切换；类型安全。
- **消费者**：C API 适配层、CollComm、MyRank。
- **典型调用**：`rankGraph->GetLinks(...)`、`rankGraph->GetDevicePort(...)`、`rankGraph->GetDeviceId(...)`。

### 模式二：直访底层图（GetRankGraphV2 → Hccl::RankGraph\*）

适用于**需要底层图细节、平台特定**的 DFX 场景。调用方通过 `HcclCommunicator::GetRankGraphV2` 获取 `void*`，`static_cast<Hccl::RankGraph*>` 后直访 `new_topo_builder` 的原始接口。

- **优点**：可访问抽象层未暴露的底层接口（如 `GetNetInstanceByRankId`、`GetLocalId`、`GetPeer`）。
- **缺点**：与 `new_topo_builder` 内部实现强耦合，破坏封装。
- **消费者**：ClusterMonitor、TaskExceptionHost、CcuTaskException。
- **典型调用**：`rankGraph->GetLocalId(rankid)`、`rankGraph->GetNetInstanceByRankId(0, rankid)->GetNetInstId()`。

> 此外，`GetRankGraphInfo`（模式一的接口）实质也返回底层指针，是模式一到模式二的"逃生舱口"。`HcclGetRankGraph` C API 即基于此。

---

## 9. 关键类型映射

`Hccl::IRankGraph` 作为翻译层，承担以下类型映射：

### 9.1 拓扑类型映射

| 内部类型（Hccl::NetType） | 内部类型（Hccl::TopoType） | 对外类型（CommTopo） | 含义 |
|---|---|---|---|
| CLOS | CLOS | COMM_TOPO_CLOS (0) | CLOS 互联 |
| MESH_1D | MESH_1D | COMM_TOPO_1DMESH (1) | 1D Mesh |
| A3_SERVER | A3_SERVER | COMM_TOPO_910_93 (2) | 910_93 带 SIO |
| A2_AX_SERVER | A2_AX_SERVER | COMM_TOPO_A2AXSERVER (4) | A2 AX 服务器 |
| TOPO_FILE_DESC | — | COMM_TOPO_CUSTOM (5) | 自定义拓扑 |

- `GetInstTopoTypeByNetLayer` 使用 `NetType → CommTopo` 映射（`rank_graph_interface.cc:102`）。
- `GetTopoType` 使用 `TopoType → CommTopo` 映射（`rank_graph_interface.cc:391`）。

### 9.2 路径到链路的转换（GetLinks 核心）

```
Hccl::RankGraph::GetPaths(netLayer, src, dst)
    │  返回 vector<NetInstance::Path>
    ▼
对每条 Path 判定网络类型：
    ├─ Peer2Peer（所有 Link 均有 src/dst iface）→ InsertInnerLink
    │     对 path.links 中每条 link × 每个 LinkProtocol 生成一个 CommLink
    │     填充：srcEndpointDesc（IP+协议+位置+设备ID）、dstEndpointDesc、linkAttr（协议+跳数）
    └─ CLOS（存在 nullptr iface 的 Link）→ InsertClosLinks
          找到 peer2net（src 有 iface，dst 无）与 net2peer（src 无，dst 有）
          对 peer2net 的每个 LinkProtocol 生成一个 CommLink
          src 取 peer2net 的源 iface，dst 取 net2peer 的目标 iface
```

### 9.3 地址类型转换

`SetCommAddress`（`rank_graph_interface.cc:172`）将 `Hccl::IpAddress` 转换为 `CommAddr`：
- IPv4 → `COMM_ADDR_TYPE_IP_V4`
- IPv6 → `COMM_ADDR_TYPE_IP_V6`
- EID → `COMM_ADDR_TYPE_EID`

### 9.4 位置类型转换

`SetEndpointLoc`（`rank_graph_interface.cc:197`）将 `Hccl::AddrPosition` 转换为 `EndpointLocType`：
- DEVICE → `ENDPOINT_LOC_TYPE_DEVICE`
- HOST → `ENDPOINT_LOC_TYPE_HOST`

---

## 10. 时序图

### 10.1 RankGraph 创建与接口调用时序图

@startuml
title 拓扑管理模块：RankGraph 创建与接口调用时序

actor 用户
participant "C API\nhccl_rank_graph.h" as CAPI
participant "C API适配层\ncoll_comm_rank_graph_a_adpt.cc" as Adapter
participant "CollComm" as CollComm
participant "RankGraphV2\nrank_graph_v2.cc" as V2
participant "IRankGraph\nrank_graph_interface.cc" as IRG
participant "Hccl::RankGraph\nrank_gph.h" as Core
participant "CommunicatorImpl\n(构建侧)" as Builder

== 构建阶段 ==
Builder -> Core: RankGraphBuilder::Build(ranktable, topoPath, myRank)
Core --> Builder: shared_ptr<Hccl::RankGraph>
note over Builder: 存储为核心图对象

== 导出阶段 ==
Builder -> Builder: GetRankGraph() 返回 shared_ptr
Builder -> CollComm: void* rankGraph (经 HcclGetRankGraphV2)
CollComm -> V2: new RankGraphV2(rankGraph)
V2 -> IRG: make_unique<IRankGraph>(rankGraphPtr)
note over IRG: 保存 void* rankGraphPtr_

== 消费阶段（模式一：抽象接口）==
用户 -> CAPI: HcclRankGraphGetLinks(comm, layer, src, dst, ...)
CAPI -> Adapter: GetRankGraphFromComm(comm)
Adapter -> CollComm: GetRankGraph()
CollComm --> Adapter: hccl::RankGraph* (实际为 RankGraphV2*)
Adapter -> V2: GetLinks(netLayer, src, dst, ...)
V2 -> IRG: GetLinks(...)
IRG -> Core: static_cast<RankGraph*>(rankGraphPtr_)
IRG -> Core: GetPaths(netLayer, src, dst)
Core --> IRG: vector<NetInstance::Path>
IRG -> IRG: InsertInnerLink / InsertClosLinks\n(转换 Path → CommLink)
IRG --> V2: linkListVec_.data(), size
V2 --> Adapter: HCCL_SUCCESS
Adapter --> CAPI: 返回
CAPI --> 用户: links, linkNum

== 消费阶段（模式二：DFX 直访）==
participant "DFX模块\nClusterMonitor" as DFX
DFX -> Builder: commV2->GetRankGraphV2(rankGraphPtr)
Builder --> DFX: void* (Hccl::RankGraph*)
DFX -> Core: static_cast<Hccl::RankGraph*>(rankGraphPtr)
DFX -> Core: GetLocalId(rankId) / GetNetInstanceByRankId(...)
Core --> DFX: localId / netInstance
note over DFX: 用于异常定位与集群监控

@enduml

### 10.2 拓扑管理模块分层架构图

@startuml
title 拓扑管理模块分层架构

package "构建侧 (new_topo_builder)" {
    [RankGraphBuilder] as Builder
    [Hccl::RankGraph\n核心逻辑图] as Core
    [PhyTopo\n物理拓扑单例] as Phy
    Builder --> Core: Build() 产出
    Builder --> Phy: 查询物理图
}

package "导出层" {
    [CommunicatorImpl] as CommImpl
    [HcclCommunicator\nGetRankGraphV2] as HcclComm
    CommImpl --> Core: shared_ptr 管理
    HcclComm --> CommImpl: GetRankGraph()
    HcclComm --> HcclComm: 返回 void*
}

package "消费侧 - 抽象接口" {
    [hccl::RankGraph\n抽象基类] as AbsBase
    [hccl::RankGraphV2\nA5/950实现] as V2
    [Hccl::IRankGraph\n接口适配器] as IRG
    V2 --|> AbsBase
    V2 *-- IRG: pImpl
    IRG --> Core: void* 委托
}

package "消费侧 - C API" {
    [HcclRankGraphGet*\n用户API] as CAPI
    [coll_comm_rank_graph_a_adpt\n适配实现] as Adpt
    CAPI --> Adpt: 实现
    Adpt --> AbsBase: 调用虚接口
    Adpt --> V2: static_cast (V2专属接口)
}

package "消费侧 - 通信运行时" {
    [CollComm] as CollComm
    [MyRank] as MyRank
    CollComm *-- AbsBase: rankgraph_
    MyRank --> AbsBase: GetListenPort/GetDeviceId
}

package "消费侧 - DFX" {
    [ClusterMonitor] as CM
    [TaskExceptionHost] as TE
    [CcuTaskException] as CCU
    CM --> HcclComm: GetRankGraphV2
    TE --> HcclComm: GetRankGraphV2
    CCU --> HcclComm: GetRankGraphV2
    CM --> Core: 直访 GetLocalId/GetNetInstanceByRankId
    TE --> Core: 直访
    CCU --> Core: 直访
    CM --> AbsBase: GetDevicePort
    CM --> CAPI: HcclRankGraphGetLinks/GetRanksByLayer
}

@enduml

### 10.3 GetLinks 数据转换流程图

@startuml
title GetLinks 接口数据转换流程

class NetInstance::Path {
    + links: vector<Link>
}

class NetInstance::Link {
    + GetSourceIface(): ConnInterface
    + GetTargetIface(): ConnInterface
    + GetLinkProtocols(): vector<LinkProtocol>
    + GetHop(): u8
    + GetSourceNode(): Node
    + GetTargetNode(): Node
}

class NetInstance::ConnInterface {
    + GetAddr(): IpAddress
    + GetPos(): AddrPosition
}

class NetInstance::Peer {
    + GetDeviceId(): u32
}

class CommLink {
    + header: CommAbiHeader
    + srcEndpointDesc: EndpointDesc
    + dstEndpointDesc: EndpointDesc
    + linkAttr: {linkProtocol, hop}
}

class EndpointDesc {
    + commAddr: CommAddr
    + protocol: CommProtocol
    + loc: {locType, device.devPhyId}
}

NetInstance::Path "1" --> "*" NetInstance::Link : contains
NetInstance::Link "1" --> "1" NetInstance::ConnInterface : source
NetInstance::Link "1" --> "1" NetInstance::ConnInterface : target

note "IRankGraph::GetLinks 转换" as Conv
NetInstance::Path ..> Conv
Conv ..> CommLink : 生成

CommLink "1" --> "1" EndpointDesc : src
CommLink "1" --> "1" EndpointDesc : dst

note bottom of Conv
  Peer2Peer: InsertInnerLink
    每条 link × 每个 protocol → 1 个 CommLink
  CLOS: InsertClosLinks
    peer2net + net2peer 组合
    每个 protocol → 1 个 CommLink
end note

@enduml

---

## 11. 总结

HCCL 拓扑管理模块在 `new_topo_builder` 构建产物之上，构建了**六层分层架构**，实现拓扑数据的统一存储与多消费者共享：

1. **核心逻辑图**（`Hccl::RankGraph`）：由 `new_topo_builder` 构建，是拓扑信息的唯一权威来源，持有按网络层组织的 netInstance 图结构。

2. **接口适配器**（`Hccl::IRankGraph`）：作为翻译层，将内部图结构（Path/Link/ConnInterface）和内部枚举（NetType/TopoType）转换为对外标准类型（CommLink/CommTopo），屏蔽 `new_topo_builder` 的内部实现细节。

3. **抽象基类 + 具体实现**（`hccl::RankGraph` / `RankGraphV2`）：通过 pImpl 委托模式提供平台无关的虚接口契约，支持 V1（910B）/V2（950）共存与切换。

4. **C API 适配层**：将面向对象的接口封装为 `HcclRankGraph*` 系列 C 函数，供用户态调用，内部通过 `HCCLV2_FUNC_RUN` 宏实现新旧路径自动选择。

外部模块对 RankGraph 的消费呈现两种模式：
- **模式一（抽象接口）**：C API 适配层、CollComm、MyRank 通过 `hccl::RankGraph*` 虚函数调用，获取链路、端口、设备 ID 等通用拓扑信息，用于通信建链和用户查询。
- **模式二（DFX 直访）**：ClusterMonitor、TaskExceptionHost、CcuTaskException 通过 `GetRankGraphV2` 获取底层 `Hccl::RankGraph*`，直访 `GetLocalId`、`GetNetInstanceByRankId` 等底层接口，获取 localId、netInstanceId 等物理拓扑维度信息，用于集群心跳监控和异常定位。

这种"构建一次、多处消费；抽象封装、按需直访"的设计，既保证了通用查询的跨平台兼容性，又为 DFX 场景保留了访问底层拓扑细节的通道。
