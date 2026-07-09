---
name: generate-topo-json
description: 根据芯片类型和机型参数，生成 server/pod 内的 topo.json 拓扑文件 — 描述 server/pod 内所有 NPU 设备的连接关系
---

# generate-topo-json

此技能用于根据芯片类型和机型参数，生成 server/pod 粒度的 topo.json 拓扑文件。topo.json 描述了一个 server/pod 内所有 NPU 设备之间的网络连接关系。

## 路径说明

> **重要**：本 Skill 中所有路径约定如下：
> - **脚本目录**：`~/.config/opencode/skills/hccl-network-skills/generate-cluster-json/scripts/`
> - **References 目录**：`~/.config/opencode/skills/hccl-network-skills/generate-cluster-json/references/`
> - **Skill 基础目录**：`~/.config/opencode/skills/hccl-network-skills/generate-cluster-json/`
> - **项目根目录**：`/home/teamserver/workspace/code/HCCL_NETWORK`

## 工具脚本 

技能目录包含以下标准化工具脚本，用于简化操作流程：

| 脚本名称 | 用途 | 说明 |
|---------|------|------|
| `allocate_eid.sh` | 分配EID | 按照IP地址分配规则，统一分配所有host和device port的EID信息，并修改每个server/pod的rootinfo.json文件 |
| `generate_cluster_topo.sh` | 生成集群拓扑 | 根据用户输入的集群拓扑配置文件，生成对应集群组网的一系列描述文件 |

**脚本使用方法**：
```bash
bash ~/.config/opencode/skills/hccl-network-skills/generate-cluster-json/scripts/<脚本名>.sh [参数]
```

## Usage

当用户请求以下操作时触发此技能：
- **生成topo {芯片类型} {机型}** - 例如"生成topo 950 0+8"
- **生成topo.json {参数}** - 例如"生成topo.json Ascend950 HF"
- **创建server拓扑 {参数}** - 例如"创建server拓扑 910D UBX"

**触发示例**：
- "生成topo 950 0+8"
- "生成topo.json Ascend950 HF机型"
- "帮我生成一个910D的server拓扑文件"

## ⚡ 全自动执行模式

**核心原则**：此技能设计为**完全自动化执行**，从开始到结束**不需要任何用户干预或确认**。

### 自动化执行要求

1. **禁止中途询问用户**
   - 不要询问"是否继续？"
   - 不要询问"是否确认生成？"
   - 直接按照流程执行到底

2. **自动处理错误**
   - 如果某个步骤失败，尝试自动恢复或跳过
   - 只在无法继续时才报告错误

3. **批量执行命令**
   - 当多个命令相互独立时，可以在同一个响应中并行执行
   - 减少交互轮次，提高效率

## 前置条件

1. 项目根目录 `/home/teamserver/workspace/code/HCCL_NETWORK` 存在
2. `topo_bank/server_topo_bank/` 目录下有对应的芯片机型拓扑模板
3. `device_specification/` 目录下有对应的芯片规格文件

## Steps

### 0. 解析用户输入

从用户提供的参数中提取：
- **芯片类型**：如 `910B`、`910C`、`910D`、`950`（Ascend950系列）
- **机型/拓扑类型**：如 `0+8`（标准）、`HF`、`UBX`、`2+6`（POD形态）
- **输出路径**（可选）：默认为当前目录

**芯片类型与机型映射**：

| 芯片系列 | Server形态 | POD形态 |
|---------|-----------|---------|
| Ascend950 | 标准0+8拓扑、HF、UBX | 标准2+6拓扑 |
| Ascend960 | 标准机型拓扑 | 标准机型拓扑 |

**自动化要求**：直接解析，不要询问用户确认。

### 1. 查询已有拓扑库

使用标准化脚本查询已有拓扑配置：

```bash
bash ~/.config/opencode/skills/hccl-network-skills/generate-topo-json/scripts/list_topo_bank.sh
```

**脚本功能**：
- 扫描 `topo_bank/server_topo_bank/` 目录
- 列出所有可用的 server/pod 拓扑配置
- 显示每种配置的芯片类型、机型、NPU数量等信息

### 2. 判断生成策略

根据用户需求选择生成策略：

#### 2.1 使用已有拓扑模板

如果 `topo_bank/server_topo_bank/` 中已存在对应芯片和机型的拓扑模板，直接复用：

```bash
# 查看已有模板
ls /home/teamserver/workspace/code/HCCL_NETWORK/topo_bank/server_topo_bank/
```

**已有模板列表**：
- `ascend950_server_0_add_8` — Ascend950 标准0+8拓扑
- `ascend950_server_hf` — Ascend950 HF机型
- `ascend950_server_ubx` — Ascend950 UBX机型
- `ascend950_pod_2_add_6` — Ascend950 POD 2+6拓扑

#### 2.2 根据芯片规格自定义生成

如果已有模板不满足需求，根据 `device_specification/` 中的芯片规格文件自定义生成。

**芯片规格文件**：
- `device_specification/910B.yaml`
- `device_specification/910C.yaml`
- `device_specification/910D_A5.yaml`

### 3. 读取芯片规格和参考模板

并行读取相关文件：

```bash
# 读取芯片规格
cat /home/teamserver/workspace/code/HCCL_NETWORK/device_specification/{芯片类型}.yaml

# 读取已有模板（如果存在）
cat /home/teamserver/workspace/code/HCCL_NETWORK/topo_bank/server_topo_bank/{模板名}/{模板名}_topo.json
```

### 4. 生成 topo.json

#### 4.1 topo.json 文件结构

topo.json 描述了一个 server 内所有设备的连接关系，核心字段：

```json
{
  "version": "2.0",
  "hardware_type": "Atlas 850",
  "peer_list": [
    {"local_id": 0},
    {"local_id": 1},
    ...
  ],
  "edge_count": 28,
  "edge_list": [
    {
      "net_layer": 0,
      "link_type": "PEER2PEER",
      "topo_type": "1DMESH",
      "topo_instance_id": 0,
      "topo_attr": "",
      "local_a": 0,
      "local_a_ports": ["1/7"],
      "local_b": 1,
      "local_b_ports": ["1/7"],
      "protocols": ["UB_CTP", "UB_MEM"],
      "position": "DEVICE"
    },
    ...
  ]
}
```

#### 4.2 关键字段说明

| 字段 | 说明 | 可能值 |
|------|------|--------|
| `net_layer` | 网络层级 | `0`(设备间直连)、`1`(出框网络)、`2`(超节点间)、`3`(d2h) |
| `link_type` | 链路类型 | `PEER2PEER`(直连)、`PEER2NET`(通过网络面) |
| `topo_type` | 拓扑类型 | `1DMESH`、`CLOS`、`2DMESH` |
| `topo_instance_id` | 拓扑实例ID | 整数，同一拓扑实例内ID相同 |
| `local_a` / `local_b` | 连接两端的设备 local_id | 0-7（8卡场景） |
| `local_a_ports` / `local_b_ports` | 连接两端的端口列表 | 如 `["1/7"]`、`["0/1","0/2",...]` |
| `protocols` | 支持的协议列表 | `UB_CTP`、`UB_MEM`、`UB_TP`、`ROCE` |
| `position` | 网卡位置 | `DEVICE`、`HOST` |

#### 4.3 不同机型的拓扑生成规则

**标准0+8拓扑**：
- NPU数量：8
- Layer0：1DMESH拓扑，PEER2PEER链路，使用 die1 端口
- Layer1：CLOS拓扑，PEER2NET链路，使用 die0 端口（出框）
- Layer2：CLOS拓扑，PEER2NET链路（超节点间）
- Layer3：d2h连接，HOST侧ROCE协议

**HF机型**：
- NPU数量：8
- Layer0：FullMesh拓扑，PEER2PEER链路
- Layer1：CLOS拓扑，PEER2NET链路

**UBX机型**：
- NPU数量：8
- Layer0：CLOS + 1DMESH混合拓扑
- Layer1：CLOS拓扑，PEER2NET链路

**POD 2+6拓扑**：
- NPU数量：6（2+6 POD形态）
- Layer0：2D-FullMesh拓扑
- Layer1：CLOS拓扑

#### 4.4 端口分配规则

根据芯片规格文件中的 `port_list` 确定端口分配：
- `die_id/port_idx` 格式：如 `0/0` 表示 die0 的 port0
- Layer0（设备间直连）：使用 die1 端口（如 `1/1` ~ `1/7`）
- Layer1（出框网络）：使用 die0 端口（如 `0/1` ~ `0/8`）
- Layer3（d2h）：使用 `d2h` 端口

### 5. 校验生成的 topo.json

使用标准化脚本校验生成的文件：

```bash
bash ~/.config/opencode/skills/hccl-network-skills/generate-topo-json/scripts/validate_topo.sh {topo.json路径}
```

**校验内容**：
- JSON 格式合法性
- 必填字段完整性（version、peer_list、edge_list）
- peer_list 中 local_id 连续且不重复
- edge_list 中 local_a/local_b 在 peer_list 范围内
- 端口格式合法性（die_id/port_idx 或 d2h）
- 链路类型与网络层级的一致性

### 6. 输出结果

将生成的 topo.json 保存到指定路径（默认当前目录）。

**文件命名规范**：`{芯片类型}_{机型}_topo.json`

**示例**：`ascend950_0_8_topo.json`

**完成报告**包含：
- 生成的文件路径
- 拓扑概要（NPU数量、链路数量、各层级链路统计）
- 校验结果

## 执行流程图

```
开始
  │
  ▼
解析用户输入（芯片类型 + 机型） ─────────┐
  │                                      │
  ▼                                      │
查询已有拓扑库 (list_topo_bank.sh) ──────┤
  │                                      │
  ▼                                      │
判断生成策略 ────────────────────────────┤ ── 全部自动执行
  ├─ 已有模板 → 复用模板                 │
  ├─ 无模板 → 根据芯片规格自定义生成     │
  │                                      │
  ▼                                      │
读取芯片规格 + 参考模板 ──────────────── │
  │                                      │
  ▼                                      │
生成 topo.json ───────────────────────── │
  │                                      │
  ▼                                      │
校验 topo.json (validate_topo.sh) ───────┤
  │                                      │
  ▼                                      │
输出结果 ────────────────────────────────┤
  │                                      │
  ▼                                      │
完成 ──────────────────────────────────── ┘
```

## 配置信息

| 配置项 | 默认值 |
|--------|--------|
| 项目根目录 | `/home/teamserver/workspace/code/HCCL_NETWORK` |
| 拓扑模板库 | `topo_bank/server_topo_bank/` |
| 芯片规格目录 | `device_specification/` |
| 输出目录 | 当前目录 |

## 错误处理

### 脚本自动处理的错误

1. **芯片类型不支持** → 列出支持的芯片类型列表
2. **机型不支持** → 列出支持的机型列表
3. **芯片规格文件不存在** → 提示用户先创建芯片规格文件
4. **JSON 格式错误** → 自动修复常见格式问题

### 手动处理的错误

1. **端口分配冲突** → 检查芯片规格文件中的 port_list
2. **链路逻辑错误** → 检查拓扑生成规则是否正确

## 常见问题

### Q: 如何添加新的芯片类型？

1. 在 `device_specification/` 下创建新的芯片规格 YAML 文件
2. 在 `topo_bank/server_topo_bank/` 下创建对应的拓扑模板目录
3. 在 SKILL.md 中更新芯片类型与机型映射表

### Q: 如何自定义拓扑类型？

当前支持 1DMESH、CLOS、2D-FullMesh、CLOS+1DMESH 等拓扑类型。如需自定义：
1. 在芯片规格文件中定义新的拓扑类型
2. 在生成规则中添加对应的端口分配和链路生成逻辑
