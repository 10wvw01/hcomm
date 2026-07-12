# RFC：集群通信快速亚健康监测

- 起始日期：2026-06-01
- RFC PR编号：2491
- 相关Issue：249

## 概要

本RFC提出一种**面向RoCE无损集群的分层分域最小代价网络探测方法**，通过拓扑感知生成最小开销探测矩阵，结合RNIC硬件计数器与自适应异常判定，实现低开销、高精度的网络状态监测与链路级故障定位，为昇腾HCCL提供无侵入、可大规模部署的通信观测能力。

## 背景与动机

- 为什么需要这个功能/修改？

  稳定的高速网络支撑起HCCL的性能表现。链路抖动、拥塞、HOST内瓶颈、配置偏差等问题，会直接引发集合通信长尾、任务降速甚至中断，制约集群稳定性与算力效率。现有监控手段存在探测开销大、依赖丢包、主机内故障误报高等缺陷，无法为HCCL提供低侵入、高精度、链路可识别的网络监测能力。为补齐昇腾生态在大规模集群下的可观测性短板，需构建轻量化、自适应、联合指标增强的网络监测系统。

- 它解决了什么问题？

  **针对复杂网络拓扑的认知问题**，设计了在Spine-Leaf、HammingMesh、3D-Torus等集群拓扑下，自动识别拓扑、和保证最少探测路径数的分层分域探测的功能。

  **针对网络监测指标获取问题**，解决传统探测冗余高、链路不可识别、无法精准获取全链路时延 / 丢包率，缺少RNIC硬件计数器（CNP）分析能力的问题。

  **针对异常分析定位问题**，解决静态阈值误报高、无法准确定位到链路级根因的问题。

  **针对大规模集群的适应问题**，解决大规模集群下单主机/单卡探测压力过大、全链路信息收敛慢、监控系统可扩展性不足的问题。

- 预期的使用场景是什么？

  在昇腾集群大规模分布式训练中，为AllReduce、RingAllReduce等集合通信提供实时网络质量监测。针对**训练时延抖动、迭代速度变慢、吞吐突降、算力利用率不足、通信长尾**等性能衰减问题，实现网络层快速定位。

  面向RoCE网络，对**链路闪断、拥塞、交换机丢包、NPU丢包、hash 碰撞**等异常进行检测与定位。解决无法识别慢故障、故障定位不准等问题。


## 详细设计

### 1. 总体架构

架构设计分两层：`控制层`为中控设备，用户直接操作。设置ranktable、拓扑发现、编排pinglist、数据聚合、异常诊断（可独立运行）等模块。`Host层`控制device执行探测、数据上传。网络拓扑探测使用hccn_tool工具暴露的基于UDP的traceroute和lldp工具，网络状态探测的主动探测部分依赖hccn_rping的pingmesh接口，并行多对多探测；网卡PFC/CNP计数器收集部分依赖hccn_tool的stat工具。最终输出网络拓扑图和网络状态图。

#### 模块设计

![模块架构图](figures/0001-topology-based-ccl-monitor-architecture.svg)

网络监控应先进行拓扑发现，之后支持反复地网络探测。

| 拓扑发现阶段     | 数据内容                                         |
| ---------------- | ------------------------------------------------ |
| 控制层 → Host层  | tracert探测任务列表（源目的ip、端口）            |
| Host层 → 控制层  | tracert路径结果（路径多跳ip列表）                |
| **网络探测阶段** | **数据内容**                                     |
| 控制层 → Host层  | 每个device的PingList（from_ip, to_ip, port_num） |
| Host层 → 控制层  | PingPong 结果（P99 时延、通过率）                |

### 2.编译和运行

#### 环境变量配置

```bash
cd <repo_dir>

export THIRDLIB_ROOT=/usr/local/third_lib
export ASCEND_HOME_PATH=/usr/local/Ascend
export ASCEND_CANN_PATH=/usr/local/Ascend/ascend-toolkit/latest/aarch64-linux
source "$THIRDLIB_ROOT/share/disp_probe/third_party/env.sh"
```

#### 编译

```bash
cmake -S . -B build \
  -DTHIRDLIB_ROOT="$THIRDLIB_ROOT" \
  -DCMAKE_BUILD_TYPE=Release

cmake --build build -j"$(nproc)"
```

#### 基本配置

使用 JSON 配置文件(example:./control_json/910b2_info.json)描述控制拓扑和访问信息。

**模板**：

```json
{
    "deploy": {
        "default_ssh_port": 22,
        "host_to_user_pair": {
            "ip": {
                "user": "<password>"
            }
        },
        "control_topo": {
            "<node_id>": ["<node_id>", "<node_id>"]
        },
        "controller": {
            "ip": "user"
        },
        "host_to_su_pswd": {},
        "host_to_key_filename": {},
        "to_path": "~/disp_probe",
        "from_path": "."
    },
    "probe_scope": {
        "ip": ["<device_id>"]
    },
    "probe_topo": {
        "tracert": {
            "sport_begin": 49152,
            "sport_count": 32,
            "tree_probe_sport_count": 1,
            "topology_optimized": true,
            "output_subdir": ""
        }
    },
    "probe_controller": {
        "pingpong": {
            "times": 50,
            "turns": 1000
        }
    }
}
```

**示例**：

```json
{
    "deploy": {
        "default_ssh_port": 22,
        "host_to_user_pair": {
            "10.90.15.67": {"root": "<password>"},
            "10.90.15.69": {"root": "<password>"}
        },
        "control_topo": [
            "10.90.15.67",
            "10.90.15.69"
        ],
        "controller": {"10.90.15.67": ""},
        "host_to_su_pswd": {},
        "host_to_key_filename": {
            "10.90.15.67": {"root": "/root/.ssh/id_ed25519"}
        },
        "to_path": "~/xdu_test/disp_probe",
        "from_path": "."
    },
    "probe_scope": {
        "10.90.15.67": ["0", "1", "2", "3"],
        "10.90.15.69": ["4", "5", "6", "7"]
    },
    "probe_topo": {
        "tracert": {
            "sport_begin": 49152,
            "sport_count": 32,
            "tree_probe_sport_count": 1,
            "topology_optimized": true,
            "output_subdir": ""
        }
    },
    "probe_controller": {
        "pingpong": {
            "times": 50,
            "turns": 1000
        }
    }
}
```

**字段说明**：

| 字段 | 类型 | 说明 |
|------|------|------|
| `deploy.default_ssh_port` | int | 默认 SSH 端口 |
| `deploy.host_to_user_pair` | object | 主机到用户名/密码映射 |
| `deploy.control_topo` | array/object | 部署控制拓扑；为空时 dispatcher 可退化为 `host_to_user_pair` 的平铺列表 |
| `deploy.controller` | object | 控制节点 IP 到用户名的映射；用户名为空时使用该主机的默认用户 |
| `deploy.host_to_su_pswd` | object | 可选的 su 密码映射 |
| `deploy.host_to_key_filename` | object | 可选的 SSH key 路径映射 |
| `deploy.to_path` | string | 远程部署路径 |
| `deploy.from_path` | string | 本地源路径 |
| `probe_scope` | object | 探测范围，key 为 Host 管理 IP，value 为该 Host 下的 device ID 列表 |
| `probe_topo.tracert` | object | 拓扑探测端口、起始源端口、拓扑优化和输出目录配置 |
| `probe_controller.pingpong` | object | PingPong 探测次数与轮次配置 |

**注意**：`probe_scope` 是当前拓扑探测和 PingPong 探测共用的唯一范围配置。每个 Host 的取值必须是非空数组，数组元素可写为字符串或数字形式的单个 device ID；当前实现不展开 `"0-7"` 这类范围字符串，且重复 device ID 会报错。

#### 运行

```bash
# 清理残留的dev侧程序进程（Terminal0）
python3 ./dispatcher/exec_realtime_cmd.py "ps aux | grep 'rpc_host' | grep -v grep | tr ' ' '\n' | grep -E '^[0-9]+$' | tr '\n' ' ' | xargs -r kill"
# 分发编译好的dev侧程序（Terminal0）
python3 ./dispatcher/disp_file_scp.py './build/rpc_host'
# 分发配置文件，rpc_host 默认从远端 /root/disp_probe/control_json/910b2_info.json 读取
python3 ./dispatcher/disp_file_scp.py './control_json/910b2_info.json' './control_json/910b2_info.json'
# 全局拉起dev侧程序（Terminal0）
python3 ./dispatcher/exec_realtime_cmd.py -l './bin/rpc_host'

# 拉起拓扑探测（Terminal1）
./build/probe_topo -f ./control_json/910b2_info.json

# 拓扑探测结束后，拉起网络状态探测（Terminal1）
./build/probe_controller -f ./control_json/910b2_info.json
```

#### 运行结果
拓扑探测执行后将拓扑以json形式存储在./output/probe_topo_lldp.json和output/allpath.json。运行`python3 ./plot/topo_plot.py`可将json文件转换为实际的拓扑图（./output/topo_plot）。./output/topo_plot/topo.png描述了拓扑的实际组网形态；./output/topo_plot/path_matrix.png描述了dev卡之间探测获得的多路径数量。

网络状态探测执行后将网络状态信息和判决信息存储在./output/<time>/内。该文件夹内的文件说明如下:
> ```text
> ./output/<time>/
> ├── l2_status/  # Spine-Leaf层的点到点路径网络状态探测信息
> ├── metrics/  # 每秒收集每个卡的PFC、CNP收发计数器
> ├── link_lat.txt # 求解得到的Leaf-NPU间链路的时延
> ├── link_pass_rate.txt # 求解得到的Leaf-NPU间链路的通过率
> └── bad_link.txt # 判决的异常链路
> ```

运行python3 ./plot/status_plot.py --input-dir "output/<time>"，可对网络状态信息进一步绘图分析，输出在./output/<time>/status_plot/内，文件说明如下：（l1_latency.png,l1_passrate.png）
> ```text
> ./output/<time>/status_plot/
> ├── l1_latency.png,l1_passrate.png #Leaf-NPU间链路的时延和通过率信息
> ├── l2_latency_top10.png # 对于跨ToR链路的前10大时延信息
> ├── l2_passrate.png # 对于跨ToR链路的通过率信息
> └── l2_latency_top10.txt # 对于跨ToR链路的前10大时延和相应的途径路径
>```

### 3.代码文件结构

> ```text
> disp_probe-main/
> ├── CMakeLists.txt                    # 顶层 CMake 构建入口
> ├── cmake/
> │   └── ThirdParty.cmake              # 第三方依赖构建配置
> ├── control_json/
> │   └── 910b2_info.json               # 控制拓扑配置示例
> ├── src/                              ### C++ 主程序与核心功能库 ###
> │   ├── probe_controller.cpp          # 控制层主程序（拓扑、探测、异常定位）
> │   ├── probe_topo.cpp                # 拓扑发现程序
> │   ├── rpc_host.cpp                  # Host 层 RPC 服务
> │   ├── CMakeLists.txt
> │   └── util/
> │       ├── CMakeLists.txt
> │       ├── topo/                     # 拓扑建模、配置与 ranktable 解析
> │       │   ├── control_topo.h/cpp
> │       │   ├── mesh_topo.h/cpp
> │       │   ├── mesh.h/cpp
> │       │   ├── probe_config.h/cpp       # 探测参数与配置解析
> │       │   ├── ranktable_info.h/cpp     # ranktable 解析
> │       │   └── CMakeLists.txt
> │       ├── tool/                     # Host 侧探测与指标采集工具
> │       │   ├── cmd/
> │       │   │   └── get_IP.h/cpp          # 网卡 IP 获取
> │       │   ├── tracert/
> │       │   │   ├── tracert.h/cpp         # Tracert 路径探测
> │       │   │   ├── proc_res.cpp          # Tracert 结果处理工具
> │       │   │   └── makefile
> │       │   ├── hccn_pingpong/
> │       │   │   ├── hccn_pingpong.h/cpp   # HCCN PingPong 封装
> │       │   │   ├── rpc_func.h/cpp        # PingPong RPC 函数
> │       │   │   └── CMakeLists.txt
> │       │   ├── metrics_collector/
> │       │   │   └── metrics_collector.h/cpp # RNIC 指标采集
> │       │   └── CMakeLists.txt
> │       ├── helper/                   # 探测流程协调模块
> │       │   ├── probe_helper.h/cpp        # 拓扑发现、PingList 生成与求解
> │       │   └── CMakeLists.txt
> │       ├── rpc_call/                 # RPC 代理调用与信息定义
> │       │   ├── proxy_call.hpp
> │       │   ├── proxy_call_paralled.hpp  # 保留历史拼写的并行 RPC 代理
> │       │   └── rpc_info.h
> │       └── file_path/                # 工作目录与路径管理
> │           ├── workspace.h/cpp
> │           └── CMakeLists.txt
> ├── dispatcher/                       ### 批量部署与远程执行工具 ###
> │   ├── ParallelCommandExecutor.py
> │   ├── ParallelCommandRealtimeExecutor.py
> │   ├── disp_file.py
> │   ├── disp_file_scp.py
> │   ├── exec_cmd.py
> │   ├── exec_realtime_cmd.py
> │   ├── json_info.py
> │   ├── ssh_controller.py
> │   └── ssh_push_controller.py
> ├── plot/                            ### 状态与拓扑可视化 ###
> │   ├── run.sh
> │   ├── status_plot.py
> │   └── topo_plot.py
> ├── scripts/                         ### 系统及第三方依赖安装 ###
> │   ├── env_third_party.sh
> │   ├── install_euleros_prereqs.sh
> │   ├── install_system_prereqs.sh
> │   ├── install_ubuntu_prereqs.sh
> │   ├── setup_third_party.py
> │   └── setup_third_party.sh
> ├── third_party/
> │   ├── manifest.json                 # 第三方依赖清单
> │   └── python/requirements.txt       # Python 依赖
> ├── docs/                            ### RFC、用户指南与架构图 ###
> │   ├── 0001-topology-based-ccl-monitor.md
> │   ├── 用户运行v1.0.md
> │   ├── 系统环境v1.0.md
> │   └── figures/0001-topology-based-ccl-monitor-architecture.svg
> └── install.sh                       # 项目安装入口
> ```

#### 源代码交互关系

控制器`src/probe_controller.cpp`通过 `proxy_call()` / `proxy_call_paralled()` 请求 Host 进程、并且在控制器侧拿到返回值。

`util/tool/`中定义的操作函数：定义了RNIC行为，由Host进程里的 rpc_server 根据绑定关系调用。

`util/topo/`中的操作函数：定义了维护逻辑拓扑、Pinglist设计、任务下发、结果收集、分析与异常定位等功能，是控制器核心功能的实现代码。

```mermaid
flowchart LR
    subgraph controller["src/probe_controller.cpp"]
        ctrl_hccn_ip["hccn_device_ip_list_parallel()"]
        ctrl_tracert_ports["tracert_ports_multi_parallel()"]
        ctrl_set_pinglist["set_pinglist(pinglist)"]
        ctrl_get_pingpong["get_pingpong_res(pingpong_times)"]
        ctrl_reduce_pingpong["reduce_pingpong_res(raw, metric, times)"]
        ctrl_analyse["Analyse()"]
    end

    subgraph host["src/rpc_host.cpp"]
        host_hccn_ip["proxy_bind(srv, hccn_device_ip_list)"]
        host_tracert_ports["proxy_bind(srv, tracert_ports_multi_by_src_ip_with_sport_begin)"]
        host_lldp["proxy_bind(srv, hccn_lldp_mgmt_ip)"]
        host_set_pinglist["proxy_bind(srv, pinglist_insert_muti)"]
        host_pingpong_exec["proxy_bind(srv, ud_pingpong_tx_muti)"]
    end

    subgraph tool["util/tool/tracert/...<br/> &amp; util/tool/hccn_pingpong/..."]
        tool_hccn_ip["tracert.cpp::hccn_device_ip_list(device_count)"]
        tool_tracert_ports["tracert.cpp::tracert_ports_multi_by_src_ip_with_sport_begin(srcDevIp, targets, port_num, sport_begin)"]
        tool_lldp["tracert.cpp::hccn_lldp_mgmt_ip(device_id)"]
        tool_set_pinglist["rpc_func.cpp::pinglist_insert_muti(srcDevIp, targets, srcPorts, rxPorts, rxNum)"]
        tool_pingpong_exec["rpc_func.cpp::ud_pingpong_tx_muti(srcDevIp, times)"]
        tool_pingpong_exec_sub["hccn_pingpong_batch_ping(...);<br/>hccn_pingpong_to_rpc_result(...);"]
    end

    subgraph api["Api From Hcomm&amp;Hccn"]
        api_hccn_tool_ip["> hccn_tool -i &lt;devId&gt; -ip -g"]
        api_hccn_tool_tracert["> hccn_tool ... -tracert ..."]
        api_pinglist["HccnRpingInit(u32 deviceId);<br/>HccnRpingDeinit(u32 deviceId);<br/>HccnRpingAddTarget(...);"]
        api_pingpong["HccnRpingBatchPingStart(...);<br/>HccnRpingBatchPingStop(...);<br/>HccnRpingGetResult(...);<br/>HccnRpingGetPayload(...);"]
    end

    ctrl_hccn_ip --> host_hccn_ip --> tool_hccn_ip --> api_hccn_tool_ip
    ctrl_tracert_ports --> host_tracert_ports --> tool_tracert_ports --> api_hccn_tool_tracert
    ctrl_tracert_ports --> host_lldp --> tool_lldp
    ctrl_set_pinglist --> host_set_pinglist --> tool_set_pinglist --> api_pinglist
    ctrl_get_pingpong --> host_pingpong_exec --> tool_pingpong_exec --> api_pingpong
    tool_pingpong_exec -.-> tool_pingpong_exec_sub
    ctrl_get_pingpong --> ctrl_reduce_pingpong --> ctrl_analyse

    classDef operation fill:#fff,stroke:#222,color:#c99cff
    classDef subFunction fill:#f2f2f2,stroke:#999,color:#999
    class ctrl_exec_cmd,ctrl_tracert_ports,ctrl_set_pinglist,ctrl_get_pingpong,ctrl_analyse,host_exec_cmd,host_tracert_ports,host_lldp,host_set_pinglist,host_pingpong_exec,tool_exec_cmd,tool_tracert_ports,tool_lldp,tool_set_pinglist,tool_pingpong_exec,api_hccn_tool_tracert,api_pinglist,api_pingpong operation
    class tool_pingpong_exec_sub subFunction
```
（注：灰色部分为操作函数的子函数）

### 4. 接口设计

#### ControlTopo 控制拓扑管理

控制层支持从 JSON 文件路径加载网络逻辑拓扑，是探测流程的入口，包含端侧节点信息。

```cpp
// util/topo/control_topo.h, ControlTopo::ControlTopo
explicit ControlTopo(const nlohmann::json &j);
```

路由查询功能。`route_to_device()` 查找设备ID或IP，用于探测根节点到目标设备的完整路由路径。`set_controller_ip()` 设置控制层根节点 IP。`LeafList()`、`ServerTreeList()`、`ControlTreeRoot()` 以 const 引用暴露只读视图，避免外部直接改写内部拓扑状态。

```cpp
// util/topo/control_topo.h, ControlTopo
std::vector<std::string> route_to_device(const std::string &device_id_or_ip) const;
void set_controller_ip(std::string controller_ip);
const control_tree &ControlTreeRoot() const;
const std::vector<std::string> &LeafList() const;
const std::vector<control_tree> &ServerTreeList() const;
```

#### MeshTopo 物理拓扑表示

存储Tracert发现的Mesh树状结构。记录各Mesh的父子关系、链路信息。

```cpp
// util/topo/mesh_topo.h, MeshTopo::MeshTopo
MeshTopo() = default;
MeshTopo(const ControlTopo &control_topo);
MeshTopo(const nlohmann::json &j);
MeshTopo(const std::string &json_path);
MeshTopo(const std::map<std::string, Mesh, MeshComparator> &mesh_map, const std::string &root_mesh);
```

JSON序列化/反序列化。用于添加/获取Mesh、Mesh的叶子节点、获取父Mesh。

```cpp
// util/topo/mesh_topo.h, MeshTopo JSON 与拓扑查询接口
static MeshTopo from_json(const nlohmann::json &j);
static MeshTopo from_json(const std::string &json_path);
nlohmann::json to_json() const;
void to_json(const std::string &json_path);
void add_mesh(const Mesh &mesh);
Mesh &get_mesh(const std::string &mesh_name);
static std::string get_mesh_name(int level, int index);
static int parse_mesh_name(const std::string &mesh_name);
std::vector<std::string> get_leaf_kids(const Mesh &mesh) const;
std::vector<std::string> get_leaf_kids(const std::string &mesh_name) const;
void add_kid(const std::string &mesh_name, const std::string &kid_name);
std::string get_mesh_father(const std::string &mesh_name) const;
```

`mesh_map` 存储所有Mesh。`mesh_father` 记录 Mesh 父子关系。`root_mesh` 记录根节点名称。

```cpp
// util/topo/mesh_topo.h, MeshTopo
std::map<std::string, Mesh, MeshComparator> mesh_map;
std::map<std::string, std::string> mesh_father;
std::string root_mesh;
std::map<std::string, std::map<std::string, std::vector<std::vector<int>>>> tracert_res_id;
```

#### ProbeHelper 探测流程协调

核心协调器。串联拓扑发现、PingList 生成、链路测量、结果求解。

`ProbeHelper`接受五个参数：`ControlTopo` 指针、四个RPC回调函数。`hccn_device_ip_list_parallel` 批量查询 Host 上的 HCCN 设备 IP，只对应 `hccn_tool -i <devId> -ip -g`，不接收任意命令字符串。`tracert_ports_multi_parallel` 并行 Tracert。`pinglist_insert_muti_parallel` 插入 PingList。`ud_pingpong_tx_muti_parallel` 节点上批量 PingPong。当前实现中 Tracert、PingList 和 PingPong 回调均显式传入控制侧设备列表和源设备 IP 列表。

```cpp
// util/helper/probe_helper.h, ProbeHelper::ProbeHelper
using HccnDeviceIpListParallel =
    std::function<std::vector<std::vector<std::string>>(
        const std::vector<std::string> &,
        const std::vector<int> &)>;

ProbeHelper(
        ControlTopo *ct,
        HccnDeviceIpListParallel hccn_device_ip_list_parallel,
        std::function<std::vector<std::vector<std::vector<std::vector<std::string>>>>(
            const std::vector<std::string> &,
            const std::vector<std::string> &,
            const std::vector<std::vector<std::string>> &,
            const std::vector<std::vector<int>> &)> tracert_ports_multi_parallel,
        std::function<void(
            const std::vector<std::string> &,
            const std::vector<std::string> &,
            const std::vector<std::vector<std::string>> &,
            const std::vector<std::vector<int>> &,
            const std::vector<std::vector<int>> &,
            const std::vector<int> &)> pinglist_insert_muti_parallel,
        std::function<std::vector<std::vector<std::vector<uint64_t>>>(
            const std::vector<std::string> &,
            const std::vector<std::string> &,
            const std::vector<int> &)> ud_pingpong_tx_muti_parallel);
```

`probe_topo()` 执行拓扑发现。`get_pinglist()` 获取测量任务。`set_pinglist()` 下发测量任务。`get_pingpong_res()` 获取 3 级 PingPong 原始结果。`reduce_pingpong_res()` 将原始结果归约成求解使用的 2 级 float 指标矩阵。`solve_pingpong_res()` 求解链路指标。

```cpp
// util/helper/probe_helper.h, ProbeHelper 探测接口
using PingpongRawResult = std::vector<std::vector<std::vector<uint64_t>>>;
using PingpongMetricMatrix = std::vector<std::vector<float>>;
using LinkMetricVector = std::vector<float>;

enum class PingpongMetric
{
    P90Lat,
    P99Lat,
    MeanLat,
    LogPassRate,
};

void set_tracert_port_config(int tree_probe_sport_count, int fullmesh_sport_count);
MeshTopo &probe_topo_ring();
MeshTopo probe_lldp_topo(std::function<std::vector<std::string>(const std::vector<std::string> &)> lldp_mgmt_ip_parallel);
// 探测拓扑,初始化类里的所有私有变量
MeshTopo &probe_topo();
void set_mesh_topo(const MeshTopo &meshTopo);
void set_mesh_topo(const nlohmann::json &j);
void set_mesh_topo(const std::string &json_path);
void set_mesh_topo(MeshTopo &meshTopo);
// 获取pinglist:map<mesh_name, task<from, to, portnum>>
std::map<std::string, std::vector<std::tuple<std::string, std::string, int>>> &get_pinglist();
// 设置pinglist到每个节点上
void set_pinglist(const std::map<std::string, std::vector<std::tuple<std::string, std::string, int>>> &pinglist);
void set_explicit_ping_tasks(const std::vector<ExplicitPingTask> &tasks);
// 获取 PingPong 原始结果：device<task<metric_vec<uint64_t>>>，metric_vec 下标见 PingpongResult。
PingpongRawResult get_pingpong_res(int times = 1);
// 将 3 级 PingPong 原始结果归约为求解使用的 2 级指标矩阵：device<task<float>>。
PingpongMetricMatrix reduce_pingpong_res(const PingpongRawResult &pingpong_res, PingpongMetric metric, int times = 1) const;
// 求解结果使用连续 link_global_id 作为下标，范围为 [0, global_id)，value 为对应链路指标。
LinkMetricVector solve_pingpong_res(const PingpongMetricMatrix &pingpong_res, const std::map<std::string, std::vector<std::tuple<std::string, std::string, int>>> &pinglist);
```

归约规则：`P90Lat`、`P99Lat`、`MeanLat` 直接从 `metric_vec` 对应下标读取并转为 `float`；`LogPassRate` 使用 `log2(pass / times)`，将端到端通过率乘法转换为链路求解里的加法。`LinkMetricVector` 没有稀疏键，约定 `result[link_global_id]` 即该链路的求解值，`link_global_id` 连续分配在 `[0, global_id)`。

#### Device 探测逻辑

Host层是端侧探测执行层。Host监听RPC请求，执行探测命令并上传结果。

完整任务链为：启动 `rpc_host` 服务监听 -> 接收控制层下发的 HCCN IP / Tracert / LLDP / PingList / PingPong / RNIC metrics counter 任务 -> 调用具体 hccnRping 接口或 `hccn_tool` 子命令执行探测 -> 返回探测结果。

```cpp
// util/tool/tracert/tracert.h
std::vector<std::vector<std::vector<std::string>>> tracert_ports_multi_by_src_ip_with_sport_begin(
    std::string srcDevIp,
    std::vector<std::string> targets,
    std::vector<int> port_num,
    int sport_begin);
std::vector<std::string> hccn_device_ip_list(int device_count);
std::string hccn_lldp_mgmt_ip(std::string device_id);

// util/tool/hccn_pingpong/rpc_func.h
int pinglist_insert_muti(
    std::string src_devIp,
    std::vector<std::string> target_devIp_list,
    std::vector<int> src_hccn_ports,
    std::vector<int> src_hccn_ports_rx,
    int rx_num);
std::vector<std::vector<uint64_t>> ud_pingpong_tx_muti(std::string src_devIp, int times);
```

#### 主动探测获取的数据结构

`Host层`主要通过 RPC 函数签名中的 C++ 容器传递探测数据。当前 PingPong 结果使用 `uint64_t` 矩阵返回，指标枚举定义如下。

```cpp
// util/tool/hccn_pingpong/rpc_func.h
enum PingpongResult
{
    P90Lat = 0,
    P99Lat = 1,
    Mean = 2,
    Pass = 3,
    Size = 4
};
static const int PingPongInvalidResult = 10000;
```

---



### 6. 关键逻辑

#### 最小开销探测

探测计划不能简单增加probe数量，需要确保求解过程中链路可分辨。控制层用少量路径测量恢复可用的拓扑骨架，这一点区别于全量探测。随后只在已经识别出的局部拓扑展开完整探测。

方案采用如下探测策略：

1. **拓扑发现阶段**`gen_topo()`：先对相邻节点进行少量 Tracert 探测，识别网络层级和Mesh拓扑结构。
2. **Mesh 内全网格探测**`mesh_full_trace()`：在每个识别出的 Mesh 区域内部，对其叶子节点进行全网格探测，以获取链路信息。
3. **PingList 生成**`gen_pinglist()`：基于识别出的拓扑，只在必要的链路上生成探测任务，大幅减少探测。

#### 故障链路定位

分析器基于路径结果反推链路（网络中直连的两个设备之间的链路）延迟/丢包。输入是路径级测量值，对于L1链路，通过`solve_equation()`使用Eigen的`BDCSVD`计算L1链路级测量值；对于L2链路是输出扣除L1链路的Pair级别的测量值。

对于能定位到具体链路的部分（L1链路），我们使用连续三个周期时延均大于平均同层时延+3倍同层时延标准差（3sigma）作为异常链路；对于不能定位到具体链路的部分（L2链路），我们输出Top10最大时延对，统计最有可能出现拥塞的通信pair。

## 兼容性考虑

- 是否影响向后兼容？

  不影响，作为独立监控工具使用，依赖hccn_rping基本通信接口。

- 是否需要特性开关？

  可添加。

- 灰度发布策略是什么？

  先在小规模集群测试，确认无问题后，再作为实验特性发布。



## 测试方案

基于昇腾环境，在如下两个测试例下运行功能测试。

测试1：`拓扑探测功能`，基于ranktable文件识别通信域中的各个节点，识别网络后导出拓扑信息文件。

测试2：`链路降级定位`，输出网络中L1、L2的链路时延。通过hccn_tool的rate_limit设置某卡速率为10Gbps，运行AllReduce，可发现该链路时延显著高于其他节点，bad_links.txt也输出了该异常链路结果。

```text
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 147.999985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 154.499985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 172.499985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 171.625000; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 160.749985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 147.000000; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 150.499985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 150.999985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 151.375000; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 149.375000; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 145.749985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 151.250000; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 151.249985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 149.750000; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 146.874985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 143.499985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 151.875000; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 150.000000; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 149.374985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 148.999985; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 149.000000; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 149.875000; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 152.250000; pass rate: 1.000000; 
[Warning] abnormal link: [29.182.59.233-26.185.17.162] latency: 149.625000; pass rate: 1.000000; 
```

## 风险评估

1. 昇腾NPU集群traffic_tc/dscp的设置只对源设备生效，目的端返回时的TC/dscp和src_port无法修改（为0），可能产生异常丢包以及时延无法正确侧测量。后续计划在Issue261[https://gitcode.com/cann/hcomm/issues/261]中添加修改。


2. 第三方库依赖:Eigen，RPC等开源仓库，均在third_party/manifest.json里说明。


## 替代方案

描述考虑过的其他方案及其优缺点。
现有方案（1）R-pingmesh依赖eBPF向交换机跟数据流五元组相同的Traceroute包，但获取五元组需要在RDMA创建QP接口处陷入内核态，从而获取数据包五元组信息。如果hccp实现roce包修改为用户态实现，将无法实现数据包五元组信息的获取。（2）NetBouncer需要发送IP-in-IP包，不适用于RoCE网络。（3）RDMA Pingmesh在不同的探测节点间均添加过多的探测对，每轮的探测周期过长。


## 开放问题

1.昇腾NPU集群traffic_tc/dscp的设置只对源设备生效，目的端返回时的TC/dscp无法修改（为0），目前已经向昇腾社区提交issue261来修改。

## 评审记录

评审过程在PR评论区进行，详细评审意见请参阅对应的PR评论。
