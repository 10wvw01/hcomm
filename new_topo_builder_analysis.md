# new_topo_builder 模块分析文档

## 元数据

- **分析日期**：2026-06-24
- **分析版本**：v1.0
- **代码路径**：`src/legacy/ascend950/framework/topo/new_topo_builder/`
- **平台**：Ascend 950 (CANN)

---

## 目录

- [1. 模块概述](#1-模块概述)
- [2. 子模块功能说明](#2-子模块功能说明)
- [3. 软件架构图](#3-软件架构图)
- [4. 类图](#4-类图)
- [5. 时序图](#5-时序图)
- [6. 架构元素交互流程](#6-架构元素交互流程)
- [7. 关键输入输出](#7-关键输入输出)
- [8. 设计模式](#8-设计模式)
- [9. 构建依赖关系](#9-构建依赖关系)
- [10. 外部调用入口](#10-外部调用入口)
- [11. 总结](#11-总结)

---

## 1. 模块概述

`new_topo_builder` 是 HCCL（华为集合通信库）在 Ascend 950 平台上的**拓扑构建子系统**。它接收两类 JSON 配置输入：

1. **Rank Table（`ranktable.json`）**：描述通信域中每个 rank 的信息，包括 `rankId`、`localId`、`deviceId`、各网络层地址、控制面地址等。
2. **物理拓扑文件（`topo.json`）**：描述集群的物理连接关系，包括 peer 端点（localId 0~64）、端点之间的边（链路）、链路类型（PEER2PEER / PEER2NET）、协议、拓扑类型（CLOS / MESH / A3_SERVER 等）及拓扑实例 ID。

基于上述输入，模块产出：

- **`PhyTopo`**（单例）：按网络层组织的物理图，由 `PhyTopo::Peer`/`Fabric` 节点和 `PhyTopo::Link` 边组成，是全局物理网络视图。
- **`RankGraph`**：按 rank 组织的逻辑/虚拟拓扑图，由 `NetInstance`（各层网络实例）组成，每个 `NetInstance` 包含 `Peer`/`Fabric` 节点、`Link` 边和带具体 IP 的 `ConnInterface`。这是 HCCL 通信运行时查询通信路径、构建传输、创建子通信器和查询端点信息的核心数据结构。

模块在生产环境的主入口为 `CommunicatorImpl::InitRankGraph`，它实例化 `RankGraphBuilder`，调用 `Build(ranktable, topoPath, myRank)`，并将产出的 `RankGraph` 供通信运行时使用。

---

## 2. 子模块功能说明

| 子模块 | 功能说明 |
|---|---|
| **common** | 提供共享类型定义：`NodeId`/`LocalId` 等类型别名、枚举（`LinkDirection`、`LinkProtocol`、`LinkType`、`TopoType`、`NetType`、`AddrType`、`AddrPosition`、`LinkPortType`）、通用图模板 `Graph<NodeType, EdgeType>`、连接接口值类 `ConnInterface`（含 `IpAddress`），以及 `CommAddr` 的 `operator==` 和 `std::hash` 特化。 |
| **topo_info** | 物理拓扑 JSON（`topo.json`）的反序列化模型。`TopoInfo` 持有 `PeerInfo` 列表和按 `netLayer` 分组的 `EdgeInfo` 映射。支持 JSON 反序列化和二进制序列化/反序列化（用于快照/恢复）。 |
| **rank_table_info** | Rank Table JSON（`ranktable.json`）的反序列化模型。层次结构为 `RankTableInfo` → `NewRankInfo` → `RankLevelInfo` → `AddressInfo`，外加 `ControlPlane`（控制面）和 `ChangedRankInfo`（动态 rank 变更）。支持完整的 JSON + 二进制序列化及校验（`Check()`）。 |
| **phy_topo** | 物理拓扑数据结构（`PhyTopo` 单例）。按 `netLayer` 存储 `Graph<PhyTopo::Node, PhyTopo::Link>`。定义内部类 `ConnInterface`、`Node`（基类）、`Peer`、`Fabric`、`Link`、`LinkAttributes`。是 `phy_topo_builder` 的输出、`rank_graph_builder` 的输入。 |
| **phy_topo_builder** | 从 `topo.json` 文件路径构建 `PhyTopo` 单例。加载/解析 `TopoInfo`，将每个 `EdgeInfo` 转换为 `PhyTopo::Link`（PEER2PEER 或 PEER2NET）和 `PhyTopo::Peer`/`Fabric` 节点，按网络层注册到 `PhyTopo`。单例模式。 |
| **rank_graph** | 逻辑 rank 图数据结构。`RankGraph`（每个 rank 一个）持有各层的 `NetInstance` 和 `Peer`。`NetInstance` 是由 `Node`/`Link`/`ConnInterface` 组成的抽象图，具体子类 `InnerNetInstance`（TOPO_FILE_DESC）和 `ClosNetInstance`（CLOS）实现路径查找（`GetPaths`）。`RankGraph` 提供查询接口：`GetPaths`、`GetLocalInstRanks`、`CreateSubRankGraph`、端点查询、打包数据导出等。 |
| **rank_graph_builder** | 从 `RankTableInfo` + `PhyTopo` 构建 `RankGraph` 的编排器。`RankGraphBuilder::Build` 触发 `PhyTopoBuilder::Build`，然后执行 `BuildRankGraph()`：从 rank table 构建 peers/netInstances/fabric peer2net 链路、从 PhyTopo 构建 peer2peer 链路、应用 64+1 备用设备更新器、更新拓扑实例、插入绕行（detour）链路、设置端点描述符。包含 `DetourService`、`detour_rules` 和 `UpdaterFor64Plus1` 辅助类。 |

---

## 3. 软件架构图

```plantuml
@startuml
title new_topo_builder 软件架构图

skinparam componentStyle rectangle
skinparam packageStyle frame

package "new_topo_builder" {

    package "common（公共层）" {
        [topo_common_types.h\n类型别名/枚举/常量] as CommonTypes
        [graph.h\nGraph<Node,Edge> 图模板] as GraphTmpl
        [conn_interface\nConnInterface 值类] as ConnIface
    }

    package "topo_info（物理拓扑信息层）" {
        [TopoInfo] as TopoInfoC
        [PeerInfo] as PeerInfoC
        [EdgeInfo] as EdgeInfoC
    }

    package "rank_table_info（Rank表信息层）" {
        [RankTableInfo] as RTI
        [NewRankInfo] as NRI
        [RankLevelInfo] as RLI
        [AddressInfo] as AddrInfo
        [ControlPlane] as CtrlPlane
        [ChangedRankInfo] as ChangedRI
    }

    package "phy_topo（物理拓扑数据层）" {
        [PhyTopo 单例\n物理图容器] as PhyTopoC
    }

    package "phy_topo_builder（物理拓扑构建层）" {
        [PhyTopoBuilder 单例\n构建PhyTopo] as PhyTopoBuilderC
    }

    package "rank_graph（逻辑Rank图数据层）" {
        [RankGraph\n逻辑拓扑图] as RankGraphC
        [NetInstance\n网络实例(抽象)] as NetInstAbs
        [InnerNetInstance] as InnerNet
        [ClosNetInstance] as ClosNet
    }

    package "rank_graph_builder（Rank图构建编排层）" {
        [RankGraphBuilder\n编排器] as RGB
        [UpdaterFor64Plus1\n备用设备更新器] as Updater
        [DetourService 单例\n绕行链路服务] as DetourSvc
        [detour_rules\n绕行规则表] as DetourRules
    }
}

' 外部输入
file "topo.json\n物理拓扑文件" as TopoJson
file "ranktable.json\nRank表文件" as RankJson

' 外部消费者
package "通信运行时" {
    [CommunicatorImpl] as CommImpl
    [SocketManager] as SockMgr
    [RankInfoDetectClient] as RIDClient
}

' 数据流
TopoJson --> PhyTopoBuilderC : 路径
RankJson --> RGB : 字符串

' 构建依赖
PhyTopoBuilderC --> TopoInfoC : 解析
PhyTopoBuilderC --> PhyTopoC : 填充
TopoInfoC --> PeerInfoC
TopoInfoC --> EdgeInfoC

RGB --> RTI : 解析rank table
RTI --> NRI
NRI --> RLI
RLI --> AddrInfo

RGB --> PhyTopoBuilderC : 调用Build
RGB --> PhyTopoC : 查询物理图
RGB --> RankGraphC : 构建
RGB --> Updater
RGB --> DetourSvc

DetourSvc --> DetourRules
DetourSvc --> PhyTopoC

Updater --> RankGraphC
Updater --> PhyTopoC

RankGraphC --> NetInstAbs
NetInstAbs <|-- InnerNet
NetInstAbs <|-- ClosNet

' 公共依赖
CommonTypes <-down- TopoInfoC
CommonTypes <-down- RTI
CommonTypes <-down- PhyTopoC
CommonTypes <-down- RankGraphC
GraphTmpl <-down- PhyTopoC
GraphTmpl <-down- NetInstAbs

' 外部消费
CommImpl --> RGB : InitRankGraph / RecoverRankGraphData
CommImpl --> RankGraphC : GetPaths等查询
SockMgr --> PhyTopoBuilderC : Build + 查询边
RIDClient --> PhyTopoBuilderC : Build + 查询RDMA链路

@enduml
```

---

## 4. 类图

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

### 4.2 逻辑 Rank 图层类图（RankGraph / NetInstance 及其内部类）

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

### 4.3 构建器与辅助类类图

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

---

## 5. 时序图

### 5.1 整体构建流程时序图

```plantuml
@startuml
title new_topo_builder 整体构建流程时序图

actor "CommunicatorImpl\n(外部调用方)" as Caller
participant "RankGraphBuilder\n(编排器)" as Builder
participant "PhyTopoBuilder\n(物理拓扑构建器)" as PhyBuilder
participant "PhyTopo\n(物理拓扑单例)" as PhyTopo
participant "RankGraph\n(逻辑Rank图)" as RankGraph
participant "UpdaterFor64Plus1\n(备用设备更新器)" as Updater
participant "DetourService\n(绕行链路服务)" as Detour

Caller -> Builder: Build(ranktable, topoPath, myRank)

== 阶段1：构建物理拓扑 ==

Builder -> PhyBuilder: GetInstance().Build(topoPath)
alt PhyTopo 未初始化
    PhyBuilder -> PhyBuilder: LoadTopoInfo(topoPath)
    note right
      解析 topo.json
      产出 TopoInfo
    end note
    loop 每个网络层 netLayer
        PhyBuilder -> PhyBuilder: CreateGraph(edges)
        note right
          创建 PhyTopo::Peer/Fabric 节点
          创建 PhyTopo::Link 边
          (PEER2PEER / PEER2NET)
        end note
        PhyBuilder -> PhyTopo: AddTopoGraph(netLayer, graph)
    end
    PhyBuilder -> PhyTopo: InitFinish()
else PhyTopo 已初始化
    PhyBuilder --> Builder: 跳过（幂等）
end
Builder -> PhyBuilder: GetTopoInfo()
PhyBuilder --> Builder: topoInfo_

== 阶段2：解析 Rank Table ==

Builder -> Builder: 解析 ranktable 字符串 -> RankTableInfo
Builder -> Builder: rankTable_ = make_unique<RankTableInfo>()

== 阶段3：构建逻辑 Rank 图 ==

Builder -> RankGraph: new RankGraph(myRank_)

Builder -> Builder: BuildRankGraph()

group 步骤3a: BuildFromRankTable
    loop 每个 NewRankInfo
        Builder -> Updater: SaveReplaceInfo(rankInfo)
        Builder -> RankGraph: AddPeer(NetInstance::Peer)
        loop 每个 RankLevelInfo
            Builder -> Builder: CheckNetLayerFromPhyTopo(netLayer)
            Builder -> Builder: GetOrCreateNetInstance(netType)
            note right
              NetType=TOPO_FILE_DESC -> InnerNetInstance
              NetType=CLOS -> ClosNetInstance
            end note
            Builder -> RankGraph: AddNetInstance(level, netInstId, netInst)
        end
    end

    loop myRank 的每个网络层
        alt layer 0
            Builder -> Builder: AddTopoDescFabricInfo()
            note right
              从 PhyTopo layer-0 边构建
              Fabric + peer2net 链路
            end note
        else 更高层
            Builder -> Builder: AddFabricInfo(level)
            note right
              CLOS: 按 planeId 构建
              Fabric + AddPeer2NetLink
            end note
        end
    end
    Builder -> RankGraph: InitInnerRanks()
end

group 步骤3b: BuildPeer2PeerLinks
    loop 每对内部 rank
        Builder -> PhyTopo: GetTopoGraph(0)
        note right
          GetPeer2PeerPhyLinks
          从物理图获取 peer2peer 边
        end note
        Builder -> Builder: ConstructConnIFromPhyTopoConnIAndPortMap()
        note right
          端口 -> IP 映射
          (使用 portAddrMapLayer0)
        end note
        Builder -> Builder: ConstructLinks()
        Builder -> RankGraph: innerNetInstance->AddLink(link)
    end
end

group 步骤3c: 64+1 备用设备更新
    Builder -> Updater: UpdateRankGraph(rankGraph_, rankTable_)
    alt 存在备用设备 (localId=64)
        Updater -> RankGraph: 修改 netInstance
        note right
          替换故障设备链路
          添加 peer2backup 链路
          删除 backup->fabric peer2net 链路
        end note
    end
end

group 步骤3d: 更新拓扑实例
    Builder -> Builder: UpdateTopoInstForMyRankOnly()
    note right
      记录 topoInstId/topoType
      到 NetInstance::topoInsts_
    end note
end

group 步骤3e: 插入绕行链路
    Builder -> Detour: GetInstance().InsertDetourLinks(rankGraph_, rankTable_)
    alt rankTable.detour && 环境配置启用
        Detour -> Detour: 选择绕行规则表
        note right
          按 inner ranks 的行列布局
          选择 DETOUR_2P/4P 表
        end note
        loop 每个 (src, dst) 对
            Detour -> RankGraph: 添加2跳绕行链路
            note right
              SEND_ONLY / RECV_ONLY
              经中间 peer 转发
            end note
        end
    end
end

group 步骤3f: 设置端点描述符
    Builder -> Builder: SetEndpointDesc()
    note right
      为 myRank 的 peer 构建
      EndpointDesc (commAddr + protocol + loc)
    end note
end

Builder -> RankGraph: InitFinish()
Builder -> RankGraph: Dump()

Builder --> Caller: return unique_ptr<RankGraph>

@enduml
```

### 5.2 恢复构建路径时序图

```plantuml
@startuml
title new_topo_builder 恢复构建路径时序图

actor "CommunicatorImpl\nRecoverRankGraphData" as Caller
participant "RankGraphBuilder" as Builder
participant "PhyTopoBuilder" as PhyBuilder
participant "PhyTopo" as PhyTopo

Caller -> Builder: RecoverBuild(rankTableInfo, topoInfo, myRank)

Builder -> PhyBuilder: GetInstance().RecoverBuild(topoInfo)
note right
  从内存中的 TopoInfo 重建 PhyTopo
  （不重新读取文件）
end note

PhyBuilder -> PhyBuilder: CreateGraph(edges) [每个netLayer]
PhyBuilder -> PhyTopo: AddTopoGraph(netLayer, graph)
PhyBuilder -> PhyTopo: InitFinish()

Builder -> Builder: BuildRankGraph()
note right
  与正常构建路径相同：
  BuildFromRankTable ->
  BuildPeer2PeerLinks ->
  UpdaterFor64Plus1 ->
  UpdateTopoInstForMyRankOnly ->
  InsertDetourLinks ->
  SetEndpointDesc ->
  InitFinish
end note

Builder --> Caller: return unique_ptr<RankGraph>

@enduml
```

---

## 6. 架构元素交互流程

### 6.1 两阶段构建管线

整个 `new_topo_builder` 模块采用**两阶段构建管线**：

**阶段一：物理拓扑构建（PhyTopoBuilder → PhyTopo）**

1. `PhyTopoBuilder::Build(topoPath)` 加载 `topo.json` 文件。
2. `LoadTopoInfo` 通过 `JsonParser::ParseFile` 解析为 `TopoInfo`（含 `PeerInfo` 列表 + 按 `netLayer` 分组的 `EdgeInfo`）。
3. 对每个 `netLayer → vector<EdgeInfo>`，`CreateGraph` 构建 `Graph<PhyTopo::Node, PhyTopo::Link>`：
   - 创建 `PhyTopo::Peer`/`Fabric` 节点
   - `CreateLink` 根据链路类型创建 `CreatePeer2PeerLink` 或 `CreatePeer2NetLink`，双向添加
4. `PhyTopo::GetInstance()->AddTopoGraph(netLayer, graph)` 注册到单例。
5. 确保 layer-0 图存在并为每个 `PeerInfo` 添加 `Peer` 节点。
6. `PhyTopo::GetInstance()->InitFinish()`。

**阶段二：逻辑 Rank 图构建（RankGraphBuilder → RankGraph）**

1. 解析 `ranktable` 字符串 → `RankTableInfo`。
2. `BuildRankGraph()` 作为模板方法，按序执行：
   - **BuildFromRankTable**：遍历每个 `NewRankInfo`，创建 `NetInstance::Peer`，按 `RankLevelInfo` 创建 `InnerNetInstance`/`ClosNetInstance`，构建 fabric 节点和 peer2net 链路。
   - **BuildPeer2PeerLinks**：遍历内部 rank 对，从 PhyTopo layer-0 获取 peer2peer 边，通过 `portAddrMapLayer0` 将端口映射为 IP，构造 `NetInstance::Link` 并添加到 `NetInstance`。
   - **UpdaterFor64Plus1::UpdateRankGraph**：若存在备用设备（localId=64），重写 netInstance，用备用平面链路替换故障设备链路。
   - **UpdateTopoInstForMyRankOnly**：记录涉及 myRank 的边的 `topoInstId`/`topoType`。
   - **DetourService::InsertDetourLinks**：若启用绕行，根据规则表添加 2 跳绕行链路。
   - **SetEndpointDesc**：为 myRank 的 peer 构建端点描述符。
   - **InitFinish**。

### 6.2 类间调用关系

| 调用方 | 被调用方 | 调用目的 |
|---|---|---|
| `RankGraphBuilder` | `PhyTopoBuilder` | 触发物理拓扑构建 |
| `RankGraphBuilder` | `PhyTopo` | 查询物理图获取边/链路 |
| `RankGraphBuilder` | `RankGraph` | 添加 peer/netInstance/link |
| `RankGraphBuilder` | `UpdaterFor64Plus1` | 备用设备更新 |
| `RankGraphBuilder` | `DetourService` | 插入绕行链路 |
| `PhyTopoBuilder` | `TopoInfo`/`EdgeInfo`/`PeerInfo` | 解析物理拓扑数据 |
| `PhyTopoBuilder` | `PhyTopo` | 注册物理图 |
| `UpdaterFor64Plus1` | `RankGraph` | 修改逻辑图 |
| `UpdaterFor64Plus1` | `PhyTopo` | 查询物理图 |
| `DetourService` | `PhyTopo` | 查询物理图定位绕行节点 |
| `DetourService` | `RankGraph` | 插入绕行链路 |
| `DetourService` | `detour_rules` | 选择绕行规则表 |

### 6.3 物理图到逻辑图的投影

模块的核心设计是**两级图模型**：

- **物理图（PhyTopo）**：基于端口，不含 IP。节点是 `PhyTopo::Peer`/`Fabric`，边是 `PhyTopo::Link`，连接接口 `PhyTopo::ConnInterface` 只含端口集合。
- **逻辑图（RankGraph/NetInstance）**：基于 IP 地址。节点是 `NetInstance::Peer`/`Fabric`，边是 `NetInstance::Link`，连接接口 `NetInstance::ConnInterface` 含具体 `IpAddress`。

构建器通过 `ConstructConnIFromPhyTopoConnIAndPortMap` 函数，使用 rank table 中的 `portAddrMapLayer0`（端口→IP 映射），将物理图的端口连接接口**投影**为逻辑图的 IP 连接接口。

---

## 7. 关键输入输出

### 7.1 各模块输入输出

| 模块 | 输入 | 输出 |
|---|---|---|
| **topo_info** | `topo.json`（nlohmann::json）或 `BinaryStream` | `TopoInfo`（version, peers, edges-by-layer） |
| **rank_table_info** | `ranktable.json` 字符串或 `BinaryStream` | `RankTableInfo`（version, rankCount, ranks[], detour） |
| **phy_topo_builder** | topo 文件路径（或恢复用的 `TopoInfo`） | 填充后的 `PhyTopo` 单例 + 保留的 `TopoInfo` |
| **phy_topo** | 由 builder 填充的 per-netLayer `Graph<PhyTopo::Node, PhyTopo::Link>` | 通过 `GetTopoGraph(netLayer)` 查询 |
| **rank_graph_builder** | `RankTableInfo` + topo 路径 + `myRank` | `unique_ptr<RankGraph>` + `RankTableInfo` + `TopoInfo` |
| **rank_graph** | 由 builder 填充的 peers, netInstances, links | `RankGraph` 查询结果：`GetPaths`、`GetLocalInstRanks`、`CreateSubRankGraph`、`GetPackedData`、`GetEndpoint*` 等 |

### 7.2 模块间流动的关键数据结构

| 数据结构 | 流向 | 说明 |
|---|---|---|
| `TopoInfo` | topo_info → phy_topo_builder | 物理拓扑解析结果 |
| `RankTableInfo` | rank_table_info → rank_graph_builder | Rank 表解析结果 |
| `PhyTopo`（单例） | phy_topo_builder → rank_graph_builder / detour_service / updater | 全局物理拓扑 |
| `Graph<PhyTopo::Node, PhyTopo::Link>` | phy_topo → rank_graph_builder | 各层物理图（通过 `GetTopoGraph` 读取） |
| `RankGraph` | rank_graph_builder → 通信运行时 | 逻辑拓扑图，供运行时查询 |
| `NetInstance::Path` | rank_graph → 传输层 | 通信路径（通过 `GetPaths` 返回） |

### 7.3 NodeId 编码约定

- **PhyTopo::Peer::GetId(localId)** = `localId`（bit 32 = 0）
- **PhyTopo::Fabric::GetId()** = `1 << 32`（bit 32 = 1）
- **NetInstance::Peer::GenerateNodeId(rankId)** = `rankId`（bit 32 = 0）
- **NetInstance::Fabric::GenerateNodeId(fabricId)** = `fabricId | (1 << 32)`（bit 32 = 1）

bit 32 区分 PEER（0）和 FABRIC（1），低 32 位携带 rank/local/fabric ID。

---

## 8. 设计模式

1. **单例模式**：`PhyTopo::GetInstance()`、`PhyTopoBuilder::GetInstance()`、`DetourService::GetInstance()` 均使用函数局部静态变量。`PhyTopo` 是进程级物理拓扑注册表；builder 是幂等的（由 `IsInitFinished()` + `std::mutex` 保护）。

2. **建造者模式**：`PhyTopoBuilder` 构建 `PhyTopo`；`RankGraphBuilder` 构建 `RankGraph`。两者都提供 `Build`/`RecoverBuild` 重载（字符串输入 vs 内存对象输入）。

3. **模板方法模式**：`RankGraphBuilder::BuildRankGraph()` 是模板方法，按序调用各步骤（`BuildFromRankTable` → `BuildPeer2PeerLinks` → `UpdateRankGraph(64+1)` → `UpdateTopoInstForMyRankOnly` → `InsertDetourLinks` → `SetEndpointDesc` → `InitFinish`）。

4. **策略模式 / 多态**：`NetInstance` 是抽象类（`GetPaths()=0`），`InnerNetInstance` vs `ClosNetInstance` 是按 `NetType`（TOPO_FILE_DESC vs CLOS）选择的具体策略。

5. **组合模式**：`PhyTopo::Node`/`Peer`/`Fabric` 和 `NetInstance::Node`/`Peer`/`Fabric` 使用统一的 `Node` 接口和两种叶子类型；`Graph<NodeType,EdgeType>` 泛型组合节点/边。

6. **两级图模型**：物理图（端口、无 IP）与逻辑图（IP 寻址）清晰分离，builder 使用 rank table 的端口→地址映射将物理图投影到逻辑图。

7. **数据驱动规则表**：绕行路由编码为静态 `unordered_map` 查找表（`detour_rules.cc`），运行时按内部 rank 行列布局和环境配置选择。

8. **快照/恢复**：`TopoInfo`、`RankTableInfo` 及其子对象实现对称的 `BinaryStream` 序列化/反序列化，支持 `RecoverBuild` 从序列化快照重建拓扑。

---

## 9. 构建依赖关系

### 9.1 CMake 构建顺序

顶层 `CMakeLists.txt` 按以下顺序添加子目录：

```
common → phy_topo → phy_topo_builder → rank_graph → rank_graph_builder → rank_table_info → topo_info
```

### 9.2 编译目标

| 模块 | 编入 `hccl_v2`（Host侧） | 编入 `ccl_kernel`（Device侧） |
|---|---|---|
| common | `conn_interface.cc` | `conn_interface.cc` |
| phy_topo | `phy_topo.cc` | — |
| phy_topo_builder | `phy_topo_builder.cc` | — |
| rank_graph | `net_instance.cc`, `rank_graph.cc` | `net_instance.cc`, `rank_graph.cc` |
| rank_graph_builder | `rank_graph_builder.cc`, `detour_rules.cc`, `detour_service.cc`, `updater_for_64_plus_1.cc` | — |
| rank_table_info | 全部 `.cc`（含 `changed_rank_info.cc`） | 除 `changed_rank_info.cc` 外全部 |
| topo_info | `edge_info.cc`, `peer_info.cc`, `topo_info.cc` | — |

> 注：`phy_topo`、`phy_topo_builder`、`rank_graph_builder`、`topo_info` 为**仅 Host 侧**编译；`common`、`rank_graph`、`rank_table_info` 同时编入 Host 和 Device 侧，因为 rank 图数据结构和 rank table 解析在 kernel 侧也需要可用。

### 9.3 头文件依赖

- 所有模块依赖 `common/topo_common_types.h` 和 `common/graph.h`。
- `phy_topo_builder` → `phy_topo`、`topo_info`、`edge_info`。
- `rank_graph` → `net_instance`（自身）、`rank_table_info`、`graph.h`。
- `rank_graph_builder` → `rank_gph.h`、`rank_table_info`、`phy_topo`、`topo_info`、`updater_for_64_plus_1`、`phy_topo_builder`、`detour_service`。
- `detour_service` → `phy_topo`、`rank_gph`、`detour_rules`、`env_config`。
- `updater_for_64_plus_1` → `rank_table_info`、`rank_gph`、`phy_topo`。

---

## 10. 外部调用入口

| 文件:行号 | 调用方 | 说明 |
|---|---|---|
| `src/legacy/ascend950/framework/communicator/communicator_impl.cc:1356` | `CommunicatorImpl::InitRankGraph` | **主入口**。创建 `RankGraphBuilder`，调用 `Build(ranktable, topoPath, myRank)`，存储 `rankGraph`、`ranktableInfo`、`topoInfo`。 |
| `src/legacy/ascend950/framework/communicator/communicator_impl.cc:2357` | `CommunicatorImpl::RecoverRankGraphData` | **恢复入口**。调用 `RecoverBuild(snapShotComm.rankTableInfo, snapShotComm.topoInfo, myRank)`。 |
| `src/legacy/ascend950/framework/topo/rank_info_detect/rank_info_detect_client.cc:476` | `RankInfoDetectClient::HostListenPortDetect` | 调用 `PhyTopoBuilder::GetInstance().Build(topoPath)` 查询 host RDMA 链路。 |
| `src/legacy/ascend950/framework/resource_manager/socket/socket_manager.cc:251` | `SocketManager::ServerInitAll` | 调用 `PhyTopoBuilder::GetInstance().Build(topoPath)` 查询物理图边以开启监听 socket。 |

---

## 11. 总结

`new_topo_builder` 是 HCCL 拓扑构建的核心子系统，采用**两阶段构建管线**设计：

1. **物理拓扑构建阶段**：`PhyTopoBuilder` 从 `topo.json` 解析物理连接，构建基于端口的 `PhyTopo` 物理图单例。
2. **逻辑 Rank 图构建阶段**：`RankGraphBuilder` 作为编排器，结合 `RankTableInfo`（rank 表）和 `PhyTopo`（物理图），构建基于 IP 的 `RankGraph` 逻辑图。构建过程依次完成：基础图构建、peer2peer 链路构建、64+1 备用设备更新、拓扑实例更新、绕行链路插入、端点描述符设置。

模块的核心设计亮点包括：物理图与逻辑图的两级分离（端口 vs IP）、策略模式的多态路径查找（`InnerNetInstance` vs `ClosNetInstance`）、数据驱动的绕行规则表、以及完整的快照/恢复能力。产出的 `RankGraph` 是 HCCL 通信运行时查询通信路径、构建传输、创建子通信器的核心数据结构。
