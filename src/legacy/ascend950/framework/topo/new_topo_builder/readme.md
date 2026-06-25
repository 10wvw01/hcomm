# HCCL 拓扑管理模块介绍

## 元数据

- **分析日期**：2026-06-24
- **分析版本**：v1.0
- **代码路径**：`src/legacy/ascend950/framework/topo/new_topo_builder`
- **平台**：Ascend 950 (CANN)

---

## 目录

- [1. 功能描述](#1-功能描述)
- [2. 目录描述](#2-目录描述)
- [3. 流程描述](#3-流程描述)
- [4. 数据描述](#4-数据描述)
- [5. 接口描述](#5-接口描述)
- [6. 使用限制](#6-使用限制)

---

## 1. 功能描述

### 1.1 背景

昇腾 950 芯片代际使用 Unified Bus（UB）灵衢总线组网，在不同产品形态（单卡、服务器、POD 集群）中采用 MESH 和 CLOS 两种拓扑组网方式。按通信质量和范围，网络划分为多层：

| 网络层级 | 说明 | 地址类型 |
|---------|------|---------|
| 0 | 通信质量最高，时延最低。MESH 组网，同 NPU 单板内 fullmesh 或 POD 框级网络 | EID |
| 1 | 通信质量次高。CLOS 组网，超节点范围（scale-up） | EID |
| 2 | 通信质量最低。CLOS 组网，整个集群范围（scale-out，ROCE/UBOE） | IP |

### 1.2 功能介绍

`src/legacy/ascend950/framework/topo/new_topo_builder` 是HCCL在Ascend 950代际的**拓扑模块**目录，负责基于`ranktable文件和topo文件`生成集合通信拓扑图（`RankGraph`），并通过`RankGraph`提供拓扑信息查询功能。

HCCL拓扑模块采用**两阶段构建**（`PhyTopo → RankGraph`）设计，最终生成的 `RankGraph` 是HCCL查询通信链路、创建子通信域等功能依赖的核心数据结构。

核心功能包括：

1. **物理拓扑图构建**：从 `topo.json` 文件解析物理连接关系，构建基于端口的 `PhyTopo` 物理拓扑单例。`PhyTopo`单例中包含多个层级的物理拓扑图（`Graph`结构)
    - **输入**：topo文件（`topo.json`）
    - **输出**：物理拓扑实例（`PhyTopo`，进程粒度的单例）
    - **调用时机**：通信域初始化阶段
2. **RankGraph构建**：结合 `ranktable.json`（rank 表）和 `PhyTopo`（物理图），构建包含通信地址的 `RankGraph` 逻辑图。构建过程依次完成：基础图构建（包含节点构建和layer-1及以上层级的鹏儿net链路构建）、layer-0的peer2peer链路构建、64+1 备用设备更新（当前无场景使用）、`TopoInstance`更新、绕行链路插入、`EndpointDesc`设置。
    - **输入**：`ranktable.json`文件、`PhyTopo`实例
    - **输出**：`RankGraph`对象（通信域粒度）
    - **调用时机**：通信域初始化阶段
3. **拓扑查询接口**：通过C API对外提供网络层级查询、链路查询、拓扑类型查询、本卡的Endpoint信息查询等能力，供HCCL算子执行时的算法选择、通信链路查询等流程使用。
    - **输入**：通信域对象（包含对应的`RankGraph`对象）
    - **输出**：不同的拓扑信息（取决于每个接口的功能，下面会分别介绍）
    - **调用时机**：HCCL通信算法选择、通信连接创建、心跳特性中查询指定rank的设备Id等


---

## 2. 目录描述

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

### 子模块说明

| 子模块 | 用途说明 |
|--------|---------|
| **common/** | 公共基础组件。定义拓扑通用类型（`NodeId`/`LocalId`、链路方向/协议/类型/网络类型等枚举）、通用有向图模板类 `Graph<NodeType, EdgeType>`、连接接口抽象 `ConnInterface`。 |
| **phy_topo/** | 物理拓扑数据结构。定义 `PhyTopo` 单例类，按网络层（`netLayer`）存储物理图，封装节点（`Peer`/`Fabric`）、链路（`Link`）与连接接口，提供物理层面的拓扑查询能力。 |
| **phy_topo_builder/** | 物理拓扑构建器。`PhyTopoBuilder` 单例，从拓扑文件路径加载 `TopoInfo`，根据边信息创建 `Graph<PhyTopo::Node, PhyTopo::Link>` 图结构，并支持基于已有 `TopoInfo` 的恢复构建。 |
| **rank_graph/** | Rank 图数据结构。定义 `RankGraph` 类（按网络分层管理 `NetInstance` 与 Peer）和 `NetInstance` 类（封装 Peer、Fabric、ConnInterface、Path 等通信实例抽象），是图的核心节点/边载体。 |
| **rank_graph_builder/** | Rank 图构建器。`RankGraphBuilder` 结合 `RankTableInfo` 与 `TopoInfo` 构建 `RankGraph`（构建 Peer2Peer 链路、Peer2Net 链路、Fabric 信息）。包含绕行规则表 `detour_rules`、绕行服务 `detour_service`、以及 `updater_for_64_plus_1`（64+1 备份平面更新逻辑）。 |
| **rank_table_info/** | Rank Table 信息模型。定义 `RankTableInfo`（全局 rank 表）、`NewRankInfo`（单个 rank 信息）、`RankLevelInfo`（网络层级信息）、`AddressInfo`（地址信息）、`ControlPlane`（控制平面）、`ChangedRankInfo`（动态 rank 变更），均支持 JSON 反序列化与二进制流序列化。 |
| **topo_info/** | 拓扑文件信息模型。定义 `TopoInfo`（拓扑描述）、`PeerInfo`（物理节点 localId）、`EdgeInfo`（物理边：netLayer/linkType/topoType/协议/端口），用于描述物理拓扑文件内容。 |


---

## 3. 流程描述

### 3.1 RankGraph 构建软件时序图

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

    Note over Builder,Updater: 步骤3c: 64+1 备用设备更新（当前无使用场景，可先忽略）
    Builder->>Updater: UpdateRankGraph(rankGraph_, rankTable_)
    alt 存在备用设备 (localId=64)
        Updater->>RankGraph: 修改 netInstance → 替换故障设备链路、添加 peer2backup、删除 backup→fabric
    end

    Note over Builder: 步骤3d: 更新myRank所属的拓扑实例（TopoInstance）
    Builder->>Builder: UpdateTopoInstForMyRankOnly() → 记录 topoInstId/topoType

    Note over Builder,Detour: 步骤3e: 插入绕行链路
    Builder->>Detour: GetInstance().InsertDetourLinks(rankGraph_, rankTable_)
    alt rankTable.detour && 环境配置启用
        Detour->>Detour: 选择绕行规则表（按 inner ranks 行列布局选 DETOUR_2P/4P）
        loop 每个 (src, dst) 对
            Detour->>RankGraph: 添加2跳绕行链路（SEND_ONLY / RECV_ONLY，经中间 peer 转发）
        end
    end

    Note over Builder: 步骤3f: 设置myRank的EndpointDescs
    Builder->>Builder: SetEndpointDesc() → 为 myRank 的 peer 构建 EndpointDesc
    Builder->>RankGraph: InitFinish()
    Builder->>RankGraph: Dump()
    end

    Builder-->>Caller: return unique_ptr<RankGraph>
```

### 3.2 RankGraph 使用软件时序图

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

---

## 4. 数据描述

### 4.1 物理拓扑层类图（PhyTopo 及其内部类）

```mermaid
classDiagram
    class PhyTopo {
        -topos: map~u32, Graph~
        -initFlag: bool
        +GetInstance() PhyTopo$
        +AddTopoGraph(netLayer, graph)
        +GetTopoGraph(netLayer) Graph
        +InitFinish()
        +IsInitFinished() bool
        +Clear()
        +Dump()
        +IsNetLayerExisted(netLayer) bool
    }

    class ConnInterface {
        -ports: set~string~
        -pos: AddrPosition
        -linkType: LinkType
        -linkProtocols: set~LinkProtocol~
        +GetPorts() set~string~
        +GetPos() AddrPosition
        +GetLinkType() LinkType
        +GetLinkProtocols() set~LinkProtocol~
        +Describe() string
    }

    class Node {
        #type: NodeType
        #interfaces: vector~ConnInterface~
        +GetType() NodeType
        +AddConnInterface(iface)
        +IterIfaces() IfaceIterator
        +Describe() string*
        +GetId() NodeId~$
    }

    class Peer {
        -localId: LocalId
        +Peer(localId)
        +GetLocalId() LocalId
        +GetId(localId) NodeId$
        +Describe() string
    }

    class Fabric {
        +Fabric()
        +GetId() NodeId$
        +Describe() string
    }

    class LinkAttributes {
        +linktype: LinkType
        +protocols: set~LinkProtocol~
    }

    class Link {
        -sourceIface: ConnInterface
        -targetIface: ConnInterface
        -source: Node
        -target: Node
        -linkProtocols: set~LinkProtocol~
        -linkType: LinkType
        -direction: LinkDirection
        -topoType: TopoType
        -topoInstId: u32
        -hop: u32
        +GetSourceIFace() / GetTargetIFace()
        +GetSourceNode() / GetTargetNode()
        +GetType() / GetLinkProtocols()
        +GetLinkDirection() / GetTopoType()
        +GetTopoInstId() / GetHop()
        +Describe() string
    }

    class Graph {
        -edges: map~NodeId, ...~
        -nodes: map~NodeId, NodeType~
        +HasNode(id) bool
        +HasEdge(src, dst) bool
        +GetEdges(src, dst) vector~EdgeType~
        +AddNode(id, node)
        +AddEdge(src, dst, edge)
        +DeleteEdge(src, dst)
        +TraverseNode(fn)
        +TraverseEdge(src, fn)
    }

    Peer --|> Node
    Fabric --|> Node
    Link o--> ConnInterface : sourceIface/targetIface
    Link o--> Node : source/target
    PhyTopo o--> "1..*" Graph : topos

    note for Peer "NodeId 编码: Peer::GetId = localId (bit32=0)"
    note for Fabric "NodeId 编码: Fabric::GetId = 1 << 32 (bit32=1)"
```

### 4.2 RankGraph 层类图（RankGraph / NetInstance 及其内部类）

```mermaid
classDiagram
    class RankGraph {
        -peers_: RankId2PeerMap
        -netInsts_: Level2Id2NetInst
        -innerRanks_: set~RankId~
        -myRank_: RankId
        -initFlag_: bool
        +AddPeer(peer)
        +AddNetInstance(level, netInstId, netInst)
        +InitInnerRanks() / InitFinish()
        +HasRank(rankId) bool
        +GetRankSize() u32
        +GetMyRank() RankId
        +GetNetInstanceByNetInstId(level, id) NetInstance
        +GetNetInstanceByRankId(rankId, level) NetInstance
        +GetPaths(netLayer, sRank, dRank) vector~Path~
        +GetLocalInstRanks() set~RankId~
        +CreateSubRankGraph(rankIds) RankGraph
        +GetEndpointNum() / GetEndpointDesc() / GetEndpointInfo()
        +GetPackedData(levelRankPairs)
        +Dump()
    }

    class NetInstance {
        #netLayer: u32
        #netInstId: string
        #netType: NetType
        #rankIds: set~RankId~
        #peers: map~RankId, Peer~
        #localIdsMap: map~LocalId, RankId~
        #fabrics: vector~Fabric~
        #vGraph: Graph
        +GetNetLayer() / GetNetInstId() / GetNetType()
        +GetRankIds() / GetRankSize() / HasNode()
        +GetPeers() / GetFabrics() / GetGraph()
        +AddRankId(rankId) / AddNode(node) / AddLink(link)
        +UpdateTopoInst(...) / GetTopoInstsByLayer(...)
        +GetPaths(srcRankId, dstRankId) vector~Path~*
        +Describe()
        #AddPeer(peer) / AddFabric(fabric)
    }

    class InnerNetInstance {
        +GetPaths(srcRankId, dstRankId) vector~Path~
    }

    class ClosNetInstance {
        +GetPaths(srcRankId, dstRankId) vector~Path~
    }

    class NI_Node {
        #nodeId_: NodeId
        #interfacesMap_: map~u32, vector~ConnInterface~~
        #endpointToIfaceMap_: map~pair, ConnInterface~
        #type_: NodeType
        +AddConnInterface(layer, iface)
        +GetType() / GetIfacesByLayer(layer)
        +GetNodeId() / GetInterfacesMap()
        +SetEndpointToIface(...) / GetEndpointToIfaceMap()
        +Describe() string*
    }

    class NI_Peer {
        -rankId_: RankId
        -localId_: LocalId
        -replacedLocalId_: LocalId
        -deviceId_: DeviceId
        -devicePort_: u32
        -hostPort_: u32
        -netLayers_: set~u32~
        -portAddrMapLayer0_: map~string, IpAddress~
        -netInsts_: vector~NetInstance~
        +GenerateNodeId(rankId) NodeId$
        +AddNetInstance(netInst)
        +GetRankId() / GetLocalId() / GetDeviceId()
        +GetNetInstance(idx) / GetLevels()
        +Describe() string
    }

    class NI_Fabric {
        -fabricId_: FabricId
        -planeId_: PlaneId
        +GenerateNodeId(fabricId) NodeId$
        +GetPlaneId() PlaneId
        +Describe() string
    }

    class NI_Link {
        -source_: Node
        -target_: Node
        -sourceIface_: ConnInterface
        -targetIface_: ConnInterface
        -type_: LinkType
        -linkProtocols_: set~LinkProtocol~
        -direction_: LinkDirection
        -hop_: u32
        +GetSourceIface() / GetTargetIface()
        +GetSourceNode() / GetTargetNode()
        +GetType() / GetLinkProtocols()
        +GetLinkDirection() / GetHop()
        +Describe() / IsEmpty()
    }

    class NI_ConnIface {
        -addr: IpAddress
        -ports: set~string~
        -pos: AddrPosition
        -linkType: LinkType
        -linkProtocols: set~LinkProtocol~
        -localDieId_: u32
        -topoType: TopoType
        -topoInstId: u32
        +GetAddr() / GetPorts() / GetPos()
        +GetLinkType() / GetLinkProtocols()
        +GetTopoType() / GetTopoInstId()
        +Describe()
    }

    class Path {
        +links: vector~Link~
        +direction: LinkDirection
    }

    class TopoInstance {
        +topoInstId: u32
        +topoType: TopoType
        +ranks: set~RankId~
    }

    RankGraph o--> "1..*" NetInstance : netInsts_
    InnerNetInstance --|> NetInstance
    ClosNetInstance --|> NetInstance
    NI_Peer --|> NI_Node
    NI_Fabric --|> NI_Node
    NI_Link o--> NI_Node : source/target
    NI_Link o--> NI_ConnIface : iface
    NetInstance o--> Path : GetPaths 返回
    NetInstance o--> "1..*" TopoInstance : topoInsts_

    note for InnerNetInstance "NetType = TOPO_FILE_DESC\nGetPaths: 直连边 + 经Fabric两跳路径"
    note for ClosNetInstance "NetType = CLOS\nGetPaths: 仅经Fabric两跳路径"
```

### 4.3 RankGraph 生成器类图

```mermaid
classDiagram
    class RankGraphBuilder {
        -rankTable_: RankTableInfo
        -rankGraph_: RankGraph
        -peers_: RankId2PeerMap
        -tempNetInsts_: Level2Id2NetInst
        -myRank_: RankId
        -topoInfo_: TopoInfo
        -updaterFor64Plus1_: UpdaterFor64Plus1
        +Build(ranktableM, topoPath, myRank) RankGraph
        +Build(rankTableInfo, topoPath, myRank) RankGraph
        +GetRankTableInfo() RankTableInfo
        +GetTopoInfo() TopoInfo
        +RecoverBuild(rankTableInfo, topoInfo, myRank) RankGraph
        +SetEndpointDesc()
        -CheckMyRankInRankTable()
        -CheckNetLayerFromPhyTopo(...)
        -BuildRankGraph()
        -BuildFromRankTable()
        -BuildPeer2PeerLinks()
        -AddFabricInfo(level)
        -AddPeer2NetLink(...)
        -AddTopoDescFabricInfo()
        -UpdateTopoInstForMyRankOnly()
        -GetOrCreateNetInstance(...) / CreateNetInstance(...)
    }

    class PhyTopoBuilder {
        -topoInfo_: TopoInfo
        -phyTopoMutex_: mutex
        +GetInstance() PhyTopoBuilder$
        +Build(topoPath: string)
        +GetTopoInfo() TopoInfo
        +RecoverBuild(topoInfo: TopoInfo)
        -LoadTopoInfo(topoPath)
        -CreateGraph(edges: vector~EdgeInfo~)
    }

    class UpdaterFor64Plus1 {
        -replaceInfo: map~string, pair~LocalId, LocalId~~
        +SaveReplaceInfo(rankInfo: NewRankInfo)
        +UpdateRankGraph(rankGraph: RankGraph, rankTable: RankTableInfo)
        -UpdateNetInstance(...)
        -GetPeer2PlaneEdges(...)
        -AddPeer2BackupLinks(...)
        -IsSameX(...) / IsSameY(...)
        -GetLinkIndex(...)
    }

    class DetourService {
        -phyTopo: PhyTopo
        +GetInstance() DetourService$
        +InsertDetourLinks(rankGraph: RankGraph, rankTable: RankTableInfo)
        -DetourService(phyTopo: PhyTopo)
    }

    class RankTableInfo {
        +version: string
        +rankCount: u32
        +ranks: vector~NewRankInfo~
        +detour: bool
        +Deserialize(json, isCheck) HcclResult
        +GetBinStream() BinaryStream
        +Check() HcclResult
        +UpdateRankTable(localRankInfo)
        +Dump() / Describe()
    }

    class TopoInfo {
        +version: string
        +peerCount: u32
        +edgeCount: u32
        +peers: vector~PeerInfo~
        +edges: map~u32, vector~EdgeInfo~~
        +Deserialize(json) HcclResult
        +GetBinStream() BinaryStream
        +Describe() / Dump()
    }

    class PhyTopo {
        +GetInstance()$
        +AddTopoGraph(netLayer, graph)
        +GetTopoGraph(netLayer)
        +IsInitFinished()
    }

    class RankGraph {
        +AddPeer(...) / AddNetInstance(...)
        +GetPaths(...) / GetLocalInstRanks()
        +CreateSubRankGraph(rankIds)
        +GetEndpointDesc()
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

    note for RankGraphBuilder "编排器（Builder + 模板方法模式）\nBuildRankGraph() 顺序执行:\n1. BuildFromRankTable\n2. BuildPeer2PeerLinks\n3. UpdaterFor64Plus1.UpdateRankGraph\n4. UpdateTopoInstForMyRankOnly\n5. DetourService.InsertDetourLinks\n6. SetEndpointDesc\n7. InitFinish"
```

---

## 5. 接口描述

RankGraph 对外提供的接口定义于 `include/hccl/hccl_rank_graph.h`，具体实现位于 `src/coll_communicator_mgr/api_c_adpt/coll_comm_rank_graph_a_adpt.cc`。以下接口均以 `HcclComm comm`（通信域句柄）为入参，返回 `HcclResult` 状态码。

### 5.1 分层调用

拓扑管理模块采用**分层委托**设计，对用户提供查询功能。从底层数据到用户 API 共 6 层：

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

### 5.2 基础查询接口

| 接口 | 签名 | 输入 | 输出 | 说明 |
|------|------|------|------|------|
| `HcclRankGraphGetLayers` | `HcclResult HcclRankGraphGetLayers(HcclComm comm, uint32_t **netLayers, uint32_t *netLayerNum)` | `comm` | `netLayers`：网络层编号数组（库内托管）；`netLayerNum`：层数 | 查询本 rank 在通信域中的所有网络层次 |
| `HcclRankGraphGetRankSizeByLayer` | `HcclResult HcclRankGraphGetRankSizeByLayer(HcclComm comm, uint32_t netLayer, uint32_t *rankNum)` | `comm`、`netLayer` | `rankNum`：rank 数量 | 查询本 rank 在指定层所在 netInstance 的 rank 数 |
| `HcclRankGraphGetRanksByLayer` | `HcclResult HcclRankGraphGetRanksByLayer(HcclComm comm, uint32_t netLayer, uint32_t **ranks, uint32_t *rankNum)` | `comm`、`netLayer` | `ranks`：rank ID 数组（库内托管）；`rankNum`：数量 | 查询本 rank 在指定层所在 netInstance 的全部 rank 列表 |
| `HcclRankGraphGetTopoTypeByLayer` | `HcclResult HcclRankGraphGetTopoTypeByLayer(HcclComm comm, uint32_t netLayer, CommTopo *topoType)` | `comm`、`netLayer` | `topoType`：`CommTopo` 枚举（CLOS/1DMESH/910_93/A2AXSERVER/CUSTOM） | 查询指定层的硬件连接拓扑类型 |
| `HcclRankGraphGetInstSizeListByLayer` | `HcclResult HcclRankGraphGetInstSizeListByLayer(HcclComm comm, uint32_t netLayer, uint32_t **instSizeList, uint32_t *listSize)` | `comm`、`netLayer` | `instSizeList`：各 netInstance 的 size 列表（库内托管）；`listSize`：netInstance 个数 | 查询指定层所有 netInstance 的 size 列表 |
| `HcclRankGraphGetLinks` | `HcclResult HcclRankGraphGetLinks(HcclComm comm, uint32_t netLayer, uint32_t srcRank, uint32_t dstRank, CommLink **links, uint32_t *linkNum)` | `comm`、`netLayer`、`srcRank`、`dstRank` | `links`：`CommLink` 数组（库内托管）；`linkNum`：链路数 | 查询指定层两 rank 间的通信链路列表 |

### 5.3 拓扑实例查询接口（experimental）

| 接口 | 签名 | 输入 | 输出 | 说明 |
|------|------|------|------|------|
| `HcclRankGraphGetTopoInstsByLayer` | `HcclResult HcclRankGraphGetTopoInstsByLayer(HcclComm comm, uint32_t netLayer, uint32_t **topoInsts, uint32_t *topoInstNum)` | `comm`、`netLayer` | `topoInsts`：拓扑实例 ID 数组（库内托管）；`topoInstNum`：数量 | 查询本 rank 在指定层的拓扑实例 ID 列表 |
| `HcclRankGraphGetTopoType` | `HcclResult HcclRankGraphGetTopoType(HcclComm comm, uint32_t netLayer, uint32_t topoInstId, CommTopo *topoType)` | `comm`、`netLayer`、`topoInstId` | `topoType`：`CommTopo` 枚举 | 查询指定拓扑实例的拓扑类型 |
| `HcclRankGraphGetRanksByTopoInst` | `HcclResult HcclRankGraphGetRanksByTopoInst(HcclComm comm, uint32_t netLayer, uint32_t topoInstId, uint32_t **ranks, uint32_t *rankNum)` | `comm`、`netLayer`、`topoInstId` | `ranks`：rank ID 数组（库内托管）；`rankNum`：数量 | 查询指定拓扑实例包含的 rank 列表 |

### 5.4 端点查询接口（experimental）

| 接口 | 签名 | 输入 | 输出 | 说明 |
|------|------|------|------|------|
| `HcclRankGraphGetEndpointNum` | `HcclResult HcclRankGraphGetEndpointNum(HcclComm comm, uint32_t layer, uint32_t topoInstId, uint32_t *num)` | `comm`、`layer`、`topoInstId` | `num`：端点数量 | 查询指定拓扑实例的端点数量 |
| `HcclRankGraphGetEndpointDesc` | `HcclResult HcclRankGraphGetEndpointDesc(HcclComm comm, uint32_t layer, uint32_t topoInstId, uint32_t *descNum, EndpointDesc *endpointDesc)` | `comm`、`layer`、`topoInstId`、`descNum`（期望数量）、`endpointDesc`（调用方分配） | `descNum`：实际数量；`endpointDesc`：端点描述符数组 | 查询指定拓扑实例的端点描述符列表 |
| `HcclRankGraphGetEndpointInfo` | `HcclResult HcclRankGraphGetEndpointInfo(HcclComm comm, uint32_t rankId, const EndpointDesc *endpointDesc, EndpointAttr endpointAttr, uint32_t infoLen, void *info)` | `comm`、`rankId`、`endpointDesc`、`endpointAttr`（BW_COEFF/DIE_ID/LOCATION）、`infoLen` | `info`：属性值缓冲区 | 查询指定端点的拓扑属性（带宽系数/Die ID/位置） |

### 5.5 异构组网查询接口

| 接口 | 签名 | 输入 | 输出 | 说明 |
|------|------|------|------|------|
| `HcclGetHeterogMode` | `HcclResult HcclGetHeterogMode(HcclComm comm, HcclHeterogMode *mode)` | `comm` | `mode`：`HcclHeterogMode` 枚举（HOMOGENEOUS/MIX_A2_A3） | 查询通信域的异构组网模式 |

### 5.6 内存管理约定

> **重要约束**：所有返回指针（`netLayers`、`ranks`、`links`、`topoInsts`、`instSizeList` 等）的内存由库内管理，调用者**严禁释放**。同一通信域重复调用可能使前次结果失效，调用方应及时复制返回数据。`HcclRankGraphGetEndpointDesc` 的 `endpointDesc` 数组除外，由调用方分配和管理。

---

## 6. 使用限制

### 6.1 支持的产品形态

当前支持以下昇腾 950 产品形态的拓扑构建（来源：topo_addr_info目录）：

| 产品形态 | mainboard_id | 网络层规划 |
|---------|-------------|-----------|
| 单卡无 MESH | `0x68` | layer-3 ROCE |
| 2 卡 MESH | `0x6a` | layer-0 MESH + layer-3 ROCE |
| 4 卡 MESH | `0x6c` | layer-0 MESH + layer-3 ROCE |
| Type1 服务器 | `0x23` | layer-0 MESH + layer-1 CLOS（双 die 双平面） |
| 8P MESH 服务器 | `0x25` | layer-0 MESH + layer-1 CLOS（超节点 scale-up） |
| 8P MESH + UBOE 服务器 | `0x27` | layer-0 MESH + layer-1 CLOS + layer-2 UBOE（scale-out） |
| 8P MESH 无超节点 | `0x29` | layer-0 MESH |
| 8P MESH 无超节点 + UBOE | `0x2B` | layer-0 MESH + layer-2 UBOE |
| UBX 服务器 | `0x44` | layer-0 MESH + CLOS |
| POD 集群 | `0x07` | layer-0 MESH + layer-1 CLOS（多平面） |
| POD 2D 集群 | `0x03` | layer-0 MESH + layer-1 CLOS（多平面） |

### 6.2 规格约束

1. **网络层数**：最大支持 8 层网络（`MAX_NET_LEVEL_NUM`）。
2. **拓扑文件**：需通过 `/etc/hccl_rootinfo.json` 或驱动安装目录下的 `driver/topo/950/*.json` 提供。
3. **绕行（detour）**：需 ranktable 中 `detour` 字段为 `true` 且环境配置启用时才插入绕行链路。

### 6.3 64+1 场景说明

当前昇腾 950 **暂不考虑 64+1 场景**。虽然代码中保留了 `UpdaterFor64Plus1` 备用设备更新逻辑（用于 localId=64 的备用设备链路替换），但 950 平台实际不会触发该流程。该机制主要面向未来可能的故障备用设备场景，当前不作为支持特性。
