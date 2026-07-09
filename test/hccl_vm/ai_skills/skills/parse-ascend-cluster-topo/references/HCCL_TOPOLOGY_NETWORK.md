# 自定义拓扑组网

## 1. 概述

本文档旨在统一分析HCCL各种芯片组网类型，分析设计统一的IR层描述拓扑组网。统一的IR层最终用于HCCL-VM工具组网配置、HCCL-VM前端自定义拓扑组网。

```mermaid
flowchart TD
    subgraph UI层
        A[前端UI] --> |配置输入| C[配置处理]
        B[命令行终端UI] --> |配置输入| C
    end
    
    C --> |生成| D[拓扑组网IR层]
    
    D --> |转换| E[HCCL-VM数据模型]
    E --> |存储| F[数据模型DB层]
    
    style A fill:#f9f,stroke:#333,stroke-width:2px,color:#000000
    style B fill:#bbf,stroke:#333,stroke-width:2px,color:#000000
    style C fill:#bfb,stroke:#333,stroke-width:2px,color:#000000
    style D fill:#ffb,stroke:#333,stroke-width:2px,color:#000000
    style E fill:#bff,stroke:#333,stroke-width:2px,color:#000000
    style F fill:#fbf,stroke:#333,stroke-width:2px,color:#000000
```

1. **UI层**
   - 包含前端UI和命令行终端UI两种形态
   - 通过简化的配置界面，接收用户输入的网络拓扑参数
   - 将用户配置转换为标准化的配置数据
2. **拓扑组网IR层**
   - 接收UI层传递的配置数据
   - 生成标准化的拓扑组网IR数据
   - 作为中间层，实现配置与数据模型之间的转换
3. **数据模型DB层**
   - 接收IR层生成的数据模型
   - 存储HCCL-VM数据模型
   - 为系统提供持久化的数据存储
4. **数据流向**
   - UI层 → 拓扑组网IR层 → HCCL-VM数据模型 → 数据模型DB层
   - 这种分层设计使得系统具有更好的可维护性和扩展性

## 2. 拓扑组网现状
HCCL-VM工具当前适配拓扑组网采用的是固定配置方式。存在诸多问题：
1. 固定配置的拓扑组网配置，无法满足用户自定义拓扑组网的需求。
2. 固定配置的拓扑组网配置，用户每次新增拓扑类型，都需要手动修改HCCL-VM工具的代码。对于繁多的芯片类型和拓扑类型，手动修改代码是一个耗时的工作。且版本不易维护。
3. 当前组网方式，一次只能运行一个算子的子拓扑网络，无法支持多算子的拓扑组网。用户需要手动配置每个算子的拓扑，才能实现多算子的拓扑组网。

## 3. 用户场景预期
我们预期HCCL-VM工具用户和使用场景分为以下几类：
 - **普通算法开发用户**： 基于工具提供已有组网即可满足需求；
 - **测试和部分算法开发用户**： 基于工具提供的基础拓扑子网，组合出自己的拓扑组网。
 - **新芯片或新拓扑设计适配用户**： 设计新的芯片或拓扑类型，需要自定义拓扑组网。

### 3.1 普通算法开发用户
大部分的内网算法开发用户，主要是基于昇腾硬件提供的已有拓扑组网，进行算法开发。这类用户对于拓扑组网没有特殊需求，只需要使用现成的组网即可。
针对此类用户，HCCL-VM工具提供了以下功能：
 - 在HCCL-VM的昇腾AI集群组网库中，提供了若干已有的拓扑组网配置模板，方便用户选择使用；
 - 工具需要对此类用户提供无感化的拓扑组网配置，方便用户使用；
 - 若用户需要自行提供拓扑组网配置，需要按照工具的拓扑组网规范进行配置。

此场景下的使用流程如下：
```
# 步骤1： 工具启动一个已有的昇腾AI集群组网
hccl-vm start ascend950_32_server
(hvm)$> # 步骤2： 在当前集群组网上，选择当前算子的通信域范围（如下所示112表示单superpod，单server，2个device）
(hvm)$>start 112
(hvm)$> # 步骤3： 运行算子
(hvm)$>source hccl_config.sh
(hvm)$>bash start.sh reduce_scatter > log.txt
(hvm)$> # 步骤4：清除算子相关动态内存
(hvm)$>clear
(hvm)$> # 步骤5： 切换算子
(hvm)$>start 114
(hvm)$>...
```

**步骤说明**
 - 步骤1： 工具启动一个已有的昇腾AI集群组网。工具内部自动解析集群组网配置文件（topo.json和rootinfo.json）,并获取集群组网的静态链路信息，保存到工具DB层。
 - 步骤2： 在当前集群组网上，选择当前算子的通信域范围（如下所示112表示单superpod，单server，2个device）。
   - 当前工具没有实现拓扑探测功能，会自动根据步骤1解析得到的静态链路信息，以及用户选择的112配置，自动生成本算子通信域所需的ranktable.json文件。
   - 工具同时解析与ranktable.json文件相关的动态信息，保存到DB层。
 - 步骤3： 运行算子。运行算子过程中，工具也会产生大量动态算子数据，工具自动会保存到DB层。
 - 步骤4：清除算子相关动态内存。当一个算子执行结束，工具提供了clear命令清除其相关的所有动态DB数据和内存数据。保证下一个算子的运行，不会受到上算子的影响。（此步骤，也可以在启动新算子前自动执行）
 - 步骤5： 切换算子。用户可以在当前集群组网上，切换到其他算子，继续运行其他算子的子拓扑网络。

### 3.2 测试和部分算法开发用户
HCCL-VM工具提供是基础昇腾集群组网，可能无法满足部分测试人员和算法开发用户的需求。一般包含如下场景：
 - 测试或部分算法开发人员需要测试超大规模的集群组网场景时；
 - 测试或部分算法开发人员需要测试混合组网场景时 ———— 不同server/pod采用不同的芯片或拓扑类型。
基于上述特殊场景需求，HCCL-VM工具提供了Server/Pod粒度的拓扑子网配置。用户只需要根据自己的需求，选择合适的Server/Pod拓扑子网，进行组合配置即可。

**约束说明**
 - 对于超大规模的集群组网场景，用户需要结合自身运行环境进行分析：过大的组网需要消耗更多的内存和计算资源。若用户运行环境资源有限，可能导致内存溢出或CPU资源不足，影响工具运行；
 - 对于混合组网场景，目前仅支持同一个Server/Pod内，必须采用相同的芯片类型；不同的Server/Pod，可以采用不同的芯片和拓扑类型。

此场景下的步骤说明如下：
```
# 步骤1：用户自定义超节点和集群组网配置文件
 # 修改或新增超节点配置文件（asset/topo_bank/superpod_topo_bank/super_node_950D.yaml）
 # 修改或新增集群组网配置文件（asset/topo_bank/cluster_topo_bank/ascend950_network_demo.yaml）

# 步骤2： 生成新的集群组网(手动执行脚本，或直接通过AI Skill生成)
bash generate_cluster_topo.sh -o ascend950_64_mix_topo
bash allocate_eid.sh

# 步骤3： 工具启动新生成的集群组网
hccl-vm start ascend950_64_mix_topo
(hvm)$> # 步骤4： 在当前集群组网上，选择当前算子的通信域范围（如下所示112表示单superpod，单server，2个device）
(hvm)$>start 112
(hvm)$> # 步骤5： 运行算子
(hvm)$>source hccl_config.sh
(hvm)$>bash start.sh reduce_scatter > log.txt
(hvm)$> # 步骤6：清除算子相关动态内存
(hvm)$>clear
(hvm)$> # 步骤7： 切换算子
(hvm)$>start 114
(hvm)$>...
```

### 3.3 自定义拓扑组网用户
当芯片或拓扑设计人员，需要在HCCL-VM工具上自定义拓扑组网时，需要按照工具的拓扑组网规范进行配置。
用户需要自行设计单个Server/Pod内的拓扑连接关系，以及device对应的端口配置。配置文件格式，参考ai_skills/skills/generate-server-topo-json/references/server_topo_description.yaml文档。

此场景下的步骤说明如下：
```
# 步骤1：用户自定义拓扑组网配置文件
 # 1.1 第一步，设计server/pod粒度的拓扑子网配置（参考：server_topo_description.yaml）
# 生成topo.json和rootinfo.json文件（手动执行脚本，或直接通过AI Skill生成）
bash generate_topo_rootinfo.sh -o ascend950_newtopo

 # 1.2 第二步，根据server/pod粒度的拓扑子网配置，修改或新增超节点配置文件（参考super_node_950D.yaml）
 # 1.3 第三步，组合超节点配置文件，修改或新增集群组网配置文件（参考ascend950_network_demo.yaml）

# 生成新的集群组网(手动执行脚本，或直接通过AI Skill生成)
bash generate_cluster_topo.sh -o ascend950_64_mix_topo
bash allocate_eid.sh

# 步骤2： 工具启动新生成的集群组网
hccl-vm start ascend950_64_mix_topo
(hvm)$> # 步骤3： 在当前集群组网上，选择当前算子的通信域范围（如下所示112表示单superpod，单server，2个device）
(hvm)$>start 112
(hvm)$> # 步骤4： 运行算子
(hvm)$>source hccl_config.sh
(hvm)$>bash start.sh reduce_scatter > log.txt
(hvm)$> # 步骤5：清除算子相关动态内存
(hvm)$>clear
(hvm)$> # 步骤6： 切换算子
(hvm)$>start 114
(hvm)$>...
```

### 3.4 UI配合使用
HCCL-VM工具提供了不同粒度的拓扑组网配置文件。通过这些配置文件可以与UI层结合使用，实现自定义拓扑组网。
- **UI拓扑组网显示**：UI层通过加载集群组网的配置文件，显示集群组网的拓扑结构。
- **UI拓扑组网设计**：用户可以在UI层，可视化设计集群组网的拓扑结构。最终生成集群组网的描述文件。

## 3. UI层

UI层分为前端UI和命令行终端UI两种形态，分别对应不同的用户场景。UI层是为用户提供简化友好的配置界面和配置脚本，方便用户快速配置和管理拓扑组网。
UI层配置可通过脚本或hccl-vm工具，直接生成拓扑组网IR数据。

1. **前端UI**
   - 提供用户友好的图形界面，用于配置自定义拓扑组网
   - 支持用户可视化界面编辑、组装拓扑组网
   - 支持AI工具辅助设计拓扑组网
   - 支持将拓扑组网UI形态，转换为IR层数据

2. **命令行终端UI**
   - 提供命令行界面，用户传入拓扑简化配置，执行hccl-test用例
   - 提供若干已有的拓扑组网配置模板，方便用户快速配置
   - 支持将拓扑组网命令行参数或简化的拓扑配置文件，转换为IR层数据

## 4. 拓扑组网IR层

拓扑组网IR层是为HCCL-VM工具和HCCL-VM前端自定义拓扑组网提供标准化的IR层数据。
IR层数据是HCCL-VM工具和HCCL-VM前端自定义拓扑组网的基础数据，它包含了网络拓扑的详细信息，包括节点、链路、端口、协议类型、带宽、芯片类型、server类型等完整网络语义信息。
拓扑组网IR层还需要转换为HCCL业务所需的topo.json和ranktable.json文件。

### 4.1 拓扑组网的分层设计

#### 4.1.1 拓扑组网分层描述

昇腾AI集群组网分为两个形态：Server形态和POD形态。
 - Server形态：
   - 每个Server内所有芯片类型相同
   - Server内一般采用FullMesh、Clos或Clos + FullMesh组网，网络层级为layer0
   - Server间一般采用CLOS或FullMesh（比较少）拓扑组网，网络层级为layer1
   - 多个Server组成一个超节点
   - 超节点间一般采用CLOS拓扑组网，网络层级为layer2
 - POD形态：
   - 每个POD内所有芯片类型相同
   - POD内一般采用2D-FullMesh或Clos拓扑组网
      - POD内一般采用Clos拓扑组网，网络层级为layer1
      - POD内一般采用2D-FullMesh拓扑组网，网络层级为layer0
   - POD间一般采用CLOS拓扑组网，网络层级为layer2
   - 多个POD组成一个超节点
   - 超节点间一般采用CLOS拓扑组网，网络层级为layer3

昇腾AI集群组网主要分为以下层：
1. **Server内组网**
   - Server内所有芯片类型相同
   - Server内组网类型分为：
      - **1DMESH拓扑组网** ———— 支持
      - **2DMESH拓扑组网** ———— 目前已废弃
      - **CLOS拓扑组网** ———— 支持
      - **CLOS + 1DMESH拓扑组网** ———— 支持
      - **...*
2. **超节点内Server间组网**
   - 不同Server可能采用不同的芯片类型
   - 不同Server可能采用不同的组网类型
   - Server间一般采用CLOS拓扑组网
3. **超节点间组网**
   - 超节点间一般采用CLOS拓扑组网

综上所述，我们在研究昇腾AI集群组网时，需要按照以上分层方案进行设计。同时，UI层进行配置和自定义组网时，也同样需要按照以上分层方案进行配置和设计。
根据上述分析，不同代际的芯片，其组网的差异主要体现在Server内的拓扑组网类型上。Server间、超级节点间一般都采用CLOS拓扑组网，相对比较简单。并且，一个超节点内不同server可能采用不同的芯片和组网类型，这也就是所谓混合集群组网。
IR层的数据结构设计，需要完整描述上述昇腾AI集群组网的全部网络信息。这些信息包括但不限于：
- 节点（NPU、Server(CPU)、超节点(CPU)）
- 链路（节点之间的通信链路）
- 端口（节点上的通信端口、IP地址）
- 协议类型（如UB_CTP、UB_MEM等）
- 带宽（端口通信带宽）
- 芯片类型（如910B、910C、910D等）
- server类型（如鲲鹏arm服务器、通用x86服务器等）
上述网络信息将被HCCL-VM或其他工具用于构建HCCL虚拟环境、功能仿真、性能仿真等。

#### 4.1.2 拓扑组网数据模型

```mermaid
erDiagram
    Network {
        string id PK
        string name
        int net_layer "网络层级"
        int super_node_num "超节点数量"
    }

    SuperNode {
        string id PK
        string type "组网形态:Server | POD"
        int element_num "Server/POD数量"
        int net_layer "网络层级"
    }

    Server {
        string id PK
        string net_type "组网类型: 1DMESH | CLOS | CLOS + 1DMESH | ..."
        int npu_num "NPU数量"
        int net_layer "网络层级"
    }

    POD {
        string id PK
        string net_type "组网类型: 2DMESH | CLOS | CLOS + 1DMESH | ..."
        int npu_num "NPU数量"
        int net_layer "网络层级"
    }

    NPU {
        string id PK
        string chip_type "芯片类型"
        int port_num "端口数量"
        int die_num "UDie数量"
    }

    CPU {
        string id PK
        string chip_type "芯片类型"
        string ip "IP地址"
    }

    Switch {
        string id PK
        string chip_type "芯片类型"
        int band_width "带宽"
    }

    Network ||--o{ SuperNode : "contains"
    SuperNode ||--o{ Server : "contains"
    SuperNode ||--o{ POD : "contains"
    Server ||--o{ CPU : "contains"
    Server ||--o{ NPU : "contains"
    POD ||--o{ CPU : "contains"
    POD ||--o{ NPU : "contains"
    CPU }|--|{ NPU : "link"
    Switch }|--|{ NPU : "link"
```

拓扑组网数据模型描述了昇腾AI集群中各个组件之间的网络连接关系：

1. **超节点层**：
   - 超节点是最高层级的网络单元，包含多个Server或POD
   - 超节点之间通过layer2的CLOS拓扑组网进行通信
   - 一个超节点内只可能包含都是Server形态组网、或都是POD形态组网，不能同时包含两种形态

2. **Server层**：
   - Server包含多个NPU节点
   - Server之间通过layer1的CLOS拓扑组网进行通信
   - 同一Server内的NPU芯片类型相同

3. **POD层**：
   - POD包含多个NPU节点
   - POD之间通过layer1的CLOS拓扑组网进行通信
   - 同一POD内的NPU芯片类型相同

4. **NPU层**：
   - NPU是最基本的计算节点
   - 同一Server或POD内的NPU之间通过layer0的PEER2PEER（直连）或PEER2NET（通过网络）进行通信
   - Server内的NPU一般采用1DMESH、CLOS或CLOS + 1DMESH等拓扑类型
   - POD内的NPU一般采用2D-FullMesh或CLOS等拓扑类型

5. **网络层级**：
   - layer0：Server内或POD内的NPU之间通信，通信质量最好
   - layer1：Server之间或POD之间的通信
   - layer2：超节点之间的通信
   - layer3：POD形态下超节点之间的通信，通信质量相对较差

该数据模型为HCCL-VM工具和HCCL-VM前端自定义拓扑组网提供了标准化的IR层数据结构基础，确保能够完整描述昇腾AI集群组网的全部网络信息。
### 4.2 自定义组网的边界

从上述分析可知，昇腾AI集群组网包含多层网络，每层网络都有不同的协议类型、带宽、芯片类型、server类型等信息。自定义组网时，我们首先需要确认，自定义组网的边界是什么 ———— 即昇腾AI集群组网中，哪些是固定、哪些是可变的。未来的组网形态，哪些是继承的，哪些的可扩展的。

现规定自定义组网的边界如下：
- 超节点间的组网类型固定为CLOS拓扑组网
- Server间的组网类型固定为CLOS拓扑组网
- POD间的组网类型固定为CLOS拓扑组网
- Server内组网类型可变，但其中固定为FullMesh、Clos或Clos + FullMesh组网、或自定义组网类型，网络层级为layer0
- POD内组网类型可变，但其中固定为2D-FullMesh或Clos拓扑组网、或自定义组网类型，网络层级为layer0或layer1
- Server内或POD内芯片类型统一，不能混合使用不同芯片类型的设备
- Server内或POD内芯片数量可变，由用户自定义
- 芯片的Port数量可变，由用户自定义
- 芯片的Port编号定义为"die_id/port_idx": 如"0/0"表示die0的port0号端口， "1/0"表示die1的port0号端口
- Port的带宽可变，由用户自定义。但与芯片类型绑定
- 链路的协议类型可变，由用户自定义。
- Port绑定IP地址可变，由用户自定义。一般情况每个Port绑定一个IP地址。但支持多个Port绑定同一个IP地址
- 卡与卡之间的链路分为两种类型（linkType）：
   - **PEER2PEER** ———— 用于直连链路：其链路定义通过Port对确定
   - **PEER2NET** ———— 通过网卡通信的链路：其链路定义通过网络面确定。具有相同网络面ID的Port，表示其之间存在通信链路
- Server内POD的芯片类型统一，不能混合使用不同芯片类型的设备
- 不同Server内或POD内芯片类型可能不同，即混合组网
- 网络层次（Level）代表通信质量，网络层级越小，通信质量越好。
- 一个超节点内只可能包含都是Sever形态组网、或都是POD形态组网。不能同时包含Sever形态组网和POD形态组网。

### 4.3 术语说明

为方便后续的自定义组网，我们定义了以下术语：

| 术语              | 用途                              | 可能值                            |
| ---------------- | --------------------------------- | -------------------------------- |
| `level`          | 网络层次（Level）                   | `0/1/2/3`                        |
| `linkType`       | 链路类型（linkType）:在集合通信中，网络层级level1/level2/level3对应链路类型只有PEER2NET                | `PEER2PEER/PEER2NET`             |
| `chipType`       | 芯片类型（chipType）                | `910B/910C/910D`                 |
| `link`           | 链路信息：包含port、linkType、网络面ID、position| NA                     |
| `position`       | 表示通信使用的网卡位置，是host网卡还是device网卡 | `HOST/DEVICE`           |
| `protocol`       | 表示通信使用的协议类型                | `UB_CTP/UB_MEM等`                |

### 4.4 昇腾集群组网描述
HCCL-VM工具预期通过一套网络链路描述配置文件，来描述昇腾AI集群组网的全部网络信息。同时，为了适配工具各种不同的使用场景下的易用性体验，HCCL-VM工具同时提供了一套对应的脚本工具，来方便用户自定义集群组网。

```mermaid
flowchart TD
    subgraph 集群组网配置框架
        A[简化配置文件] --> B[脚本工具]
        B[脚本工具] --> C[集群组网配置文件]
        D[用户自定义集群组网配置文件] --> C
    end
    
    style A fill:#f9f,stroke:#333,stroke-width:2px,color:#000000
    style B fill:#bbf,stroke:#333,stroke-width:2px,color:#000000
    style C fill:#bfb,stroke:#333,stroke-width:2px,color:#000000
    style D fill:#fff,stroke:#333,stroke-width:2px,color:#000000
```

#### 4.4.1 昇腾集群组网描述框架
HCCL-VM工具保存了一份已有的拓扑组网配置文件库。用户可以根据需要，直接加载相应的集群组网配置文件。集群组网配置文件结构如下：
```
asset/topo_info/
├── Ascend950_network_demo0/      
│   ├── server0/                  ← Server
│   │   ├── topo_a5_0_8.json      ← topo.json文件
│   │   ├── rootinfo_a5_0_8.json  ← hccl_rootInfo.json文件
│   │   └── switch_description.json   ← 框内交换机描述文件
│   ├── server1/
│   ├── server2/
│   ├── server3/
│   └── switch_description.json   ← 出框交换机描述文件
├── Ascend950_hf/                 ← 单 server 配置
│   ├── server0/
│   │   ├── topo_a5_hf.json      ← topo.json文件
│   │   ├── rootinfo_a5_hf.json  ← hccl_rootInfo.json文件
│   │   └── switch_description.json   ← 框内交换机描述文件
│   └── ranktable_hf.json        ← ranktable.json文件
├── Ascend950_ubx/
│   ├── server0/
│   │   ├── topo_a5_ubx.json      ← topo.json文件
│   │   ├── rootinfo_a5_ubx.json  ← hccl_rootInfo.json文件
│   │   └── switch_description.json   ← 框内交换机描述文件
└── 其他拓扑组网
```
**注意**
 - 一个集群拓扑组网主要由两层组成：server/pod内组网描述和超节点内Server/pod间组网描述；
 - 框内拓扑组网描述由topo.json文件、hccl_rootInfo.json文件、switch_description.json文件组成；
 - server间拓扑组网有两种描述方式：
   - **ranktable.json文件 + switch_description.json文件** ———— 支持（即用户提供ranktable.json文件）
   - **工具综合所有server组网信息 + switch_description.json文件** ———— 支持（即工具根据所有server的配置自动生成ranktable.json文件）

#### 4.4.2 用户使用场景说明
HCCL-VM工具预期提供两种粒度的拓扑组网配置文件：
 - **server/pod粒度拓扑配置文件** ———— 描述了一个 server/pod 内所有设备的连接关系。
   - 包含topo.json文件、hccl_rootInfo.json文件、switch_description.json文件。
   - 包含不同芯片不同机型配置文件：
     - Ascend950系列server形态：标准0+8拓扑/HF/UBX机型等；
     - Ascend950系列pod形态：标准2+6拓扑等；
     - Ascend960系列server形态：标准机型拓扑等;
     - Ascend960系列pod形态：标准机型拓扑等；
 - **server间拓扑组网配置文件** ———— switch_description.json文件。

 **注意**
  - 若芯片类型和机型确定后，用户可以通过已有的server/pod粒度拓扑配置文件，进行组合配置，以描述完整的集群拓扑组网。
  - 若当前机型无法满足需求时，用户需要根据算法的计算需求，生成需要的server/pod粒度拓扑配置文件。

##### 4.4.2.1 使用已有的集群组网配置库
HCCL-VM工具预期提供了一套已有的拓扑组网配置文件库。用户可以根据需要，直接加载相应的集群组网配置文件。用户需要根据算法的计算需求，选择合适的拓扑组网配置文件。
大部分使用场景下，一般用户只根据已有的芯片和机型，进行算法开发和验证。此时用户只需要选择已有的集群组网配置文件，无需自定义。
HCCL-VM工具预期为Ascend950系列芯片和Ascend960系列芯片提供多种标准的集群组网配置文件，可满足大部分场景下的需求。

##### 4.4.2.2 使用已有server/pod配置文件进行组合配置
HCCL-VM工具提供了server/pod粒度的拓扑组网配置文件，用户可以根据需要，进行组合配置，以描述符合自己需求的完整的集群拓扑组网。
预期用户可能在如下场景可能需要进行组合配置：
 - 若用户验证的算法需要较大的昇腾集群拓扑组网规模，且当前工具提供的昇腾集群组网样例无法满足需求时，用户进行自定义组合配置。
 - 若用户验证的算法需要不同的芯片和机型（混合组网形态），如Ascend950系列server形态和Ascend960系列server形态。

```mermaid
flowchart TD
    subgraph 已有Server粒度拓扑配置文件库
        S1["Ascend950 Server<br/>(标准0+8拓扑)"]
        S2["Ascend950 Server<br/>(HF机型)"]
        S3["Ascend950 Server<br/>(UBX机型)"]
        S4["Ascend950 Pod<br/>(标准2+6拓扑)"]
        S5["Ascend960 Server<br/>(标准机型拓扑)"]
        S6["Ascend960 Pod<br/>(标准机型拓扑)"]
        S7["其他机型..."]
    end

    subgraph 场景一:扩大集群规模
        S1 --> C1["组合多个同类型<br/>Server/Pod配置"]
        S2 --> C1
        C1 --> R1["完整集群拓扑组网<br/>(大规模同构集群)"]
    end

    subgraph 场景二:混合组网形态
        S1 --> C2["组合不同芯片/机型<br/>Server/Pod配置"]
        S5 --> C2
        C2 --> R2["完整集群拓扑组网<br/>(异构混合集群)"]
    end

    subgraph 组合配置输出
        R1 --> OUT["集群拓扑组网配置文件"]
        R2 --> OUT
    end

    OUT --> FINAL["ranktable.json<br/>+ switch_description.json<br/>+ 各server/pod拓扑文件"]

    style S1 fill:#e6f3ff,stroke:#333,stroke-width:1px,color:#000000
    style S2 fill:#e6f3ff,stroke:#333,stroke-width:1px,color:#000000
    style S3 fill:#e6f3ff,stroke:#333,stroke-width:1px,color:#000000
    style S4 fill:#e6f3ff,stroke:#333,stroke-width:1px,color:#000000
    style S5 fill:#fff3e6,stroke:#333,stroke-width:1px,color:#000000
    style S6 fill:#fff3e6,stroke:#333,stroke-width:1px,color:#000000
    style S7 fill:#f0f0f0,stroke:#333,stroke-width:1px,color:#000000
    style C1 fill:#bbf,stroke:#333,stroke-width:2px,color:#000000
    style C2 fill:#bbf,stroke:#333,stroke-width:2px,color:#000000
    style R1 fill:#bfb,stroke:#333,stroke-width:2px,color:#000000
    style R2 fill:#bfb,stroke:#333,stroke-width:2px,color:#000000
    style OUT fill:#f9f,stroke:#333,stroke-width:2px,color:#000000
    style FINAL fill:#ffb,stroke:#333,stroke-width:2px,color:#000000
```

##### 4.4.2.3 自定义组网
当工具提供的server/pod粒度拓扑配置文件无法满足需求时，用户需要根据算法的计算需求，生成需要的server/pod粒度拓扑配置文件。再根据用户自定义的server/pod粒度拓扑配置文件，进行组合配置，以描述完整的集群拓扑组网。
HCCL-VM工具为提升易用性，预期将提供一种更简化的自定义组网配置文件格式。并提供一系列脚本工具，帮助用户快速生成符合需求的server/pod粒度拓扑配置文件。



### 4.5 拓扑组网IR层数据的格式设计
所谓拓扑组网IR层数据，是指HCCL-VM工具解析集群组网配置文件后，生成的中间数据。IR数据合并了topo.json和hccl_rootInfo.json/ranktable.json文件的信息。同时，IR数据还包含了server/POD之外的网络交换机的数据信息（如路由/带宽/协议等）。

#### 4.5.1 层次关系总览

```
Network
├── version: string                          版本号 (如 "2.0")
├── superPods: vector<SuperPod>              超节点列表
│
└── SuperPod
    ├── superPodId: int                      超节点 ID
    ├── servers: vector<Server>              服务器列表
    │
    └── Server
        ├── serverId: int                    服务器 ID (SuperPod 内唯一)
        ├── hardwareType: string             硬件类型 (如 "Atlas 850")
        ├── netInstanceId: string            网络实例 ID (如 "sp_0_srv_0")
        │
        ├── devices: vector<Device>          设备列表
        │   │
        │   └── Device
        │       ├── localId: int             服务器内本地 ID (0-7)
        │       ├── deviceId: int            全局设备 ID
        │       └── ports: vector<Port>      端口列表
        │           │
        │           └── Port
        │               ├── portId: string       端口标识 (如 "1/7", "0/1", "d2h")
        │               ├── layer: int           网络层号 (0=设备间直连, 1=出框, 2+=其他)
        │               ├── eid: string          EID 地址 (十六进制字符串)
        │               ├── linkType: LinkType   连接类型 (PEER2PEER / PEER2NET)
        │               ├── planeId: string      平面 ID (如 "plane_0", "plane_1")
        │               ├── protocols: vector    支持的协议列表
        │               ├── topoType: TopoType   所属拓扑类型 (1DMESH / CLOS)
        │               ├── topoInstanceId: int  拓扑实例 ID
        │               └── position: Position   位置 (DEVICE / HOST)
        │
        └── links: vector<Link>              连接列表 (来自 topo edge_list)
            │
            └── Link
                ├── linkId: string               连接唯一标识 (如 "L0_P2P_0_1_I0")
                ├── netLayer: int                网络层号
                ├── linkType: LinkType           PEER2PEER / PEER2NET
                ├── topoType: TopoType           拓扑类型 (1DMESH / CLOS)
                ├── topoInstanceId: int          拓扑实例 ID
                ├── topoAttr: string             拓扑属性
                ├── sideA: LinkPortRef           A 端 {localId, portIds[]}
                ├── sideB: LinkPortRef           B 端 {localId, portIds[]} (PEER2NET 时为空)
                ├── protocols: vector            支持的协议列表
                └── position: Position           DEVICE / HOST
```

**层次关系说明**：

| 层级 | 结构 | 职责 | 数据来源 |
|---|---|---|---|
| L0 | `Network` | 描述整个集群网络，包含所有 SuperPod | rootinfo `version` |
| L1 | `SuperPod` | 描述一个超节点内的网络，包含多个 Server | 目录结构 `Ascend950_superpod0/` |
| L2 | `Server` | 描述一台服务器内的网络拓扑，包含 Device 和 Link | 一对 topo + rootinfo JSON 文件 |
| L3 | `Device` | 描述一个设备，包含所有 Port | rootinfo `rank_list[i]` |
| L4 | `Port` | 描述一个端口，包含 EID、连接类型、协议等 | rootinfo `rank_addr_list` + topo `edge_list` 关联 |
| L3 | `Link` | 描述一条连接，包含两端设备端口引用和协议 | topo `edge_list[i]` |

**关键归属规则**：
- `Port` 归属 `Device`：每个端口属于且仅属于一个设备
- `Link` 归属 `Server`：连接描述的是服务器内的拓扑关系，不属于单个设备
- `Device` 归属 `Server`：`localId` 仅在 Server 内唯一
- `Server` 归属 `SuperPod`：`serverId` 在 SuperPod 内唯一
- 全局唯一标识为 `deviceId`，通过 `Network` 层级索引可快速定位

#### 4.5.2 详细结构定义

##### 4.5.2.1 Port — 端口信息
```cpp
struct Port {
    std::string portId;           ///< 端口标识 (如 "1/7", "0/1", "d2h")
    int layer;                    ///< 网络层号 (0=设备间直连, 1=出框网络, 2+=其他)
    std::string eid;              ///< EID 地址 (十六进制字符串, 如 "0x00000000000000000000000000000001")
    LinkType linkType;            ///< 连接类型 (PEER2PEER / PEER2NET / UNKNOWN)
    std::string planeId;          ///< 平面 ID (如 "plane_0", "plane_1")

    // 以下为从 topo edge 中关联的信息
    std::vector<Protocol> protocols;  ///< 该端口支持的协议列表
    TopoType topoType;            ///< 所属拓扑类型 (1DMESH / CLOS)
    int topoInstanceId;           ///< 拓扑实例 ID
    Position position;            ///< 位置 (DEVICE / HOST)

    Port()
        : portId("")
        , layer(0)
        , eid("")
        , linkType(LinkType::UNKNOWN)
        , planeId("")
        , protocols()
        , topoType(TopoType::UNKNOWN)
        , topoInstanceId(0)
        , position(Position::UNKNOWN) {}
};
```

**字段来源映射**：

| Port 字段          | 来源                                                                |
| ---------------- | ----------------------------------------------------------------- |
| `portId`         | rootinfo `rank_addr_list.ports[i]`                                |
| `layer`          | rootinfo `level_list.net_layer`                                   |
| `eid`            | rootinfo `rank_addr_list.addr`                                    |
| `linkType`       | topo `edge_list.link_type`（通过 local\_id + port + layer 关联）        |
| `planeId`        | rootinfo `rank_addr_list.plane_id`                                |
| `protocols`      | topo `edge_list.protocols`（通过 local\_id + port + layer 关联）        |
| `topoType`       | topo `edge_list.topo_type`（通过 local\_id + port + layer 关联）        |
| `topoInstanceId` | topo `edge_list.topo_instance_id`（通过 local\_id + port + layer 关联） |
| `position`       | topo `edge_list.position`（通过 local\_id + port + layer 关联）         |

##### 4.5.2.2 Device — 设备信息
```cpp
struct Device {
    int localId;                  ///< 服务器内本地 ID (0-7)
    int deviceId;                 ///< 全局设备 ID
    DevType devType;              ///< 设备类型 (DEV_TYPE_950/DEV_TYPE_960)
    std::vector<Port> ports;      ///< 该设备的所有端口

    Device()
        : localId(-1)
        , deviceId(-1)
        , ports() {}

    // 便捷方法
    std::vector<const Port*> GetPortsByLayer(int layer) const;
    std::vector<const Port*> GetPortsByLinkType(LinkType type) const;
    std::vector<const Port*> GetPortsByPlane(const std::string& planeId) const;
    const Port* GetPort(const std::string& portId) const;
};
```

##### 4.5.2.3 LinkPortRef — 连接端引用

```cpp
struct LinkPortRef {
    int localId;                          ///< 设备 local_id
    std::vector<std::string> portIds;     ///< 端口 ID 列表

    LinkPortRef()
        : localId(-1)
        , portIds() {}
};
```

##### 4.5.2.4 Link — 连接信息

```cpp
struct Link {
    std::string linkId;           ///< 连接唯一标识 (如 "L0_P2P_0_1_I0")
    int netLayer;                 ///< 网络层号
    LinkType linkType;            ///< 连接类型 (PEER2PEER / PEER2NET)
    TopoType topoType;            ///< 拓扑类型 (1DMESH / CLOS)
    int topoInstanceId;           ///< 拓扑实例 ID
    std::string topoAttr;         ///< 拓扑属性
    LinkPortRef sideA;            ///< A 端设备端口引用
    LinkPortRef sideB;            ///< B 端设备端口引用 (PEER2NET 时 localId=-1)
    std::vector<Protocol> protocols;  ///< 支持的协议列表
    Position position;            ///< 位置 (DEVICE / HOST)

    Link()
        : linkId("")
        , netLayer(0)
        , linkType(LinkType::UNKNOWN)
        , topoType(TopoType::UNKNOWN)
        , topoInstanceId(0)
        , topoAttr("")
        , sideA()
        , sideB()
        , protocols()
        , position(Position::UNKNOWN) {}

    bool IsPeer2Peer() const { return linkType == LinkType::PEER2PEER; }
    bool IsPeer2Net() const { return linkType == LinkType::PEER2NET; }
};
```
**字段来源映射**：

| Link 字段          | 来源                                                              |
| ---------------- | --------------------------------------------------------------- |
| `linkId`         | 由 `netLayer + linkType + localA + localB + topoInstanceId` 组合生成 |
| `netLayer`       | topo `edge_list.net_layer`                                      |
| `linkType`       | topo `edge_list.link_type`                                      |
| `topoType`       | topo `edge_list.topo_type`                                      |
| `topoInstanceId` | topo `edge_list.topo_instance_id`                               |
| `topoAttr`       | topo `edge_list.topo_attr`                                      |
| `sideA.localId`  | topo `edge_list.local_a`                                        |
| `sideA.portIds`  | topo `edge_list.local_a_ports`                                  |
| `sideB.localId`  | topo `edge_list.local_b`                                        |
| `sideB.portIds`  | topo `edge_list.local_b_ports`                                  |
| `protocols`      | topo `edge_list.protocols`                                      |
| `position`       | topo `edge_list.position`                                       |

##### 4.5.2.5 Server — 服务器信息

```cpp
struct Server {
    int serverId;                         ///< 服务器 ID (在 SuperPod 内唯一)
    std::string hardwareType;             ///< 硬件类型 (如 "Atlas 850")
    std::string netInstanceId;            ///< 网络实例 ID (如 "sp_0_srv_0")
    std::vector<Device> devices;          ///< 设备列表
    std::vector<Link> links;              ///< 连接列表 (来自 topo edge_list)
    // todo: hostIP字段

    Server()
        : serverId(-1)
        , hardwareType("")
        , netInstanceId("")
        , devices()
        , links() {}

    // 便捷方法
    const Device* GetDevice(int localId) const;
    const Link* GetLink(const std::string& linkId) const;
    std::vector<const Link*> GetLinksByLayer(int layer) const;
    std::vector<const Link*> GetLinksByType(LinkType type) const;
    std::vector<const Link*> GetDeviceLinks(int localId) const;
    int GetDeviceCount() const { return static_cast<int>(devices.size()); }
    int GetLinkCount() const { return static_cast<int>(links.size()); }
};
```

##### 4.5.2.6 SuperPod — 超节点信息

```cpp
struct SuperPod {
    int superPodId;                       ///< 超节点 ID
    std::vector<Server> servers;          ///< 服务器列表

    SuperPod()
        : superPodId(-1)
        , servers() {}

    // 便捷方法
    const Server* GetServer(int serverId) const;
    int GetServerCount() const { return static_cast<int>(servers.size()); }
    int GetTotalDeviceCount() const;
};
```
##### 4.5.2.7 Network — 网络总结构

```cpp
struct Network {
    std::string version;                  ///< 版本号
    std::vector<SuperPod> superPods;      ///< 超节点列表

    // 快速查询索引
    std::map<int, std::vector<std::pair<int, int>>> deviceIndex;  ///< deviceId → [(superPodId, serverId)]
    std::map<std::string, std::vector<std::tuple<int, int, int>>> eidIndex;  ///< eid → [(superPodId, serverId, localId)]

    Network()
        : version("")
        , superPods()
        , deviceIndex()
        , eidIndex() {}

    // 便捷方法
    const SuperPod* GetSuperPod(int superPodId) const;
    const Server* GetServer(int superPodId, int serverId) const;
    const Device* GetDeviceByGlobalId(int deviceId) const;
    std::vector<const Device*> GetAllDevices() const;
    std::vector<const Port*> GetAllPortsByLayer(int layer) const;
    std::vector<const Port*> GetAllPortsByLinkType(LinkType type) const;
    std::vector<const Link*> GetAllLinksByType(LinkType type) const;
    int GetSuperPodCount() const { return static_cast<int>(superPods.size()); }
    int GetTotalDeviceCount() const;
    int GetTotalLinkCount() const;

    ParseStatus BuildIndexes();
};
```

***

### 4.6 数据结构关系图

```
┌─────────────────────────────────────────────────────────────────┐
│ Network                                                         │
│  version: "2.0"                                                 │
│  ┌───────────────────────────────────────────────────────────┐  │
│  │ SuperPod[0]                                               │  │
│  │  superPodId: 0                                            │  │
│  │  ┌─────────────────────────────────────────────────────┐  │  │
│  │  │ Server[0]                                           │  │  │
│  │  │  serverId: 0                                        │  │  │
│  │  │  hardwareType: "Atlas 850"                          │  │  │
│  │  │  netInstanceId: "sp_0_srv_0"                        │  │  │
│  │  │  ┌───────────────────────────────────────────────┐  │  │  │
│  │  │  │ Device[0]                                    │  │  │  │
│  │  │  │  localId: 0, deviceId: 0                     │  │  │  │
│  │  │  │  ┌─────────────────────────────────────────┐  │  │  │  │
│  │  │  │  │ Port[0]  portId="1/7"  layer=0          │  │  │  │  │
│  │  │  │  │   eid="0x...01"  linkType=PEER2PEER     │  │  │  │  │
│  │  │  │  │   planeId="plane_1"  protocols=[UB_CTP] │  │  │  │  │
│  │  │  │  ├─────────────────────────────────────────┤  │  │  │  │
│  │  │  │  │ Port[1]  portId="1/6"  layer=0          │  │  │  │  │
│  │  │  │  │   eid="0x...02"  linkType=PEER2PEER     │  │  │  │  │
│  │  │  │  ├─────────────────────────────────────────┤  │  │  │  │
│  │  │  │  │ Port[7]  portId="0/1"  layer=1          │  │  │  │  │
│  │  │  │  │   eid="0x...08"  linkType=PEER2NET      │  │  │  │  │
│  │  │  │  │   planeId="plane_0"  protocols=[UB_CTP] │  │  │  │  │
│  │  │  │  └─────────────────────────────────────────┘  │  │  │  │
│  │  │  ├───────────────────────────────────────────────┤  │  │  │
│  │  │  │ Device[1]  localId: 1, deviceId: 1            │  │  │  │
│  │  │  │  ...                                          │  │  │  │
│  │  │  └───────────────────────────────────────────────┘  │  │  │
│  │  │  ┌───────────────────────────────────────────────┐  │  │  │
│  │  │  │ Links:                                         │  │  │  │
│  │  │  │  Link[0]: L0_P2P_0_1_I0                       │  │  │  │
│  │  │  │   sideA={localId:0, ports:["1/7"]}            │  │  │  │
│  │  │  │   sideB={localId:1, ports:["1/7"]}            │  │  │  │
│  │  │  │   protocols=[UB_CTP, UB_MEM]                  │  │  │  │
│  │  │  │  Link[1]: L1_P2N_0_I0                         │  │  │  │
│  │  │  │   sideA={localId:0, ports:["0/1",...,"0/8"]}  │  │  │  │
│  │  │  │   sideB={} (PEER2NET 无对端)                  │  │  │  │
│  │  │  └───────────────────────────────────────────────┘  │  │  │
│  │  └─────────────────────────────────────────────────────┘  │  │
│  │  ┌─────────────────────────────────────────────────────┐  │  │
│  │  │ Server[1]  ...                                      │  │  │
│  │  └─────────────────────────────────────────────────────┘  │  │
│  └───────────────────────────────────────────────────────────┘  │
│  ┌───────────────────────────────────────────────────────────┐  │
│  │ SuperPod[1]  ...                                          │  │
│  └───────────────────────────────────────────────────────────┘  │
└─────────────────────────────────────────────────────────────────┘
```

### 4.7 相关脚本工具

#### 4.7.1 生成topo.json文件工具


#### 4.7.2 生成ranktable.json文件工具


#### 4.7.3 生成rootinfo.json文件工具


#### 4.7.4 生成集群组网拓扑工具
当用户需要根据已有的server/pod粒度的拓扑信息，生成集群组网拓扑时，可以使用该工具。
工具功能描述：
 - 根据用户提供的简单配置描述文件，生成集群组网拓扑文件。
 - 工具负责为每个server/pod分配唯一的ID，用于在拓扑文件中引用。
 - 工具负责为每个host/device的port/portgroup分配唯一的ID，用于在拓扑文件中引用。

一个超节点的拓扑信息如下（文件名：super_node_910D_0_8.yaml）：
```
type: "super_node_network"
name: "super_node_910D_0_8"
description: "超级节点内网络连接结构"

# 拓扑形态：server | POD
type: "server"
server_num: 8
server_list:
  - {id: 0, host_type: "x86", server_info: "server_950_0_8"}
  - {id: 1, host_type: "x86", server_info: "server_950_1_8"}
  - {id: 2, host_type: "x86", server_info: "server_950_2_8"}
  - {id: 3, host_type: "x86", server_info: "server_950_3_8"}
  - {id: 4, host_type: "x86", server_info: "server_950_4_8"}
  - {id: 5, host_type: "x86", server_info: "server_950_5_8"}
  - {id: 6, host_type: "x86", server_info: "server_950_6_8"}
  - {id: 7, host_type: "x86", server_info: "server_950_7_8"}

```
整个集群网络的拓扑信息如下：

```
name: "network_demo1"
description: "昇腾芯片集群组网拓扑示例"

super_node_num: 1
super_node_list:
  - {id: 0, name: "super_node_910D_0_8", link_file: "super_node_910D_0_8.yaml"}
```
其中，`server_info` 表示server粒度的拓扑组网信息，可以根据name从工具组网库中查询详细组网链接信息；`host_ip` 表示每个server的IP地址；`host_type` 表示每个server的主机类型；

***


## 5. 数据模型DB层

数据模型DB层是HCCL-VM工具的基础数据存储层，它是HCCL底层硬件模块的抽象软件模型，是HCCL-VM工具运行的底层数据库。
数据模型不仅包含了网络拓扑的详细信息，还包含了昇腾芯片内存、event、notify、runtimg等运行时硬件资源的配置。

## 6. 自定义拓扑组网


## 7. 一个完整的组图拓扑示例

## 8. 附录

### 8.1 topo.json文件样例

`topo.json` 描述了一个 server 内所有设备的连接关系。当芯片类型和机型确定后，topo.json文件也就随之确定。

```json
{
  "version": "2.0",
  "peer_count": 8,
  "peer_list": [
    {"local_id": 0},
    {"local_id": 1},
    {"local_id": 2},
    {"local_id": 3},
    {"local_id": 4},
    {"local_id": 5},
    {"local_id": 6},
    {"local_id": 7},
  ],
  "edge_count": 28,
  "edge_list": [
    {
      "net_layer": 0,
      "link_type": "PEER2PEER",
      "protocol": ["UB_CTP", "UB_MEM"],
      "topo_type": "1DMESH",
      "topo_instance_id":0,
      "local_a": 0,
      "local_a_port": ["0/0"],
      "local_b": 1,
      "local_b_port": ["0/1"],
      "position": "DEVICE"
    },
    ...
  ]
}
```

### 8.2 rootinfo.json文件样例


### 8.3 ranktable.json文件样例

`ranktable.json` 描述了本次运行使用的设备和 IP 映射关系。ranktable.json描述的是本次算子运行的全局信息，它可能包含了多个server、超节点的NPU设备信息。

```json
{
  "version": "2.0",
  "detour": true,
  "rank_count": 4,
  "rank_list": [
    {
      "device_id": 0,
      "local_id": 0,
      "device_port": 6000,
      "level_list": [
        {
          "net_layer": 0,
          "net_instance_id": "superPod0-rack0",
          "net_type": "TOPO_FILE_DESC",
          "net_attr": "",
          "rank_addr_list": [
            {
               "addr_type": "EID",
               "addr": "0000000000000000000xxxx"
               "ports": ["0/0", "0/1"],
               "plane_id": "planeA"
            },
            {
               "addr_type": "IP",
               "addr": "10.0.0.2",
               "ports": ["0/0", "0/1"],
               "plane_id": "planeB"
               }
          ]
        }
        ...
      ]
    }
  ]
}
```

### 8.4 自定义拓扑组网配置文件样例


### 8.5 设备信息配置文件样例