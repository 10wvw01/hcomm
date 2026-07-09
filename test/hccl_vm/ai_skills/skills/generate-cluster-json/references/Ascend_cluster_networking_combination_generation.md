# 昇腾集群组网组合生成工具脚本

## 0. 昇腾集群组网描述
昇腾集群组网描述文件描述了一个昇腾芯片集群的拓扑组网结构。其包含两层拓扑信息：
 - server/pod: 集群组网最基础的子拓扑网络，每个server/pod包含一个或多个Ascend芯片。
 - super_node: 集群组网的超节点，每个超节点包含多个server/pod的子组网结构。
 - cluster: 集群组网的集群，每个集群包含一个或多个超节点的子组网结构。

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

## 1. 功能描述
本工具旨在通过server/pod粒度的拓扑配置文件，生成昇腾芯片集群组网拓扑描述文件。

### 1.1 收集所有server/pod的拓扑信息
工具读取用户提供的集群网络拓扑配置文件，在topo_bank目录下，读取所有网络配置文件，汇总后，按照[昇腾集群组网描述](#0-昇腾集群组网描述)格式，生成该网络的所有描述文件。

### 1.2 统一分配deviceId和EID信息
工具收集汇总所有server/pod的拓扑信息，将IP地址按照superpod，server进行分段分配。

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

**注意**
 - 用户提供的rootinfo.json文件中可能包含IP地址，工具忽略这些IP地址，按照上述分配规则进行统一分配。

## 2. 输入文件说明

### 2.1 topo基础库
昇腾集群网络是通过一系列的server/pod粒度的子拓扑网络组合而成的。工具将所有server/pod的拓扑组网信息统一保存在topo_bank目录中。topo_bank目录结构如下所示：

```
topo_bank
├── ascend950_pod_2_add_6                 ascend950 POD形态 2+6组网
│    ├── ascend950_2_6_rootinfo.json          hccl_rootinfo.json文件
│    ├── ascend950_2_6_topo.json              topo.json文件
├── ascend950_server_0_add_8              ascend950 Server形态 0+8组网
│    ├── ascend950_0_8_rootinfo.json          hccl_rootinfo.json文件
│    ├── ascend950_0_8_topo.json              topo.json文件
├── ascend950_server_hf                   ascend950 Server形态 HF组网
│    ├── ascend950_hf_rootinfo.json          hccl_rootinfo.json文件
│    ├── ascend950_hf_topo.json              topo.json文件
├── ascend950_server_ubx                   ascend950 Server形态 UBX组网
│    ├── ascend950_ubx_rootinfo.json          hccl_rootinfo.json文件
│    ├── ascend950_ubx_topo.json              topo.json文件
└── 其他形态的server/pod组网

```

### 2.2 昇腾集群网络配置文件
昇腾集群网络配置文件描述了一个昇腾集群的拓扑组网结构。一个昇腾集群内包含多个超节点。
cluster_network目录下包含了所有昇腾芯片的集群网络拓扑配置文件。其目录结构如下：

```
cluster_topo_bank
└── ascend950_network_demo.yaml
```

【样例说明】
如下所示为一个昇腾集群的拓扑配置文件，其包含1个超节点，且该超节点包含32个server/pod，且均采用ascend950_server_topo_demo拓扑类型。
```
# 超节点总数量
super_node_num: 1
# sever/pod总数量
server_num: 32
server_list:
  # 0-29 server: 均采用ascend950_server_topo_demo拓扑类型
  - {id_range: [0, 29], host_type: "x86", server_topo: "ascend950_server_topo_demo.yaml"}
  - {id: 30, host_type: "x86", server_topo: "ascend950_server_topo_demo.yaml"}
  - {id: 31, host_type: "x86", server_topo: "ascend950_server_topo_demo.yaml"}
```

**字段说明**
 - super_node_num: 昇腾集群内的超节点总数量。
 - server_num: 昇腾集群内的server/pod总数量。
 - server_list: 昇腾集群内的server/pod列表，每个server/pod包含server/pod的id和server/pod的拓扑配置文件路径。
 - id: server/pod的id，格式为0，表示第0个server/pod。
 - id_range: server/pod的id范围，格式为[1, 3]，表示从1到3的server/pod。
 - server_topo: server/pod的拓扑配置文件路径，格式为"ascend950_server_topo_demo.yaml"。

### 2.4 switch_description.json文件
switch_description.json文件描述了出框后交换机的网络拓扑结构 ———— 暂时不支持。本工具忽略该文件的生成和使用。