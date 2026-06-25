# HCCL 拓扑管理模块介绍

## 元数据

- **分析日期**：2026-06-24
- **分析版本**：v1.0
- **代码路径**：`src/legacy/ascend950/framework/topo/`
- **平台**：Ascend 950 (CANN)

---

## 目录

- [1. 模块概述](#1-模块概述)
- [2. 软件目录](#2-软件目录)
- [3. 子模块说明](#3-子模块说明)

---

## 1. 模块概述

`src/legacy/ascend950/framework/topo/` 是 HCCL 在 Ascend 950 平台的**拓扑管理框架**目录，负责rootInfo交换得到ranktable、基于ranktable文件和topo文件生成集合通信拓扑图（RankGraph）。

---

## 2. 软件目录介绍

```
topo/
├── CMakeLists.txt                          # 顶层构建文件
│
├── new_topo_builder/                       # 集合通信拓扑图构建器
│   ├── CMakeLists.txt
│   ├── common/                             # 公共基础组件（图模板类、连接接口模板类等）
│   ├── phy_topo/                           # 物理拓扑数据结构（PhyTopo 单例）
│   ├── phy_topo_builder/                   # 物理拓扑构建器（从topo.json构建PhyTopo）
│   ├── rank_graph/                         # RankGraph数据结构（RankGraph/NetInstance等）
│   ├── rank_graph_builder/                 # RankGraph构建器（从ranktable.json & topo.json构建RankGraph）
│   ├── rank_table_info/                    # RankTable文件 信息模型（rankTable文件的软件数据结构）
│   └── topo_info/                          # 拓扑文件 信息模型（topo文件的软件数据结构）
```
---

## 3. new_topo_builder（集合通信通信拓扑构建）模块说明


核心的拓扑构建模块，采用**两阶段构建**（phyTopoGraph --> rankGraph)设计，包含 7 个子模块：

| 子模块 | 用途说明 |
|--------|---------|
| **common/** | 公共基础组件。定义拓扑通用类型（`NodeId`/`LocalId`、链路方向/协议/类型/网络类型等枚举）、通用有向图模板类 `Graph<NodeType, EdgeType>`、连接接口抽象 `ConnInterface`。 |
| **phy_topo/** | 物理拓扑数据结构。定义 `PhyTopo` 单例类，按网络层（`netLayer`）存储物理图，封装节点（`Peer`/`Fabric`）、链路（`Link`）与连接接口，提供物理层面的拓扑查询能力。 |
| **phy_topo_builder/** | 物理拓扑构建器。`PhyTopoBuilder` 单例，从拓扑文件路径加载 `TopoInfo`，根据边信息创建 `Graph<PhyTopo::Node, PhyTopo::Link>` 图结构，并支持基于已有 `TopoInfo` 的恢复构建。 |
| **rank_graph/** | Rank 图数据结构。定义 `RankGraph` 类（按网络分层管理 `NetInstance` 与 Peer）和 `NetInstance` 类（封装 Peer、Fabric、ConnInterface、Path 等通信实例抽象），是图的核心节点/边载体。 |
| **rank_graph_builder/** | Rank 图构建器。`RankGraphBuilder` 结合 `RankTableInfo` 与 `TopoInfo` 构建 `RankGraph`（构建 Peer2Peer 链路、Peer2Net 链路、Fabric 信息）。包含绕行规则表 `detour_rules`、绕行服务 `detour_service`、以及 `updater_for_64_plus_1`（64+1 备份平面更新逻辑）。 |
| **rank_table_info/** | Rank Table 信息模型。定义 `RankTableInfo`（全局 rank 表）、`NewRankInfo`（单个 rank 信息）、`RankLevelInfo`（网络层级信息）、`AddressInfo`（地址信息）、`ControlPlane`（控制平面）、`ChangedRankInfo`（动态 rank 变更），均支持 JSON 反序列化与二进制流序列化。 |
| **topo_info/** | 拓扑文件信息模型。定义 `TopoInfo`（拓扑描述）、`PeerInfo`（物理节点 localId）、`EdgeInfo`（物理边：netLayer/linkType/topoType/协议/端口），用于描述物理拓扑文件内容。 |

> 详细分析见 `new_topo_builder_analysis.md`。

<!-- ### 3.2 rank_info_detect/（Rank 信息检测与交换）

负责多 Rank 间通过 socket 进行拓扑地址信息的收集与交换，构建进 `hccl_v2` 目标。

| 文件 | 用途说明 |
|------|---------|
| **rank_info_detect.h / .cc** | `RankInfoDetect` 类，主入口。提供 `SetupServer`（根 rank 启动服务端）、`SetupAgent`（其他 rank 作为 agent 连接）、`GetRankTable`（获取收集到的 rank table）、`WaitComplete`（等待完成）等接口，管理服务端状态机。 |
| **rank_info_detect_service.h / .cc** | `RankInfoDetectService` 类，服务端实现。接收各 agent 连接，收集各 rank 的拓扑信息，汇总生成 `RankTableInfo`。 |
| **rank_info_detect_client.h / .cc** | `RankInfoDetectClient` 类，客户端实现。连接到服务端，上报本地 rank 信息并接收汇总后的 rank table。 |
| **rank_info_dispatcher.h / .cc** | `RankInfoDispather` 类，拓扑信息分发器。定义 `SendState` 结构管理数据分批发送（header+body），负责向各 rank 并发分发 rank table 数据。 |
| **root_handle_v2.h** | 定义 `HcclRootHandleV2` 结构体（根句柄 V2），包含 ip、listenPort、网络模式、identifier 等字段。 |
| **socket_agent.h / .cc** | `SocketAgent` 类，对 `Socket` 的封装，提供 `SendMsg`/`RecvMsg` 消息收发接口。 |
| **bootstrap_ip.h / .cc** | 提供 `GetBootstrapIp(devPhyId)` 函数，获取 NPU 的引导 IP 地址。 |
| **preempt_port_manager.h / .cc** | `PreemptPortManager` 单例类，以 IP+port 粒度管理已抢占的端口计数器，提供 `ListenPreempt`（抢占端口）和 `Release`（释放端口）。 | -->

---

## 4.模块类图
### 4.1 物理拓扑层类图（PhyTopo 及其内部类）

```plantuml
@startuml
title 物理拓扑层类图（PhyTopo）

skinparam classAttributeIconSize 0

class PhyTopo {
    - {static} topos: map<u32, Graph>
    - initFlag: bool
    + {static} GetInstance(): PhyTopo
    + AddTopoGraph(netLayer, graph)
    + GetTopoGraph(netLayer): Graph
    + InitFinish()
    + IsInitFinished(): bool
    + Clear()
    + Dump()
    + IsNetLayerExisted(netLayer): bool
}

class PhyTopo_ConnInterface << (U,#FFAAAA) >> {
    - ports: set<string>
    - pos: AddrPosition
    - linkType: LinkType
    - linkProtocols: set<LinkProtocol>
    + GetPorts(): set<string>
    + GetPos(): AddrPosition
    + GetLinkType(): LinkType
    + GetLinkProtocols(): set<LinkProtocol>
    + Describe(): string
}
PhyTopo_ConnInterface ..> PhyTopo : PhyTopo::ConnInterface

class PhyTopo_Node << (U,#AAFFAA) >> {
    # type: NodeType
    # interfaces: vector<ConnInterface>
    + GetType(): NodeType
    + AddConnInterface(iface)
    + IterIfaces(): IfaceIterator
    + {abstract} Describe(): string
    ~ {static} GetId(): NodeId
}
PhyTopo_Node ..> PhyTopo : PhyTopo::Node

class PhyTopo_Peer << (U,#AAFFAA) >> {
    - localId: LocalId
    + Peer(localId)
    + GetLocalId(): LocalId
    + {static} GetId(localId): NodeId
    + Describe(): string
}
PhyTopo_Peer ..> PhyTopo : PhyTopo::Peer
PhyTopo_Peer --|> PhyTopo_Node

class PhyTopo_Fabric << (U,#AAFFAA) >> {
    + Fabric()
    + {static} GetId(): NodeId
    + Describe(): string
}
PhyTopo_Fabric ..> PhyTopo : PhyTopo::Fabric
PhyTopo_Fabric --|> PhyTopo_Node

class LinkAttributes << (S,#AAAAFF) >> {
    + linktype: LinkType
    + protocols: set<LinkProtocol>
}

class PhyTopo_Link << (U,#FFFFAA) >> {
    - sourceIface: ConnInterface
    - targetIface: ConnInterface
    - source: Node
    - target: Node
    - linkProtocols: set<LinkProtocol>
    - linkType: LinkType
    - direction: LinkDirection
    - topoType: TopoType
    - topoInstId: u32
    - hop: u32
    + GetSourceIFace() / GetTargetIFace()
    + GetSourceNode() / GetTargetNode()
    + GetType() / GetLinkProtocols()
    + GetLinkDirection() / GetTopoType()
    + GetTopoInstId() / GetHop()
    + Describe(): string
}
PhyTopo_Link ..> PhyTopo : PhyTopo::Link
PhyTopo_Link o--> PhyTopo_ConnInterface : sourceIface/targetIface
PhyTopo_Link o--> PhyTopo_Node : source/target

class Graph << (T,#DDDDDD) >> {
    - edges: map<NodeId, ...>
    - nodes: map<NodeId, NodeType>
    + HasNode(id): bool
    + HasEdge(src, dst): bool
    + GetEdges(src, dst): vector<EdgeType>
    + AddNode(id, node)
    + AddEdge(src, dst, edge)
    + DeleteEdge(src, dst)
    + TraverseNode(fn)
    + TraverseEdge(src, fn)
}

PhyTopo o--> "1..*" Graph : topos

note right of PhyTopo_Peer
  NodeId 编码:
  Peer::GetId = localId (bit32=0)
end note

note right of PhyTopo_Fabric
  NodeId 编码:
  Fabric::GetId = 1 << 32 (bit32=1)
end note

@enduml
```

### 4.2 RankGraph层类图（RankGraph / NetInstance 及其内部类）

```plantuml
@startuml
title 逻辑 Rank 图层类图（RankGraph / NetInstance）

skinparam classAttributeIconSize 0

class RankGraph {
    - peers_: RankId2PeerMap
    - netInsts_: Level2Id2NetInst
    - innerRanks_: set<RankId>
    - myRank_: RankId
    - initFlag_: bool
    + AddPeer(peer)
    + AddNetInstance(level, netInstId, netInst)
    + InitInnerRanks() / InitFinish()
    + HasRank(rankId): bool
    + GetRankSize(): u32
    + GetMyRank(): RankId
    + GetNetInstanceByNetInstId(level, id): NetInstance
    + GetNetInstanceByRankId(rankId, level): NetInstance
    + GetPaths(netLayer, sRank, dRank): vector<Path>
    + GetLocalInstRanks(): set<RankId>
    + CreateSubRankGraph(rankIds): RankGraph
    + GetEndpointNum() / GetEndpointDesc() / GetEndpointInfo()
    + GetPackedData(levelRankPairs)
    + Dump()
}

abstract class NetInstance {
    # netLayer: u32
    # netInstId: string
    # netType: NetType
    # rankIds: set<RankId>
    # peers: map<RankId, Peer>
    # localIdsMap: map<LocalId, RankId>
    # fabrics: vector<Fabric>
    # vGraph: Graph
    + GetNetLayer() / GetNetInstId() / GetNetType()
    + GetRankIds() / GetRankSize() / HasNode()
    + GetPeers() / GetFabrics() / GetGraph()
    + AddRankId(rankId) / AddNode(node) / AddLink(link)
    + UpdateTopoInst(...) / GetTopoInstsByLayer(...)
    + {abstract} GetPaths(srcRankId, dstRankId): vector<Path>
    + Describe()
    # AddPeer(peer) / AddFabric(fabric)
}
RankGraph o--> "1..*" NetInstance : netInsts_

class InnerNetInstance {
    + GetPaths(srcRankId, dstRankId): vector<Path>
}
InnerNetInstance --|> NetInstance
note right of InnerNetInstance
  NetType = TOPO_FILE_DESC
  GetPaths: 直连边 + 经Fabric两跳路径
end note

class ClosNetInstance {
    + GetPaths(srcRankId, dstRankId): vector<Path>
}
ClosNetInstance --|> NetInstance
note right of ClosNetInstance
  NetType = CLOS
  GetPaths: 仅经Fabric两跳路径
end note

class NetInstance_Node << (U,#AAFFAA) >> {
    # nodeId_: NodeId
    # interfacesMap_: map<u32, vector<ConnInterface>>
    # endpointToIfaceMap_: map<pair, ConnInterface>
    # type_: NodeType
    + AddConnInterface(layer, iface)
    + GetType() / GetIfacesByLayer(layer)
    + GetNodeId() / GetInterfacesMap()
    + SetEndpointToIface(...) / GetEndpointToIfaceMap()
    + {abstract} Describe(): string
}
NetInstance_Node ..> NetInstance : NetInstance::Node

class NetInstance_Peer << (U,#AAFFAA) >> {
    - rankId_: RankId
    - localId_: LocalId
    - replacedLocalId_: LocalId
    - deviceId_: DeviceId
    - devicePort_: u32
    - hostPort_: u32
    - netLayers_: set<u32>
    - portAddrMapLayer0_: map<string, IpAddress>
    - netInsts_: vector<NetInstance>
    + {static} GenerateNodeId(rankId): NodeId
    + AddNetInstance(netInst)
    + GetRankId() / GetLocalId() / GetDeviceId()
    + GetNetInstance(idx) / GetLevels()
    + Describe(): string
}
NetInstance_Peer ..> NetInstance : NetInstance::Peer
NetInstance_Peer --|> NetInstance_Node

class NetInstance_Fabric << (U,#AAFFAA) >> {
    - fabricId_: FabricId
    - planeId_: PlaneId
    + {static} GenerateNodeId(fabricId): NodeId
    + GetPlaneId(): PlaneId
    + Describe(): string
}
NetInstance_Fabric ..> NetInstance : NetInstance::Fabric
NetInstance_Fabric --|> NetInstance_Node

class NetInstance_Link << (U,#FFFFAA) >> {
    - source_: Node
    - target_: Node
    - sourceIface_: ConnInterface
    - targetIface_: ConnInterface
    - type_: LinkType
    - linkProtocols_: set<LinkProtocol>
    - direction_: LinkDirection
    - hop_: u32
    + GetSourceIface() / GetTargetIface()
    + GetSourceNode() / GetTargetNode()
    + GetType() / GetLinkProtocols()
    + GetLinkDirection() / GetHop()
    + Describe() / IsEmpty()
}
NetInstance_Link ..> NetInstance : NetInstance::Link
NetInstance_Link o--> NetInstance_Node : source/target
NetInstance_Link o--> NetInstance_ConnIface : iface

class NetInstance_ConnIface << (U,#FFAAAA) >> {
    - addr: IpAddress
    - ports: set<string>
    - pos: AddrPosition
    - linkType: LinkType
    - linkProtocols: set<LinkProtocol>
    - localDieId_: u32
    - topoType: TopoType
    - topoInstId: u32
    + GetAddr() / GetPorts() / GetPos()
    + GetLinkType() / GetLinkProtocols()
    + GetTopoType() / GetTopoInstId()
    + Describe()
}
NetInstance_ConnIface ..> NetInstance : NetInstance::ConnInterface

class Path << (S,#AAAAFF) >> {
    + links: vector<Link>
    + direction: LinkDirection
}

class TopoInstance << (S,#AAAAFF) >> {
    + topoInstId: u32
    + topoType: TopoType
    + ranks: set<RankId>
}

NetInstance o--> Path : GetPaths 返回
NetInstance o--> "1..*" TopoInstance : topoInsts_

@enduml
```

### 4.3 RankGraph生成器类图

```plantuml
@startuml
title 构建器与辅助类类图

skinparam classAttributeIconSize 0

class RankGraphBuilder {
    - rankTable_: RankTableInfo
    - rankGraph_: RankGraph
    - peers_: RankId2PeerMap
    - tempNetInsts_: Level2Id2NetInst
    - myRank_: RankId
    - topoInfo_: TopoInfo
    - updaterFor64Plus1_: UpdaterFor64Plus1
    + Build(ranktableM, topoPath, myRank): RankGraph
    + Build(rankTableInfo, topoPath, myRank): RankGraph
    + GetRankTableInfo(): RankTableInfo
    + GetTopoInfo(): TopoInfo
    + RecoverBuild(rankTableInfo, topoInfo, myRank): RankGraph
    + SetEndpointDesc()
    - CheckMyRankInRankTable()
    - CheckNetLayerFromPhyTopo(...)
    - BuildRankGraph()
    - BuildFromRankTable()
    - BuildPeer2PeerLinks()
    - AddFabricInfo(level)
    - AddPeer2NetLink(...)
    - AddTopoDescFabricInfo()
    - UpdateTopoInstForMyRankOnly()
    - GetOrCreateNetInstance(...) / CreateNetInstance(...)
}

class PhyTopoBuilder {
    - topoInfo_: TopoInfo
    - phyTopoMutex_: mutex
    + {static} GetInstance(): PhyTopoBuilder
    + Build(topoPath: string)
    + GetTopoInfo(): TopoInfo
    + RecoverBuild(topoInfo: TopoInfo)
    - LoadTopoInfo(topoPath)
    - CreateGraph(edges: vector<EdgeInfo>)
}

class UpdaterFor64Plus1 {
    - replaceInfo: map<string, pair<LocalId, LocalId>>
    + SaveReplaceInfo(rankInfo: NewRankInfo)
    + UpdateRankGraph(rankGraph: RankGraph, rankTable: RankTableInfo)
    - UpdateNetInstance(...)
    - GetPeer2PlaneEdges(...)
    - AddPeer2BackupLinks(...)
    - IsSameX(...) / IsSameY(...)
    - GetLinkIndex(...)
}

class DetourService {
    - phyTopo: PhyTopo
    + {static} GetInstance(): DetourService
    + InsertDetourLinks(rankGraph: RankGraph, rankTable: RankTableInfo)
    - DetourService(phyTopo: PhyTopo)
}

class RankTableInfo {
    + version: string
    + rankCount: u32
    + ranks: vector<NewRankInfo>
    + detour: bool
    + Deserialize(json, isCheck): HcclResult
    + GetBinStream(): BinaryStream
    + Check(): HcclResult
    + UpdateRankTable(localRankInfo)
    + Dump() / Describe()
}

class TopoInfo {
    + version: string
    + peerCount: u32
    + edgeCount: u32
    + peers: vector<PeerInfo>
    + edges: map<u32, vector<EdgeInfo>>
    + Deserialize(json): HcclResult
    + GetBinStream(): BinaryStream
    + Describe() / Dump()
}

class PhyTopo {
    + {static} GetInstance()
    + AddTopoGraph(netLayer, graph)
    + GetTopoGraph(netLayer)
    + IsInitFinished()
}

class RankGraph {
    + AddPeer(...) / AddNetInstance(...)
    + GetPaths(...) / GetLocalInstRanks()
    + CreateSubRankGraph(rankIds)
    + GetEndpointDesc()
}

RankGraphBuilder --> PhyTopoBuilder : 调用 Build / RecoverBuild
RankGraphBuilder --> PhyTopo : 查询物理图
RankGraphBuilder --> RankGraph : 构建产出
RankGraphBuilder --> RankTableInfo : 解析输入
RankGraphBuilder --> TopoInfo : 保留引用
RankGraphBuilder *-- UpdaterFor64Plus1 : 组合
RankGraphBuilder --> DetourService : 调用 InsertDetourLinks

PhyTopoBuilder --> TopoInfo : 解析产出
PhyTopoBuilder --> PhyTopo : 填充

UpdaterFor64Plus1 --> RankGraph : 修改
UpdaterFor64Plus1 --> PhyTopo : 查询
UpdaterFor64Plus1 ..> RankTableInfo : 读取

DetourService --> PhyTopo : 查询
DetourService ..> RankTableInfo : 读取
DetourService --> RankGraph : 插入绕行链路

note bottom of RankGraphBuilder
  编排器（Builder + 模板方法模式）
  BuildRankGraph() 顺序执行:
  1. BuildFromRankTable
  2. BuildPeer2PeerLinks
  3. UpdaterFor64Plus1.UpdateRankGraph
  4. UpdateTopoInstForMyRankOnly
  5. DetourService.InsertDetourLinks
  6. SetEndpointDesc
  7. InitFinish
end note

@enduml
```

## 5. RankGraph构建软件时序图

```mermaid
sequenceDiagram
    actor Caller as CommunicatorImpl<br/>(外部调用方)
    participant Builder as RankGraphBuilder<br/>(编排器)
    participant PhyBuilder as PhyTopoBuilder<br/>(物理拓扑构建器)
    participant PhyTopo as PhyTopo<br/>(物理拓扑单例)
    participant RankGraph as RankGraph<br/>(逻辑Rank图)
    participant Updater as UpdaterFor64Plus1<br/>(备用设备更新器)
    participant Detour as DetourService<br/>(绕行链路服务)

    Caller->>Builder: Build(ranktable, topoPath, myRank)

    rect rgb(230, 245, 255)
    Note over Caller,Detour: 阶段1：构建物理拓扑
    Builder->>PhyBuilder: GetInstance().Build(topoPath)
    alt PhyTopo 未初始化
        PhyBuilder->>PhyBuilder: LoadTopoInfo(topoPath) → 解析 topo.json 产出 TopoInfo
        loop 每个网络层 netLayer
            PhyBuilder->>PhyBuilder: CreateGraph(edges) → 创建 Peer/Fabric 节点、Link 边
            PhyBuilder->>PhyTopo: AddTopoGraph(netLayer, graph)
        end
        PhyBuilder->>PhyTopo: InitFinish()
    else PhyTopo 已初始化
        PhyBuilder-->>Builder: 跳过（幂等）
    end
    Builder->>PhyBuilder: GetTopoInfo()
    PhyBuilder-->>Builder: topoInfo_
    end

    rect rgb(255, 245, 230)
    Note over Caller,Detour: 阶段2：解析 Rank Table
    Builder->>Builder: 解析 ranktable 字符串 → RankTableInfo
    Builder->>Builder: rankTable_ = make_unique<RankTableInfo>()
    end

    rect rgb(240, 255, 240)
    Note over Caller,Detour: 阶段3：构建逻辑 Rank 图
    Builder->>RankGraph: new RankGraph(myRank_)
    Builder->>Builder: BuildRankGraph()

    Note over Builder,RankGraph: 步骤3a: BuildFromRankTable
    loop 每个 NewRankInfo
        Builder->>Updater: SaveReplaceInfo(rankInfo)
        Builder->>RankGraph: AddPeer(NetInstance::Peer)
        loop 每个 RankLevelInfo
            Builder->>Builder: GetOrCreateNetInstance(netType)<br/>TOPO_FILE_DESC→InnerNetInstance / CLOS→ClosNetInstance
            Builder->>RankGraph: AddNetInstance(level, netInstId, netInst)
        end
    end
    loop myRank 的每个网络层
        alt layer 0
            Builder->>Builder: AddTopoDescFabricInfo() → 从 PhyTopo layer-0 构建 Fabric + peer2net
        else 更高层
            Builder->>Builder: AddFabricInfo(level) → CLOS 按 planeId 构建 Fabric + AddPeer2NetLink
        end
    end
    Builder->>RankGraph: InitInnerRanks()

    Note over Builder,RankGraph: 步骤3b: BuildPeer2PeerLinks
    loop 每对内部 rank
        Builder->>PhyTopo: GetTopoGraph(0) → 获取 peer2peer 边
        Builder->>Builder: ConstructConnIFromPhyTopoConnIAndPortMap() → 端口→IP 映射
        Builder->>RankGraph: innerNetInstance->AddLink(link)
    end

    Note over Builder,Updater: 步骤3c: 64+1 备用设备更新
    Builder->>Updater: UpdateRankGraph(rankGraph_, rankTable_)
    alt 存在备用设备 (localId=64)
        Updater->>RankGraph: 修改 netInstance → 替换故障设备链路、添加 peer2backup、删除 backup→fabric
    end

    Note over Builder: 步骤3d: 更新拓扑实例
    Builder->>Builder: UpdateTopoInstForMyRankOnly() → 记录 topoInstId/topoType

    Note over Builder,Detour: 步骤3e: 插入绕行链路
    Builder->>Detour: GetInstance().InsertDetourLinks(rankGraph_, rankTable_)
    alt rankTable.detour && 环境配置启用
        Detour->>Detour: 选择绕行规则表（按 inner ranks 行列布局选 DETOUR_2P/4P）
        loop 每个 (src, dst) 对
            Detour->>RankGraph: 添加2跳绕行链路（SEND_ONLY / RECV_ONLY，经中间 peer 转发）
        end
    end

    Note over Builder: 步骤3f: 设置端点描述符
    Builder->>Builder: SetEndpointDesc() → 为 myRank 的 peer 构建 EndpointDesc
    Builder->>RankGraph: InitFinish()
    Builder->>RankGraph: Dump()
    end

    Builder-->>Caller: return unique_ptr<RankGraph>
```

## 6. RankGraph使用软件时序图
```mermaid
sequenceDiagram
    actor User as 用户（如HCCL算子开发人员）
    participant CAPI as C API<br/>hccl_rank_graph.h
    participant Adapter as C API适配层<br/>coll_comm_rank_graph_a_adpt.cc
    participant CollComm as CollComm
    participant V2 as RankGraphV2<br/>rank_graph_v2.cc
    participant IRG as IRankGraph<br/>rank_graph_interface.cc
    participant Core as Hccl::RankGraph<br/>rank_gph.h

    User->>CAPI: HcclRankGraphGetLinks(comm, layer, src, dst, ...)
    CAPI->>Adapter: GetRankGraphFromComm(comm)
    Adapter->>CollComm: GetRankGraph()
    CollComm-->>Adapter: hccl::RankGraph* (实际为 RankGraphV2*)
    Adapter->>V2: GetLinks(netLayer, src, dst, ...)
    V2->>IRG: GetLinks(...)
    IRG->>Core: static_cast<RankGraph*>(rankGraphPtr_)
    IRG->>Core: GetPaths(netLayer, src, dst)
    Core-->>IRG: vector<NetInstance::Path>
    IRG->>IRG: InsertInnerLink / InsertClosLinks<br/>(转换 Path → CommLink)
    IRG-->>V2: linkListVec_.data(), size
    V2-->>Adapter: HCCL_SUCCESS
    Adapter-->>CAPI: 返回
    CAPI-->>User: links, linkNum
```