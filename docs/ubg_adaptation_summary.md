# UBG 协议适配总结（抽象基类方案）

## 基本信息

| 项目 | 内容 |
|------|------|
| 分支 | `ubg-abstract-base`（基于 `ubg-minimal-v3`） |
| 基础分支 | `ubg-minimal-v3` @ `ee489591 feat: UBG协议适配（最小修改方案）` |
| PR | https://gitcode.com/cann/hcomm/merge_requests/2612 |
| 策略 | 抽象基类——UBOE 和 UBG 平级继承公共基类，不做 UBG 继承 UBOE |

## 设计策略

**核心原则**：UBOE 和 UBG 平级继承公共基类，UBG 不继承 UBOE。

**理由**：UBG 继承 UBOE 在语义上不合理——两者是不同的协议，差异大于共性（状态机、地址获取、bitmap 均不同）。

**继承关系**：
```
Connection层:
  DevUbConnection ← DevUbUboeConnection (override GetTpAttrBitmap/IsImportJettyProtocolAllowed/NeedsTpAttrSetup)
  DevUbConnection ← DevUbUbgConnection  (override GetTpAttrBitmap/IsImportJettyProtocolAllowed/NeedsTpAttrSetup)

Channel层:
  AicpuTsUbChannel ← AicpuTsUboeChannel (override BuildConnection/GetStatus/GetFinishMsg/GetModuleName)
  AicpuTsUbChannel ← AicpuTsUbgChannel  (override Init/BuildConnection/GetStatus/GetFinishMsg/GetModuleName)

Endpoint层:
  UbEndpoint ← UboeEndpoint (override Init: IP→EID→GetByIp)
  UbEndpoint ← UbgEndpoint  (override Init: EID→GetByIp)
```

## UBG vs UBOE 关键差异

### 1. 地址获取方式

| | UBOE | UBG |
|---|------|------|
| 上游给的是 | IP 地址 | EID（16字节） |
| 转换流程 | IP → `UboeIpv4ToEid` → EID → `GetByIp` | EID → `CommAddrToIpAddress` → IpAddress(family=AF_INET6) → `GetByIp` |
| IpAddress.family | AF_INET | AF_INET6 |
| ctxHandle_ 获取 | `GetByIp(devPhyId, eidAddr)` | `GetByIp(devPhyId, eidAddr)` （同接口，地址内容不同） |

### 2. 通道状态机

| UBOE 状态 | UBG 对应 |
|-----------|----------|
| SEND_EID / RECV_EID | **跳过**（UBG 上游已给 EID，无需交换） |
| PROCESS_EID_DATA | **跳过** |
| BUILD_CONN → CONNECTED → ... | 从 BUILD_CONN 开始，使用独立 `UbgStatus` 枚举 |

### 3. Finish 消息

- UBOE：`FINISH_MSG = "Uboe Comm Pipe ready!"`
- UBG：`UBG_FINISH_MSG = "Ubg Comm Pipe ready!"`

通过基类 `GetFinishMsg()` 纯虚函数区分。

### 4. TpAttr Bitmap

| 位 | UBOE | UBG |
|----|------|-----|
| SMA 位 | 有 | **无** |
| DMA 位 | 有 | **无** |
| 其他位 | 全置 | 全置 |

实现方式：通过 `GetTpAttrBitmap()` 虚函数，`DevUbUboeConnection` 返回 `TP_ATTR_BITMAP_UBOE`，`DevUbUbgConnection` 返回 `TP_ATTR_BITMAP_UBG`。

### 5. BuildConnection

- UBOE：需两组地址（EID + IPv4）
- UBG：只需一组地址（EID 作 SIP/DIP）

### 6. ImportRmtDto

- UBOE：GET 再 SET（`NeedsTpAttrSetup()` 返回 true）
- UBG：GET 再 SET（`NeedsTpAttrSetup()` 返回 true）
- 通过 `NeedsTpAttrSetup()` 虚函数统一处理

### 7. ImportJetty 协议白名单

- UBOE：CTP/TP/UBOE（`IsImportJettyProtocolAllowed()` 返回 true）
- UBG：也返回 true（UBG 的 `tpProtocol=UBG` 通过 `jettyImportCfg.protocol = tpProtocol` 传递给底层）

## 文件变更清单

### 新增文件（6个）

| 文件 | 说明 |
|------|------|
| `aicpu_ts_ub_channel.h` | UB 通道基类头文件，包含所有共用方法 |
| `aicpu_ts_ub_channel.cc` | UB 通道基类实现，从 AicpuTsUboeChannel 上移的共用逻辑 |
| `ub_endpoint.h` | UB 端点基类头文件，包含 MemReg 系列共用方法 |
| `ub_endpoint.cc` | UB 端点基类实现，从 UboeEndpoint 上移的共用逻辑 |
| `dev_ub_connection.h` 新增部分 | 3个虚函数 `GetTpAttrBitmap/IsImportJettyProtocolAllowed/NeedsTpAttrSetup` + 子类 override |
| `dev_ub_connection.cc` 新增部分 | `DevUbUbgConnection` 加 qos 参数; 基类方法改为调用虚函数 |

### 重构文件（4个）

| 文件 | 变更说明 |
|------|---------|
| `aicpu_ts_uboe_channel.h` | 继承改为 `AicpuTsUbChannel`; 删除共用成员和方法; 保留 UBOE 专有状态机/EID交换 |
| `aicpu_ts_uboe_channel.cc` | 只保留 UBOE 专有方法（BuildConnection/EidPack/SendEidData/RecvEidData/ProcessUboeState等） |
| `aicpu_ts_ubg_channel.h` | 继承改为 `AicpuTsUbChannel`; 删除 `AicpuTsUboeChannel` 依赖 |
| `aicpu_ts_ubg_channel.cc` | 继承改为 `AicpuTsUbChannel`; BuildConnection 使用 `DevUbUbgConnection` 加 qos |
| `uboe_endpoint.h` | 继承改为 `UbEndpoint`; 删除共用方法（MemReg/ServerSocket） |
| `uboe_endpoint.cc` | 只保留 `Init()`（IP→EID→GetByIp） |
| `ubg_endpoint.h` | 继承改为 `UbEndpoint`; 删除 `UboeEndpoint` 依赖 |
| `ubg_endpoint.cc` | 只保留 `Init()`（EID→GetByIp） |

### 修改文件（沿用 ubg-minimal-v3）

| 文件 | 变更说明 |
|------|---------|
| `hcomm_res_defs.h` | `COMM_PROTOCOL_UBG = 9`, `COMM_ADDR_TYPE_EID = 3` |
| `orion_adapter_hccp.h` | `TpProtocol::UBG` 枚举值 |
| `channel.h` | `HcommChannelKind::AICPU_TS_UBG = 9U` |
| `channel.cc` | UBG 通道工厂 |
| `channel_process.cc` | UBG H2DResPack / LaunchChannelKernel 适配 |
| `endpoint.cc` | UBG 端点工厂 + `IsSupported` 加 UBG |
| `orion_adpt_utils.cc` | `CommProtocolToLinkProtocol` 加 UBG → `LinkProtocol::UBG` |
| `hcomm_c_adpt.cc` | UBG endpoint create 允许 |
| `coll_comm_res_c_adpt.cc` | UBG case break; ProtocolToString 加 UBG |
| `my_rank.cc` | UBG protocol string |
| `rma_conn_manager.cc` | UBG 用 `DevUbUbgConnection` 加 qos 参数 |
| `port.h` | `TpProtocol::UBG` port type |
| `topo_common_types.h` / `rank_graph.cc` / `edge_info.cc` | UBG topo 适配 |
| `prim_rules.cc` | UBG 规则 |
| CMakeLists (通道+端点+UT) | 加 `aicpu_ts_ub_channel.cc`、`ub_endpoint.cc` |

### 文档变更

| 文件 | 变更说明 |
|------|---------|
| `CommProtocol.md` | 新增 `COMM_PROTOCOL_UBG = 9` |
| `CommAddrType.md` | `COMM_ADDR_TYPE_EID = 3` 已存在，无需改动 |
| `CommAddr.md` | `eid[16]` 字段已存在，无需改动 |
| `EndpointDesc.md` | 无需改动（protocol 和 commAddr 已支持） |
| `HcommEndpointCreate.md` | DEVICE 侧支持的 protocol 加 UBG |
| `HcommChannelCreate.md` | 支持的通信协议加 UBG |

## 下游接口约定

| 字段 | 值 |
|------|-----|
| protocol | 9 (`COMM_PROTOCOL_UBG`) |
| commAddr.type | 3 (`COMM_ADDR_TYPE_EID`) |
| commAddr.eid[16] | scaleout 口 EID |
| 内存注册 | 同 UBOE (`COMM_MEM_TYPE_DEVICE`) |
| 内存注册流程 | 继承 `UbEndpoint::RegisterMemory` → `UbRegedMemMgr::RegisterMemory` → `LocalUbRmaBuffer(rdmaHandle_)` → URMA 注册获得 rkey/lkey |

## 上游调用流程

```
EndpointCreate → MemReg → ChannelCreate → 通信 → ChannelDestroy → MemUnreg → EndpointDestroy
```

## 关键设计决策

| # | 决策 | 原因 |
|---|------|------|
| 1 | UBOE/UBG 平级继承基类 | 两者是不同协议，UBG 继承 UBOE 语义不合理 |
| 2 | `AicpuTsUbChannel` 基类 | 所有共用逻辑上移，UBOE/UBG 只保留专有差异 |
| 3 | `UbEndpoint` 基类 | MemReg 系列共用逻辑上移 |
| 4 | `GetTpAttrBitmap()` 虚函数 | 消除 `SetTpAttrAsync` 中的 tpProtocol 条件分支 |
| 5 | `IsImportJettyProtocolAllowed()` 虚函数 | 消除 `ImportJetty` 中的协议白名单硬编码 |
| 6 | `NeedsTpAttrSetup()` 虑函数 | 消除 `ImportRmtDto`/`GetTimeOut` 中的 UBOE||UBG 条件分支 |
| 7 | `GetFinishMsg()` / `GetModuleName()` 纯虚函数 | 消除 UBG H2DResPack 中 module name 显示 "Uboe" 的问题 |
| 8 | `DevUbUbgConnection` 加 qos 参数 | 与 upstream 新增的 qos 参数保持一致 |
| 9 | UBG 跳过 socket EID 交换 | 地址已是 EID，无需交换 |

## 未完成项

| 项目 | 状态 |
|------|------|
| WSL 构建验证 | 需用户在 WSL 终端执行 |
| 性能采集 | 待构建通过后上板验证 |
