# topo_addr_info 模块分析文档

## 元数据

- **分析日期**：2026-06-24
- **分析版本**：v1.0
- **代码路径**：`src/legacy/ascend950/framework/topo/topo_addr_info/`
- **构建产物**：`libtopoaddrinfo.so`（共享库）
- **平台**：Ascend 950 (CANN)

---

## 目录

- [1. 功能说明](#1-功能说明)
- [2. 组网背景](#2-组网背景)
- [3. 软件模块说明](#3-软件模块说明)
- [4. 对外接口](#4-对外接口)
- [5. 核心数据结构](#5-核心数据结构)
- [6. 软件流程说明](#6-软件流程说明)
- [7. 外部调用分析](#7-外部调用分析)
- [8. 产品形态适配机制](#8-产品形态适配机制)
- [9. 时序图](#9-时序图)

---

## 1. 功能说明

`topo_addr_info` 是 HCCL 在 Ascend 950 平台的**拓扑地址信息生成模块**，以独立 C 共享库（`libtopoaddrinfo.so`）形式构建，仅在 Host 侧运行。

### 核心职责

根据 NPU 的物理 ID（`phyId`）和产品形态（由 `mainboard_id` 标识），**自动发现并生成该 NPU 在每层网络中的通信地址信息**（即 `rootinfo` / `rankinfo`），以 JSON 字符串格式输出，供集合通信库感知每层组网的地址。

### 解决的问题

Ascend 950 代际使用 Unified Bus（UB）总线组网，在不同产品形态（单卡、服务器、POD 集群）中采用不同的拓扑组网方式（MESH / CLOS），且网络地址类型多样（EID / IP）。本模块屏蔽硬件差异，为上层提供统一的地址发现接口，使 HCCL 无需关心底层硬件拓扑细节。

---

## 2. 组网背景

### 2.1 组网类型

| 组网类型 | 说明 |
|---------|------|
| **MESH** | 每个 NPU 之间均有直连物理链路，每对链路有独立通信地址。如 8 NPU 单板有 8×7/2=28 条物理路径，即 28 对地址 |
| **CLOS** | 任意两个 NPU 之间通过交换芯片转发，一个 NPU 只需一个地址（多平面组网时每平面一个地址） |

### 2.2 网络层级

| 层级 | 说明 | 地址类型 |
|------|------|---------|
| **0** | 通信质量最高，时延最低。MESH 组网，同 NPU 单板内 fullmesh 或 POD 框级网络 | EID（每个端口一对地址） |
| **1** | 通信质量次高。CLOS 组网，超节点范围（scale-up） | EID（按平面数量） |
| **2** | 通信质量最低。CLOS 组网，整个集群范围（scale-out，ROCE/UBOE） | IP 地址 |

---

## 3. 软件模块说明

```
topo_addr_info/
├── CMakeLists.txt                  # 构建配置，产出 libtopoaddrinfo.so
├── README.md                       # 模块说明文档
├── include/
│   └── topo_addr_info.h            # 对外 C 接口（3个函数）
└── src/
    ├── topo_addr_info.c            # 入口分派层（mainboard_id 路由）
    ├── rank_info_types.h / .c      # RootInfo/Rank/NetLayer/Addr 数据结构与 JSON 序列化
    ├── hal.h / hal.c               # 硬件抽象层（dlopen libdcmi.so）
    ├── topo.h / topo.c             # 拓扑文件路径解析
    ├── eid_util.h / eid_util.c     # EID 解析工具（128bit EID 字段提取）
    ├── host_rdma.h / host_rdma.c   # Host RDMA IP 获取（封装 pcie_nic）
    ├── pcie_nic.h / pcie_nic.c     # PCIe NIC/RoCE IP 获取（PCIe 设备-网卡匹配）
    ├── product_card.h / .c         # 单卡产品形态（NoMesh/2PMesh/4PMesh）
    ├── product_server.h / .c       # 服务器产品形态（8PMesh/Type1/UBOE/UBX）
    └── product_pod.h / .c          # POD 集群产品形态（CLOS 多平面组网）
```

### 3.1 模块分层

| 层次 | 文件 | 职责 |
|------|------|------|
| **对外接口层** | `topo_addr_info.h` | 定义 3 个 C API：`TopoAddrInfoGetSize` / `TopoAddrInfoGetTopoFilePath` / `TopoAddrInfoGet` |
| **入口分派层** | `topo_addr_info.c` | 根据 `mainboard_id` 查表分派到对应产品形态的实现函数；优先支持 `/etc/hccl_rootinfo.json` 透传 |
| **数据模型层** | `rank_info_types.h/.c` | 定义 `RootInfo → Rank → NetLayer → Addr` 四级数据结构，提供 JSON 序列化 |
| **硬件抽象层** | `hal.h/.c` | 通过 `dlopen("libdcmi.so")` 动态加载 DCMI 接口，获取 EID 列表、mainboard_id、PCIe 信息、超节点信息 |
| **拓扑路径层** | `topo.h/.c` | 解析拓扑文件路径（从 JSON 文件提取或按 mainboard_id 查表） |
| **EID 解析层** | `eid_util.h/.c` | 从 128bit EID 中提取 UBEntityID、物理端口 ID、Die ID，判断 UBOE/UBG/PortGroup |
| **地址获取层** | `host_rdma.h/.c`、`pcie_nic.h/.c` | 获取 Host RDMA IP / RoCE IP（PCIe 设备与网卡匹配） |
| **产品形态层** | `product_card.*`、`product_server.*`、`product_pod.*` | 按产品形态组装各层网络地址 |

---

## 4. 对外接口

定义于 `include/topo_addr_info.h`，共 3 个 C 函数：

### 4.1 TopoAddrInfoGetSize

```c
int TopoAddrInfoGetSize(int phyId, size_t* size);
```

| 项 | 内容 |
|---|---|
| **输入** | `phyId`：NPU 物理 ID |
| **输出** | `size`：rankinfo 的预估大小（非精确值，保证够用） |
| **功能** | 获取 rankinfo 缓冲区大小，用于调用方预分配内存 |
| **逻辑** | ① 优先 `stat("/etc/hccl_rootinfo.json")` 返回文件大小；② 否则按 `mainboard_id` 查 `g_get_size_func_table` 调用对应产品的 `GetLen` 函数；③ 兜底返回 4096 |
| **代码位置** | `topo_addr_info.c:70` |

### 4.2 TopoAddrInfoGetTopoFilePath

```c
int TopoAddrInfoGetTopoFilePath(int phyId, char* filePath, size_t bufSize);
```

| 项 | 内容 |
|---|---|
| **输入** | `phyId`：NPU 物理 ID |
| **输出** | `filePath`：拓扑文件路径 |
| **功能** | 获取物理拓扑文件（`topo.json`）的路径 |
| **逻辑** | ① 优先从 `/etc/hccl_rootinfo.json` 中解析 `topo_file_path` 字段（正则匹配）；② 否则按 `mainboard_id` 调用 `TopoGetFilePath` 查表返回固定路径（如 `atlas_850_1.json`） |
| **代码位置** | `topo_addr_info.c:106` |

### 4.3 TopoAddrInfoGet

```c
int TopoAddrInfoGet(int phyId, char* rankInfo, size_t *bufSize);
```

| 项 | 内容 |
|---|---|
| **输入** | `phyId`：NPU 物理 ID；`bufSize`：缓冲区大小（入参） |
| **输出** | `rankInfo`：rankinfo JSON 字符串；`bufSize`：实际大小（出参） |
| **功能** | **核心接口**。获取指定 NPU 的完整拓扑地址信息（JSON 格式） |
| **逻辑** | ① 优先直接读取 `/etc/hccl_rootinfo.json` 文件内容透传；② 否则按 `mainboard_id` 查 `g_get_rootinfo_func_table` 调用对应产品形态的生成函数 |
| **代码位置** | `topo_addr_info.c:145` |

---

## 5. 核心数据结构

定义于 `rank_info_types.h`，采用**四级嵌套结构**描述一个 NPU 的拓扑地址信息：

```
RootInfo（根信息）
├── version: "2.0"
├── topo_file_path: 拓扑文件路径
├── rank_count: rank 数量
└── ranks[]: Rank 列表
    └── Rank（单个 rank）
        ├── device_id: NPU 物理 ID
        ├── local_id: 本地 rank ID
        └── level_list[]: 网络层列表
            └── NetLayer（网络层）
                ├── net_layer: 层级编号 (0/1/2)
                ├── net_instance_id: 网络实例 ID
                ├── net_type: 网络类型 ("TOPO_FILE_DESC" / "CLOS")
                └── rank_addr_list[]: 地址列表
                    └── Addr（地址）
                        ├── addr_type: "EID" / "IPV4"
                        ├── addr: 地址值（EID 十六进制串 / IP 字符串）
                        ├── port_count: 端口数
                        ├── ports[]: 端口列表（格式 "dieId/portId"）
                        └── plane_id: 平面 ID
```

### 5.1 JSON 输出示例

```json
{
  "version": "2.0",
  "topo_file_path": "/usr/local/Ascend/driver/topo/950/atlas_850_1.json",
  "rank_count": 1,
  "rank_list": [
    {
      "device_id": 0,
      "local_id": 0,
      "level_list": [
        {
          "net_layer": 0,
          "net_instance_id": "sp_0_srv_0",
          "net_type": "TOPO_FILE_DESC",
          "rank_addr_list": [
            {"addr_type": "EID", "addr": "0123...", "plane_id": "plane_1", "ports": ["1/4","1/5"]}
          ]
        },
        {
          "net_layer": 1,
          "net_instance_id": "sp_0",
          "net_type": "CLOS",
          "rank_addr_list": [
            {"addr_type": "EID", "addr": "0456...", "plane_id": "plane_clos_0", "ports": ["0/4","0/5"]}
          ]
        }
      ]
    }
  ]
}
```

### 5.2 序列化

`rank_info_types.c` 中每个层级都有对应的 `ToString` 函数，手动拼装 JSON 字符串（不依赖第三方 JSON 库）：
- `AddrToString` → `NetLayerToString` → `RankToString` → `RootInfoToString`

---

## 6. 软件流程说明

### 6.1 整体流程

所有 3 个对外接口都遵循相同的**优先级递减策略**：

```
入口函数
  │
  ├─ 优先级 1：/etc/hccl_rootinfo.json 透传
  │   （用户预置的完整 rootinfo 文件，直接读取/解析）
  │
  └─ 优先级 2：按 mainboard_id 自动生成
      │
      ├─ hal_get_mainboard_id(phyId) → 获取主板 ID
      │
      ├─ 查 g_get_size_func_table / g_get_rootinfo_func_table
      │   ├─ CARD_NOMESH / CARD_2PMESH / CARD_4PMESH → product_card.c
      │   ├─ SERVER_8PMESH / SERVER_TYPE1 / SERVER_UBOE / SERVER_UBX → product_server.c
      │   └─ POD / POD_2D → product_pod.c
      │
      └─ 调用对应产品形态的生成函数
```

### 6.2 自动生成 rootinfo 的通用流程

三种产品形态（card / server / pod）的生成函数都遵循相同的步骤：

```
1. RootInfoInit(&rootinfo)          — 初始化根信息（version="2.0"）
2. TopoGetFilePath(mainboardId, ...) — 获取拓扑文件路径
3. HalGetUBEntityList(phyId, &ueList) — 从 DCMI 获取该 NPU 的所有 UBEntity 及 EID 列表
4. hal_get_spod_info(phyId, &spod_info) — 获取超节点信息（仅 server/pod）
5. 按产品规则逐层处理：
   ├─ ProcessLayerMesh / ProcessLayerMesh2P  — 处理 layer-0 MESH 地址
   ├─ LayerAddClos / ProcessLayerClos        — 处理 layer-1 CLOS 地址
   └─ LayerAddUBOE / ProcessRoceLayer        — 处理 layer-2 UBOE/ROCE 地址
6. RankAddNetLayer(&rank, &layer)    — 将各层加入 Rank
7. RootInfoAddRank(&rootinfo, &rank) — 将 Rank 加入 RootInfo
8. RootInfoToString(&rootinfo)       — 序列化为 JSON 字符串
9. strcpy_s(buf, ..., json)          — 拷贝到输出缓冲区
```

### 6.3 地址获取细节

**Layer-0（MESH）地址获取**：
1. 从 `UEList` 中筛选 MESH 类型的 UBEntity（按 dieId / feId 过滤）
2. 遍历该 UBEntity 下的所有 EID
3. 对每个 EID：用 `UrmaEidGetPortId` 提取物理端口 ID，`UrmaEidGetDieId` 提取 Die ID
4. 调用 `AddrSetEID` 将 128bit EID 转为十六进制字符串
5. 端口格式为 `"dieId/portId"`，平面 ID 为 `"plane_dieId"`

**Layer-1（CLOS）地址获取**：
1. 找到 UBEntity 中的 PortGroup EID（`UrmaEidIsPortGroup` 判断，portId==0x3F）
2. PortGroup EID 作为地址（代表聚合端口）
3. 遍历该 UBEntity 下所有非 PortGroup 的 EID，提取端口 ID 列表
4. 平面 ID 为 `"plane_clos_dieId"`

**Layer-2（UBOE/ROCE）地址获取**：
- UBOE：从 EID 中解析 CNA IP（`UrmaEid2CNA`，取 EID 的第 6/12/13/14 字节拼成 IPv4）
- ROCE：通过 `GetNpuHostRdmaIp` → `GetNpuRoceIp` 获取（PCIe 设备-网卡匹配算法）

---

## 7. 外部调用分析

### 7.1 CommunicatorImpl（拓扑文件路径获取）

| 调用位置 | 接口 | 用途 |
|---------|------|------|
| `communicator_impl.cc:1338` | `TopoAddrInfoGetTopoFilePath` | `CommunicatorImpl::GetTopoFilePath` 中调用，当 `/etc/hccl_rootinfo.json` 文件不存在时，回退到从硬件获取拓扑文件路径 |

```cpp
// communicator_impl.cc:1335-1338
int result = TopoAddrInfoGetTopoFilePath(devPhyId, buffer.data(), buffer.size());
```

### 7.2 RankInfoDetectClient（rankinfo 收集）

| 调用位置 | 接口 | 用途 |
|---------|------|------|
| `rank_info_detect_client.cc:206` | `TopoAddrInfoGetSize` | 获取 rankinfo 大小，预分配缓冲区 |
| `rank_info_detect_client.cc:211` | `TopoAddrInfoGet` | 获取本 NPU 的 rankinfo JSON，上报给服务端汇总 |

```cpp
// rank_info_detect_client.cc:206-211
s32 result = TopoAddrInfoGetSize(devPhyId_, &bufSize);
// ... 分配 buffer ...
result = TopoAddrInfoGet(devPhyId_, buffer.data(), &bufSize);
```

### 7.3 调用上下文

```
HCCL 初始化流程
  │
  ├─ CommunicatorImpl::InitRankGraph
  │   └─ GetTopoFilePath()
  │       └─ TopoAddrInfoGetTopoFilePath()  ← 获取 topo.json 路径
  │
  └─ RankInfoDetectClient
      ├─ TopoAddrInfoGetSize()              ← 获取缓冲区大小
      └─ TopoAddrInfoGet()                  ← 获取 rankinfo JSON
          └─ 上报给 RankInfoDetectService 汇总
              → 生成 RankTableInfo
              → 传给 RankGraphBuilder 构建 RankGraph
```

---

## 8. 产品形态适配机制

### 8.1 mainboard_id 路由表

`topo_addr_info.c` 中定义了两张函数指针分派表：

| mainboard_id | 产品形态 | GetSize 函数 | GetRootinfo 函数 |
|---|---|---|---|
| `0x68` CARD_NOMESH | 单卡无 MESH | `GetCardRankInfoLen` | `GetCardRankInfo` |
| `0x6a` CARD_2PMESH | 2 卡 MESH | `GetCardRankInfoLen` | `GetCardRankInfo` |
| `0x6c` CARD_4PMESH | 4 卡 MESH | `GetCardRankInfoLen` | `GetCardRankInfo` |
| `0x23` SERVER_TYPE1 | Type1 服务器 | `ServerGetRootinfoLen` | `ServerGetRootinfo` |
| `0x25` SERVER_8PMESH | 8P MESH 服务器 | `ServerGetRootinfoLen` | `ServerGetRootinfo` |
| `0x27` SERVER_8PMESH_UBOE | 8P MESH + UBOE | `ServerGetRootinfoLen` | `ServerGetRootinfo` |
| `0x29` SERVER_8PMESH_NOSP | 8P MESH 无超节点 | `ServerGetRootinfoLen` | `ServerGetRootinfo` |
| `0x2B` SERVER_8PMESH_NOSP_UBOE | 8P MESH 无超节点 + UBOE | `ServerGetRootinfoLen` | `ServerGetRootinfo` |
| `0x44` SERVER_UBX | UBX 服务器 | `ServerGetRootinfoLen` | `ServerGetRootinfo` |
| `0x07` POD | POD 集群 | `PodGetRootinfoLen` | `PodGetRootinfo` |
| `0x03` POD_2D | POD 2D 集群 | `PodGetRootinfoLen` | `PodGetRootinfo` |

### 8.2 产品形态网络层规划

#### product_card.c（单卡）

| 主板类型 | 网络层 | 说明 |
|---------|--------|------|
| 4PMESH | layer-0 (MESH) | 4 NPU 全互联，使用 portId≤9 的 EID |
| 2PMESH | layer-0 (MESH) | 2 NPU 互联，使用 PortGroup EID，固定端口 4/5/6/8 |
| NOMESH | 无 layer-0 | 无 UB 互联 |
| 所有 | layer-3 (CLOS/ROCE) | Host RDMA IP 地址 |

#### product_server.c（服务器）

采用**数据驱动的规则表**（`g_netInfoList`），每个产品形态定义其网络层规划：

| 主板类型 | 层数 | 层级规划 |
|---------|------|---------|
| UBX | 1 | layer-0: MESH(feId=3) + CLOS(feId=2) |
| 8PMESH | 2 | layer-0: MESH(框级) + layer-1: CLOS(超节点 scale-up) |
| 8PMESH_UBOE | 3 | layer-0: MESH + layer-1: CLOS + layer-2: UBOE(scale-out) |
| 8PMESH_NOSP | 1 | layer-0: MESH(无超平面) |
| 8PMESH_NOSP_UBOE | 2 | layer-0: MESH + layer-2: UBOE |
| TYPE1 | 2 | layer-0: MESH + layer-1: CLOS(双 die 双平面) |

网络实例 ID 生成函数按层级不同：
- `GetNetInstanceIdForOS`：MAC 地址（OS 级）
- `GetNetInstanceIdForPod`：`sp_{superPodId}_srv_{serverIndex}`（框级）
- `GetNetInstanceIdForSuperPod`：`sp_{superPodId}`（超节点级）
- `GetNetInstanceIdForCluster`：`cluster`（集群级）

#### product_pod.c（POD 集群）

| 层级 | 说明 |
|------|------|
| layer-0 (MESH) | 框级 8P MESH，网络实例 ID = `sp{id}_srv{idx}` |
| layer-1 (CLOS) | 超节点级 CLOS 多平面，网络实例 ID = `superpod_{id}` |

CLOS 层采用**双平面端口规则**（`g_ubrules`）：
- NPU 0-3：die-1 出 6 口连平面 0，die-0 出 2 口连平面 1
- NPU 4-7：die-0 出 6 口连平面 0，die-1 出 2 口连平面 1
- 6 口平面（primary）排在地址列表 index 0，2 口平面排在 index 1

local_id 计算：`localId = (npu_id % 8) + (server_index % 8) * 8`，构成 0-63 的框内编号。

---

## 9. 时序图

### 9.1 TopoAddrInfoGet 整体流程时序图

![TopoAddrInfoGet 整体流程时序图](diagrams/topo_addr_info/tai_01_TopoAddrInfoGet_整体流程时序图.png)

### 9.2 topo_addr_info 模块分层架构图

![topo_addr_info 模块分层架构图](diagrams/topo_addr_info/tai_02_topo_addr_info_模块分层架构图.png)

### 9.3 产品形态地址生成流程图

![产品形态地址生成流程图](diagrams/topo_addr_info/tai_03_产品形态地址生成流程图.png)
