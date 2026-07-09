# Ascend Ranktable文件生成工具
本工具旨根据给定的Ascend集群拓扑配置文件，生成Ascend Ranktable文件。。

## 0. Ascend Ranktable文件说明
按照当前HCCL业务现状，Ranktable文件可能存在两种形态：
 - 基于集群的完整Ranktable文件：它描述了整个集群的拓扑连接信息，包括所有server/pod的连接信息。
 - 基于算子的Ranktable文件：它描述了当前算子执行所需要的通信域涉及的所有device的连接信息。

前者是当前HCCL业务基于HCCL-VM工具进行算子验证时，必须提供的Ranktable文件。后者在作用上与昇腾集群的rootinfo.json文件作用相同。rootinfo文件是描述了一个server/pod内的拓扑连接信息。ranktable文件则是描述了整个集群的拓扑连接信息。在拓扑探测特性中，通过mpi收集所有server/pod的rootinfo.json文件，即可得到整个集群的拓扑连接信息。

这两种形态的ranktable文件的差别，仅在于创建文件时，是否指定算子通信域信息。因此，对于Ranktable文件生成工具，需要通过参数-topo_meta 112.yaml来指定算子通信域信息。



## 1. 输入配置文件 ———— 昇腾集群拓扑组网
工具读取Ascend集群拓扑组网目录下所有server的topo.json和rootinfo.json文件。根据topoMeta信息，生成Ranktable文件。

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

## 2. 输出文件说明

### 2.1 ranktable.json文件
 工具根据集群配置文件，生成ranktable.json文件。
 ranktable.json文件是一个全局的文件，为方便用户使用，工具提供了两种形态的ranktable.json文件：
 - 基于集群的完整Ranktable文件：它描述了整个集群的拓扑连接信息，包括所有server/pod的连接信息。
 - 基于算子的Ranktable文件：它描述了当前算子执行所需要的通信域涉及的所有device的连接信息。

本工具通过参数-topo_meta 112来指定算子通信域信息。若未指定，则默认生成基于集群的完整Ranktable文件。

#### 2.1.1 算子Ranktable文件
算子ranktable文件是一个基于算子通信域的ranktable文件。它描述了当前算子执行所需要的通信域涉及的所有device的连接信息。
如下所示为一个算子的通信域配置说明112.yaml文件：

```
# 设备信息
soc_version: "Ascend950"
# 1. 全局统计信息 podNum, serNum, rankNum 都小于 1024
meta:
  podNum: 1       
  serNum: 1     
  rankNum: 2

# 2. 详细拓扑结构 
topology:
  - podId: 0
    servers:
      - serId: 0
        ranks: [0, 1]
```
**字段说明**
 - soc_version: 昇腾芯片的型号，格式为Ascend950。
 - meta: 全局统计信息，包含podNum, serNum, rankNum。
 - topology: 详细拓扑结构，包含podId, servers, ranks。
 - podId: 超节点superpod id。
 - servers: pod内的server列表，每个server包含server的id和server的rank列表。
 - serId: server的id，格式为0，表示第0个server。
 - ranks: server内的local id列表，格式为[0, 1]，表示server内的local_id0和local_id1。local id是device在server内的物理id。

假设对应昇腾集群拓扑组网路径为asset/cluster_model/network/cluster/ascend950_cluster_4_server_normal，以上述112.yaml作为-topo_meta参数，生成的ranktable.json文件如下：

```
{
    "rank_count": 2,
    "rank_list": [
        {
            "device_id": 0,
            "level_list": [
                {
                    "net_addr": "",
                    "net_instance_id": "superPod0_rack0",
                    "net_layer": 0,
                    "net_type": "TOPO_FILE_DESC",
                    "rank_addr_list": [
                        {
                            "addr": "000000000000000000000000c0010001",
                            "addr_type": "EID",
                            "plane_id": "planeA",
                            "ports": [
                                "1/0"
                            ]
                        }
                    ]
                },
                {
                    "net_addr": "",
                    "net_instance_id": "az0",
                    "net_layer": 1,
                    "net_type": "CLOS",
                    "rank_addr_list": [
                        {
                            "addr": "000000000000000000000000c0010008",
                            "addr_type": "EID",
                            "plane_id": "plane0",
                            "ports": [
                                "0/0",
                                "0/1",
                                "0/2",
                                "0/3",
                                "0/4",
                                "0/5",
                                "0/6",
                                "0/7"
                            ]
                        }
                    ]
                }
            ],
            "local_id": 0,
            "rank_id": 0
        },
        {
            "device_id": 1,
            "level_list": [
                {
                    "net_addr": "",
                    "net_instance_id": "superPod0_rack0",
                    "net_layer": 0,
                    "net_type": "TOPO_FILE_DESC",
                    "rank_addr_list": [
                        {
                            "addr": "000000000000000000000000c001000a",
                            "addr_type": "EID",
                            "plane_id": "planeA",
                            "ports": [
                                "1/0"
                            ]
                        }
                    ]
                },
                {
                    "net_addr": "",
                    "net_instance_id": "az0",
                    "net_layer": 1,
                    "net_type": "CLOS",
                    "rank_addr_list": [
                        {
                            "addr": "000000000000000000000000c0010011",
                            "addr_type": "EID",
                            "plane_id": "plane0",
                            "ports": [
                                "0/0",
                                "0/1",
                                "0/2",
                                "0/3",
                                "0/4",
                                "0/5",
                                "0/6",
                                "0/7"
                            ]
                        }
                    ]
                }
            ],
            "local_id": 1,
            "rank_id": 1
        }
    ],
    "version": "2.0"
}

```

**字段说明**
 - ranktable文件格式：参考上述ranktable.json文件；
 - 112.yaml文件中，描述了2个device分别来自的superpod和server id。ranktable中的对应device的port及EID信息，也对应从其server的topo.json和rootinfo.json文件中获取。
 - rank_id: rank id是112.yaml文件中描述的算子通信域的全局id，根据112.yaml文件中涉及的device依次顺序分配。
 - local_id: local id是device在server内的物理id，根据112.yaml文件中涉及的device依次顺序分配。
 - 集群组网的topo.json和rootinfo.json文件中，可能包含netlayer0 ~ netlayer3的不同层级的链路信息。但在ranktable.json文件中，只包含netlayer0和netlayer1。netLayer2/3暂时可不解析。
 - net_instance_id: 当netLayer=0时，net_instance_id为superPod0_rack0, 其 中superPod0为superpod id，rack0为server id；当netLayer>=1时，net_instance_id为az0。

#### 2.1.1 集群全局ranktable.json文件
集群全局ranktable.json文件，包含了集群内所有server/pod内的所有device的rank id和local id信息。
- 文件格式：格式和字段根据[#算子ranktable文件](#211-算子ranktable文件)的格式一模一样。
- 范围区别：算子ranktable文件只包含了算子通信域内的device的rank id和local id信息。集群全局ranktable.json文件包含了集群内所有server/pod内的所有device的rank id和local id信息。
- 生成规则：同算子ranktable文件的生成规则。只是此时-topo_meta参数默认为整个集群的配置。