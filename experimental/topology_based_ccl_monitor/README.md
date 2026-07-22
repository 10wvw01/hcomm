# Topology based CCL Monitor
本工具面向 RoCE 无损集群的通信亚健康监测。通过拓扑发现生成低开销探测任务，结合 HCCN PingPong 时延/通过率与 RNIC PFC、CNP 计数器，输出 L1 接入链路、L2 跨域路径指标及异常链路候选，适用于训练前网络检查和训练期间持续巡检。

![系统架构](docs/figures/0001-architecture_diagram.svg)

## 主要能力

- 基于 Tracert 和 LLDP 发现 Device、Host、ToR/Leaf 及跨域拓扑。
- 采用分层分域、环形路径集合降低大规模集群探测开销。
- 采集 P90/P99/Mean 时延、通过率及 PFC/CNP 计数器。
- 求解 L1 链路指标，生成 L2 路径指标和异常候选。
- 支持拓扑图、链路状态图及原始 JSON/TXT/CSV 结果输出。

系统由两部分组成：控制节点运行 `probe_topo`、`probe_controller` 和部署脚本；各目标 Host 运行 `rpc_host`，负责调用 HCCN 接口完成 NPU 侧探测。

## 环境与构建

运行环境需要提供匹配版本的 Ascend CANN/HCCL/ACL，并支持 Ubuntu 或 EulerOS/openEuler。首先设置安装路径：

```bash
export THIRDLIB_ROOT=/usr/local/third_lib
export ASCEND_HOME_PATH=/usr/local/Ascend
export ASCEND_CANN_PATH=/usr/local/Ascend/ascend-toolkit/latest/aarch64-linux
```

安装系统依赖（二选一）和第三方库：

```bash
# Ubuntu
sudo ./install.sh --install-system-packages --system ubuntu

# EulerOS/openEuler
sudo ./install.sh --install-system-packages --system euleros

sudo -E ./install.sh --prefix "$THIRDLIB_ROOT" --jobs "$(nproc)" --strict-prereq
```

编译项目：

```bash
source "$THIRDLIB_ROOT/share/disp_probe/third_party/env.sh"

cmake -S . -B build \
  -DTHIRDLIB_ROOT="$THIRDLIB_ROOT" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

主要产物为 `build/rpc_host`、`build/probe_topo` 和 `build/probe_controller`。

## 配置

运行前编辑 `control_json/910b2_info.json`，重点配置：

- `deploy`：SSH 用户、认证信息、控制节点、部署目标和远端路径。
- `probe_scope`：Host 管理 IP 与该 Host 参与探测的 Device ID 列表。
- `probe_topo.tracert`：源端口范围、拓扑优化和 L2 路径发现选项。
- `probe_controller.pingpong`：采样次数、轮次、Payload 长度和发送间隔。

同一份配置文件需要分发到所有目标 Host。配置格式和字段约束见 [RFC 配置说明](docs/rfc.md#42-配置文件)。

## 快速运行

以下命令在项目根目录执行。Terminal 0 用于远程部署和启动 Host 服务，Terminal 1 用于拓扑发现与持续监测。

```bash
# Terminal 0：清理远端残留进程
python3 ./dispatcher/exec_realtime_cmd.py "ps aux | grep 'rpc_host' | grep -v grep | tr ' ' '\n' | grep -E '^[0-9]+$' | tr '\n' ' ' | xargs -r kill"

# 分发程序和配置
python3 ./dispatcher/disp_file_scp.py './build/rpc_host' './bin/rpc_host'
python3 ./dispatcher/disp_file_scp.py \
  './control_json/910b2_info.json' './control_json/910b2_info.json'

# 在目标 Host 启动服务
python3 ./dispatcher/exec_realtime_cmd.py -l \
  './bin/rpc_host -f ./control_json/910b2_info.json'
```

新开终端后，重新设置“环境与构建”中的变量并加载 `env.sh`，再执行：

```bash
# Terminal 1：发现并保存网络拓扑
./build/probe_topo -f ./control_json/910b2_info.json

# 持续执行 PingPong、指标求解和异常分析
./build/probe_controller -f ./control_json/910b2_info.json
```

`probe_controller` 常用选项：

| 选项 | 作用 |
| --- | --- |
| `--print-pingpong-plan` | 仅打印探测计划，不执行探测 |
| `--l1-only` | 仅探测和求解 L1，关闭 L2 输出 |
| `--no-metrics` | 关闭 PFC/CNP 计数器采集 |

## 输出与可视化

拓扑发现结果位于 `output/`，主要包括 `probe_topo.json`、`probe_topo_lldp.json`、`allpath.json`，开启 L2 路径发现时还会生成 `l2_fullmesh_path.json`。

持续监测结果位于 `output/<时间>/`：

- `link_lat.txt`、`link_pass_rate.txt`：L1 链路时延和通过率。
- `l2_status/`：L2 路径时延和通过率。
- `metrics/`：PFC/CNP 计数器。
- `bad_link.txt`：异常链路候选。

生成拓扑图和最近一次监测状态图：

```bash
python3 ./plot/topo_plot.py
python3 ./plot/status_plot.py
```

也可以指定监测结果目录：

```bash
python3 ./plot/status_plot.py --input-dir "output/<时间>"
```

## 详细文档

- [方案设计与接口契约](docs/rfc.md)
- [用户运行手册](docs/用户运行v1.0.md)
- [系统环境与构建](docs/系统环境v1.0.md)
