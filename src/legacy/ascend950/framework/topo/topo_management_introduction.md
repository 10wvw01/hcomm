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
- [4. 数据流](#4-数据流)

---

## 1. 模块概述

`src/legacy/ascend950/framework/topo/` 是 HCCL 在 Ascend 950 平台的**拓扑管理框架**目录，负责物理拓扑发现、Rank 信息收集与交换、以及通信图构建。整个目录构成 HCCL 在 ascend950 的拓扑管理体系，涵盖从硬件地址发现到逻辑通信图构建的完整流程。

---

## 2. 软件目录

```
topo/
├── CMakeLists.txt                          # 顶层构建文件
├── port.h                                  # 端口（Port）类型与数据结构定义
├── virtual_topo.h                          # 虚拟拓扑 LinkData 类声明
├── virtual_topo.cc                         # LinkData 反序列化实现
├── topo_management_introduction.md         # 本文档
│
├── new_topo_builder/                       # 新拓扑构建器（核心模块）
│   ├── CMakeLists.txt
│   ├── common/                             # 公共基础组件（类型定义、图模板、连接接口）
│   ├── phy_topo/                           # 物理拓扑数据结构（PhyTopo 单例）
│   ├── phy_topo_builder/                   # 物理拓扑构建器（从 topo.json 构建 PhyTopo）
│   ├── rank_graph/                         # Rank 图数据结构（RankGraph / NetInstance）
│   ├── rank_graph_builder/                 # Rank 图构建器（detour 绕行、64+1 备份平面）
│   ├── rank_table_info/                    # Rank Table 信息模型（JSON 反序列化 + 二进制序列化）
│   └── topo_info/                          # 拓扑文件信息模型（TopoInfo / EdgeInfo / PeerInfo）
│
├── rank_info_detect/                       # Rank 信息检测与交换
│   ├── CMakeLists.txt
│   ├── rank_info_detect.h / .cc            # RankInfoDetect 主入口（服务端/客户端状态机）
│   ├── rank_info_detect_service.h / .cc    # 服务端实现（收集各 rank 拓扑信息，汇总 RankTableInfo）
│   ├── rank_info_detect_client.h / .cc     # 客户端实现（上报本地信息，接收汇总 rank table）
│   ├── rank_info_dispatcher.h / .cc        # 拓扑信息分发器（并发分发 rank table 数据）
│   ├── root_handle_v2.h                    # 根句柄 V2 结构体（ip/listenPort/网络模式等）
│   ├── socket_agent.h / .cc                # Socket 封装（SendMsg/RecvMsg 消息收发）
│   ├── bootstrap_ip.h / .cc               # 获取 NPU 引导 IP 地址
│   └── preempt_port_manager.h / .cc        # 端口抢占管理器（IP+port 粒度端口占用计数）
│
└── topo_addr_info/                         # 拓扑地址信息生成（独立 C 共享库，仅 host 侧）
    ├── CMakeLists.txt                      # 构建共享库 topoaddrinfo
    ├── README.md                           # 模块说明（950 组网方式、网络层级、地址规划）
    ├── include/
    │   └── topo_addr_info.h                # 对外 C 接口（GetSize/GetTopoFilePath/Get）
    └── src/
        ├── topo_addr_info.c                # 核心实现（按 mainboard_id 分派到产品形态）
        ├── topo.h / topo.c                 # 拓扑文件路径解析
        ├── hal.h / hal.c                   # 硬件抽象层（EID 数据结构、硬件访问接口）
        ├── rank_info_types.h / rank_info_types.c  # Rank 信息 C 层数据类型定义
        ├── eid_util.h / eid_util.c         # EID 解析工具（128bit EID → 物理端口/die ID）
        ├── host_rdma.h / host_rdma.c       # Host RDMA 地址获取
        ├── pcie_nic.h / pcie_nic.c         # PCIe NIC / RoCE 地址获取
        ├── product_card.h / product_card.c       # 单卡产品形态实现
        ├── product_server.h / product_server.c   # 服务器产品形态实现（8P MESH/Type1/UBOE/UBX）
        └── product_pod.h / product_pod.c         # POD 集群产品形态实现（CLOS 多平面组网）
```

### 2.1 根目录文件说明

| 文件 | 用途说明 |
|------|---------|
| **CMakeLists.txt** | 顶层构建文件。添加 `new_topo_builder`、`rank_info_detect` 子目录；当 `PRODUCT_SIDE` 为 `host` 时添加 `topo_addr_info`；将 `virtual_topo.cc` 编译进 `hccl_v2` 和 `ccl_kernel` 目标。 |
| **port.h** | 定义端口类型与数据结构。包含 `PortDeploymentType`（P2P/DEV_NET/HOST_NET）、`ConnectProtoType`（HCCS/PCIE/TCP/RDMA/UB/UBOE）、`LinkProtoType` 枚举，以及 `BasePortType`/`P2PPortType`/`DevNetPortType`/`HostNetPortType` 端口类型类和 `PortData` 端口数据类（封装 rankId、类型、协议、地址等），提供协议转换辅助函数和 `std::hash` 特化。 |
| **virtual_topo.h** | 定义虚拟拓扑中的 `LinkData`（链路数据）类。封装一条通信链路的完整信息（端口类型、链路协议、本端/远端 RankId 与端口 ID、IP 地址、跳数 hop、方向、dieId、portGroupSize、fullmesh 标志、socket 复用索引等），可从 `NetInstance::Path` 构造，支持序列化比较和哈希。 |
| **virtual_topo.cc** | `LinkData` 的实现，主要是从二进制流（`vector<char>`）反序列化构造 `LinkData` 的逻辑。 |

---

## 3. 子模块说明

### 3.1 new_topo_builder/（新拓扑构建器）

核心的拓扑构建模块，采用**两阶段构建管线**设计。顶层 `CMakeLists.txt` 添加了 7 个子模块：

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

### 3.2 rank_info_detect/（Rank 信息检测与交换）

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
| **preempt_port_manager.h / .cc** | `PreemptPortManager` 单例类，以 IP+port 粒度管理已抢占的端口计数器，提供 `ListenPreempt`（抢占端口）和 `Release`（释放端口）。 |

### 3.3 topo_addr_info/（拓扑地址信息生成）

独立的 C 共享库（`topoaddrinfo`），仅在 `PRODUCT_SIDE` 为 `host` 时构建。根据产品形态（MESH/CLOS 组网）发现每条通信边的端点地址，按网络层级（0=MESH 板内/框级、1=CLOS 超节点 scale-up、2=CLOS/ROCE scale-out）规划地址。

| 文件 | 用途说明 |
|------|---------|
| **include/topo_addr_info.h** | 对外 C 接口头文件。提供 `TopoAddrInfoGetSize`（获取 rankinfo 大小）、`TopoAddrInfoGetTopoFilePath`（获取拓扑文件路径）、`TopoAddrInfoGet`（获取 rankinfo JSON 内容）。 |
| **src/topo_addr_info.c** | 核心实现。通过 `mainboard_id` 查表分派到不同产品形态的获取函数。 |
| **src/topo.h / topo.c** | 拓扑文件路径解析。`GetTopoFilePathFromFile`（从文件解析）、`TopoGetFilePath`（按 mainboard id 选择拓扑文件）。 |
| **src/hal.h / hal.c** | 硬件抽象层。定义 EID（128bit URMA 地址）数据结构、NPU 数量常量及硬件访问接口。 |
| **src/rank_info_types.h / rank_info_types.c** | Rank 信息 C 层数据类型定义（地址、网络层级、端口、拓扑路径长度等）。 |
| **src/eid_util.h / eid_util.c** | EID 解析工具。从 128bit EID 解析 UBEntityID、物理端口 ID、die ID 等。 |
| **src/host_rdma.h / host_rdma.c** | Host RDMA 地址获取。`GetNpuHostRdmaIp` 获取 NPU 主机侧 RDMA IP。 |
| **src/pcie_nic.h / pcie_nic.c** | PCIe NIC / RoCE 地址获取。`GetNpuRoceIp`（按 phy_id 获取 RoCE IP）、`GetIpByIfName`（按网卡接口名获取 IP）。 |
| **src/product_card.h / product_card.c** | 单卡产品形态实现。`GetCardRankInfoLen`、`GetCardRankInfo`、`GetCardRankInfoNoMesh`。 |
| **src/product_server.h / product_server.c** | 服务器产品形态实现。覆盖 8P MESH、Type1、UBOE、UBX 等多种 server 主板类型。 |
| **src/product_pod.h / product_pod.c** | POD 集群产品形态实现。对应 CLOS 多平面组网场景。 |

---

## 4. 数据流

整个 `topo/` 目录构成 HCCL 在 ascend950 的拓扑管理体系，数据流如下：

1. **地址发现**（`topo_addr_info/`，C 库，host 侧）：根据产品形态从硬件/拓扑文件发现每条边的端点地址（EID/IP），生成 rankinfo JSON。
2. **信息收集与交换**（`rank_info_detect/`，C++）：多 rank 间通过 socket 服务端/客户端架构收集各 rank 本地信息，汇总成统一的 `RankTableInfo`。
3. **拓扑构建**（`new_topo_builder/`，C++）：解析物理拓扑文件（`topo_info`）构建物理拓扑图（`phy_topo`/`phy_topo_builder`），结合 `RankTableInfo`（`rank_table_info`）构建每个 rank 视角的通信图 `RankGraph`（`rank_graph`/`rank_graph_builder`），处理绕行（detour）和 64+1 备份平面等特殊组网逻辑。`common/` 提供公共类型与图模板。
4. **虚拟拓扑抽象**（根目录 `port.h`/`virtual_topo.*`）：将构建好的图抽象为 `LinkData`/`PortData` 供上层通信使用。
