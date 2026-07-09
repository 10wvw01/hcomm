# Server/Pod拓扑描述文件生成工具
本工具旨在通过server/pod粒度的拓扑配置文件，生成昇腾芯片集群组网拓扑描述文件。

## 0. Server/Pod拓扑描述文件说明
Server/Pod拓扑是昇腾集群组网的最基础的子拓扑网络，每个server/pod包含一个或多个Ascend芯片。
每个超节点包含多个server/pod的子组网结构。
每个集群包含一个或多个超节点的子组网结构。

Server/Pod拓扑描述文件的结构如下：

- **topo.json文件**: 包含每一个Server/Pod的拓扑连接信息
- **hccl_rootinfo.json文件**: 为topo.json文件中使用到的port和portGroup绑定EID，以及设置其他信息；

如network_output所示，描述了一个包含2个超节点，8个server，共64个Ascend950芯片的集群组网。
```
network_output
├── superpod0                 超节点0
│    ├── server0                 server0
│    │    ├── ascend950_2_6_rootinfo.json          hccl_rootinfo.json文件
│    │    ├── ascend950_2_6_topo.json              topo.json文件
│    ├── server1                 server1
│    │    ├── ascend950_2_6_rootinfo.json          hccl_rootinfo.json文件
│    │    ├── ascend950_2_6_topo.json              topo.json文件
│    ├── ...
├── superpod1                 超节点1
│    ├── server0                 server0
│    │    ├── ascend950_2_6_rootinfo.json          hccl_rootinfo.json文件
│    │    ├── ascend950_2_6_topo.json              topo.json文件
│    ├── server1                 server1
│    │    ├── ascend950_2_6_rootinfo.json          hccl_rootinfo.json文件
│    │    ├── ascend950_2_6_topo.json              topo.json文件
│    ├── ...
└──  ├── switch_description.json          出框后交换机网络描述文件
```
**注意点**
 - 一个集群网络中，所有device的deviceId必须全局唯一;
 - 一个portGroup对应一个EID;
 - 一个portGroup可能由device的一个或多个port组成;
 - 一个集群网络中，所有portGroup和host的EID必须全局唯一;
 - IP地址和EID一一对应;工具将IP地址按照superpod，server进行分段分配。
 - switch_description.json文件描述了出框后交换机的网络拓扑结构 ———— 暂时不支持

## 1. 输入文件————用户Server/Pod拓扑配置文件说明
为了简化用户配置，工具提供了一套配置文件，供用户描述一个Server/Pod内的拓扑信息。
- **device_links.yaml**: 描述的是一个Server/Pod内Peer2Peer和Peer2Net的连接信息。

device_links.yaml文件用于描述一个Server/Pod内的Peer2Peer和Peer2Net的连接信息。文件包含两个主要部分：
1. device pin map: 描述device在Server/Pod内连接时的端口分配表信息
2. links: 描述device在Server/Pod内的连接关系信息

### 1.1 device端口分配表信息
文件主要功能包含：
 - 描述Peer2Peer连接（即device与device直连）对应的PortGroup;
 - 描述Peer2Net连接（即device与网卡，或device与switch连接）对应的PortGroup;
 - PortGroup表示将一个device的多个port组合起来，形成一个逻辑端口。每个PortGroup对应一个EID，用于在hccl_rootinfo.json文件中绑定IP地址。
 - 同一个device，在不同类型的Server/Pod的组网类型中，可能具有不同的端口分配策略。因此，一个device可能有多套device_pin_map.yaml文件。

【术语说明】
 - device直连端口：表示一个server/pod内，device与device直接连接的端口。对应topo.json文件中link_type=PEER2PEER。
 - device连交换机端口：表示一个server/pod内，device与交换机连接的端口。对应topo.json文件中link_type=PEER2NET。

如如下所示，为一个Ascend950芯片的a类型拓扑的设备端口分配表。
```
type: "pin_map"
name: "ascend950_topo_a_pin_map"
description: "Ascend950芯片a类型拓扑的设备端口分配表"

device_group:
  - {group_id: 1, device_list: [0, 1, 2, 3, 4, 5, 6, 7]}

device_ports_allocate_map:
 # port分配表: 0: 不使用, 1: device直连, 2: device连交换机, 3: d2h端口
 #                 portId:  0  1  2  3  4  5  6  7  8
    - group_id: 1
    - {die_id: 0, pin_map: [1, 2, 2, 1, 1, 1, 1, 1, 1]} # die0
    - {die_id: 1, pin_map: [2, 2, 2, 2, 0, 2, 2, 0, 0]} # die1

  # port_list: topo.json文件中各netlayer的port列表
  port_list:
    - group_id: 1
    - {layer: 0, ports: ["0/1", "0/2", "1/0", "1/1", "1/2", "1/3", "1/5", "1/6"]}
    - {layer: 1, ports: ["0/1", "0/2", "1/0", "1/1", "1/2", "1/3", "1/5", "1/6"]}
    - {layer: 2, ports: ["0/1", "0/2", "1/1", "1/2"]}
    - {layer: 3, ports: ["d2h"]}

  # port_group: rootinfo.json文件中的portGroup，相同portGroup的port对于IP地址相同
  port_group:
    - group_id: 1
    - {layer: 1, ports: ["0/1", "0/2"]}
    - {layer: 1, ports: ["1/0", "1/1", "1/2", "1/3", "1/5", "1/6"]}
```

**字段说明**
 - device_group: 描述了一个server/pod内的所有device的分组信息。一个server/pod内，可能有多个device分组。每个device分组，可能有多个device。这里的分组指的是后续端口分配表，port_list和port_group字段，可能适用于不同的device分组（通过group_id字段指定）。可选字段。若不配置，则代表所有device属于一个分组。
 - device_ports_allocate_map：描述了一个device的所有die的端口号分配信息。一个server/pod中所有device的端口分配策略相同。如上述示例中，表示对于一个device而言，die0中端口0,3,4,5,6,7,8为device直连端口，die0的端口1,2为device连交换机端口。die1中端口0,1,2,3,5,6为device连交换机端口，die1中没有device直连端口。
 - group_id: 一个device分组的唯一标识符。代表端口分配表/port_list/port_group字段适用该组的device。即对于一个server/pod内的device而言，可能不同的device使用不同的端口分配策略，port_list和port_group分配策略。
 - device_list: 这是一个特殊的字段，表示对应的port分配表适用于哪些device。默认不配该字段，则表示该port分配表适用于所有device。对于有些复杂的server/pod内拓扑，可能存在多个port分配表，不同的device采用不同的port分配表。该字段是为了这种复杂场景的扩展。
 
 - port_list: topo.json文件中各netlayer的port列表。生成topo.json文件时使用。
 - port_group：rootinfo.json文件中的portGroup，相同portGroup的port对于IP地址相同。生成rootinfo.json文件时使用。

**特别注意**
 - 一般的server/pod内拓扑，不需要特别指定port_list字段。这是因为，一般的拓扑中，port_group和port_list字段是等价的。但是对于特殊的复杂拓扑（比如a5 1dpod64），port_list和port_group字段是不同的，需要额外指出。
 - 关于全局IP地址的分配规则，工具要参考port_group字段，但是不需要参考port_list字段。
 - 端口分配表：一般的拓扑，一个server/pod内的所有device的端口分配策略相同。但对于个别特殊的拓扑，可能存在多个port分配表，不同的device采用不同的port分配表。工具在生成topo.json文件时，需要注意按照device对应自己的port分配表，获取对应port进行连线。

 **工具校验**
 - port_num_per_die字段：校验die_list字段中每个die的peer2peer、peer2net、h2d字段的端口号数量是否与port_num_per_die字段一致。
 - peer2net字段：peer2net字段仅列出该die用于出框或连交换机的端口号。port_group字段中，描述所有peer2net端口的portGroup信息。反向可以校验，如果port_group字段中出现了peer2net字段中没有的端口号，要报错。
 - port_group字段：
    - 一个portgroup中可能包含多个die的端口号。
    - 一个portgroup中，不可能同时包含peer2peer和peer2net端口号。若出现，要报错。

### 1.2 device连接关系信息
描述文件提供了三种不同方式用于描述device之间的连接关系。
 - 描述法：工具定义一些约定俗成的拓扑连接模式，如全互联、行间稀疏连接等。用户只需要选择一个模式，工具会根据该模式自动生成连接关系。
 - 枚举法：对于部分无法直接描述的拓扑，用户可以采用枚举法手动描述连接关系。
 - 矩阵法：对于device数量小于16的server/pod，用户可以采用矩阵法描述连接关系。

如下所示为一个Ascend950芯片的a类型拓扑的设备连接关系。
```
links:
  # ── 描述法：每行8个device组成全互联 ──
  - link_mode: "fullmesh"
    connections:
      - {die_id: 0, devices: [0, 1, 2, 3, 4, 5, 6, 7]}
      - {die_id: 0, devices: [8, 9, 10, 11, 12, 13, 14, 15]}
      - {die_id: 0, devices: [16, 17, 18, 19, 20, 21, 22, 23]}
      - {die_id: 0, devices: [24, 25, 26, 27, 28, 29, 30, 31]}
      - {die_id: 0, devices: [32, 33, 34, 35, 36, 37, 38, 39]}
      - {die_id: 0, devices: [40, 41, 42, 43, 44, 45, 46, 47]}
      - {die_id: 0, devices: [48, 49, 50, 51, 52, 53, 54, 55]}
      - {die_id: 0, devices_range: [56, 63]}

  # ── 枚举法：行间稀疏连接 ──
  - link_mode: "enum"
    device_to_device_links:
      - {src_die_id: 0, src_local_id: [0], dst_die_id: 1, dst_local_id: [9]}
      - {src_die_id: 0, src_local_id: [0], dst_die_id: 1, dst_local_id: [16]}
      - {src_die_id: 0, src_local_id_range: [0, 7], dst_die_id: 0, dst_local_id_range: [8, 15]}
    device_to_switch_links:
      - {die_id: 0, devices: [0, 2, 4, 6]}
  
  # ── 矩阵法： ──
  - link_mode: "matrix"  
    device_to_device_links: # 1DMESH
      - die_id: 0
    # local_id: 0  1  2  3  4  5  6  7
      -        [0, 1, 1, 1, 1, 1, 1, 1] # 0
      -        [1, 0, 1, 1, 1, 1, 1, 1] # 1
      -        [1, 1, 0, 1, 1, 1, 1, 1] # 2
      -        [1, 1, 1, 0, 1, 1, 1, 1] # 3
      -        [1, 1, 1, 1, 0, 1, 1, 1] # 4
      -        [1, 1, 1, 1, 1, 0, 1, 1] # 5 
      -        [1, 1, 1, 1, 1, 1, 0, 1] # 6
      -        [1, 1, 1, 1, 1, 1, 1, 0] # 7
    device_to_switch_links: # CLOS
      - {die_id: 0, net_layer: 0, devices: [0, 2, 4, 6]}
```

**字段说明**
- link_mode字段：描述了一个device之间的连接关系类型。如果为"enum"，则表示枚举法列出所有device之间的连接关系。如果是其他值，则是特殊的拓扑类型，目前仅支持"fullmesh"。后续有其他特殊拓扑类型，可以根据需要添加。如果为"matrix"，则表示矩阵法描述连接关系。
- devices字段：表示device local id列表。如描述法中，[0, 2, 4, 6]表示local id为0,2,4,6的device全互联。
- devices_range字段：表示device的local id范围。如描述法中，[56, 63]表示从56到63的device全互连。
- die_id字段：描述法连接时，表示device互联时，使用哪个die上的端口进行连接。
- src_die_id字段：枚举法连接时，源device使用src_die_id上的端口进行连接。
- dst_die_id字段：枚举法连接时，目标device使用dst_die_id上的端口进行连接。
- device_to_device_links字段：表示device直连的连接关系；
- src_local_id_range字段：源device的local id范围。
- dst_local_id_range字段：目标device的local id范围。
- device_to_switch_links字段：表示device连交换机的连接关系；

## 2. 输出文件说明

### 2.1 topo.json文件

### 2.2 rootinfo.json文件
工具收集汇总一个server/pod内的所有device的拓扑信息，将IP地址按照superpod，server进行分段分配。
由于只生成一个server/pod的所有连接关系，因此，superpod段的值设置为192，server段的值设置为1（排除192.0.0.0~192.0.0.24段）。

```
| IPV4地址（AA:BB:CC:DD）分配规则 |
| ------------------| ------------------ | ----------------------- |
|         AA        |         BB         |         CC : DD         |
| ----------------- | ------------------ | ----------------------- |
| `superpod段`      |  `server段`         | `device段`              |
```
根据真实场景需求，大部分IP地址的分配在server内device之间的链路EndPoint。具体规格如下：
 - superpod段：从192开始分配，如192.xx.xx.xx, 193.xx.xx.xx等。
 - server段：从1开始分配，如同一个超节点内两个server的IP地址段分别为:192.1.0.0 ~ 192.1.255.255 和 192.2.0.0 ~ 192.2.255.255;
 - host IP: 每个server对应一个host IP，server段内固定IP地址设为host IP，如192.1.0.0, 192.2.0.0等;
 - device段：server/pod内所有device互连，需要为device的port分配IP地址，如192.2.0.1 ~ 192.2.255.255;
