# 解析昇腾芯片集群组网拓扑描述文件工具
本工具旨在解析昇腾芯片集群组网拓扑描述文件。将topo.json和hccl_rootinfo.json文件解析后，将两者信息合并，并且按照给定的IR数据结构，生成IR数据。

## 0. 输入文件————Server/Pod拓扑描述文件说明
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

## 1. 输出结构 ———— IR数据结构说明
IR数据结构参考HCCL_TOPOLOGY_NETWORK.md文档中”### 4.5 拓扑组网IR层数据的格式设计“章节。