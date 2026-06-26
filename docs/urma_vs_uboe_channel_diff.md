# AicpuTsUrmaChannel vs AicpuTsUboeChannel 差异分析

> 基于 `HcommChannelCreate` 流程，对比 `aicpu_ts_urma_channel.cc` 与 `aicpu_ts_uboe_channel.cc` 的实现差异。

---

## 总体调用链

```
HcommChannelCreate (hcomm_c_adpt.cc:437)
  -> CreateChannelsLoop          // 构造 Channel 对象 + Init()
    -> Channel::CreateChannel    // 工厂按 protocol 分发
       |- COMM_PROTOCOL_UBOE        -> AicpuTsUboeChannel
       |- COMM_PROTOCOL_UBC_CTP/TP  -> AicpuTsUrmaChannel
    -> Init()                     // 各自实现
  -> ConnectChannels             // 循环调用 GetStatus() 直到 READY/超时
  -> SaveChannels
```

核心差异在于：**UrmaChannel 把建链封装在 `UbMemTransport` 里同步完成；UboeChannel 没有 `UbMemTransport`，自己实现了一套基于 socket 的状态机逐步完成建链。**

---

## 1. Init() 差异

| 步骤 | UrmaChannel (`:245`) | UboeChannel (`:240`) |
|------|---------------------|---------------------|
| ParseInputParam | YES | YES |
| StartListen | YES `HcommEndpointStartListen` | NO |
| BuildSocket | YES 支持 role/port/自动模式 | YES 仅固定 SERVER:60001 |
| BuildAttr | YES 设置 `attr_` | NO (不需要) |
| **BuildConnection** | YES **Init 中同步创建** | NO **Init 中不调用** |
| BuildNotify | YES | YES |
| BuildBuffer | YES | YES + 额外 `FillTagVec` |
| **BuildUbMemTransport** | YES **创建 UbMemTransport** | NO **无此步骤** |

**关键点**：UboeChannel 的 `Init()` 只做了 Socket + Notify + Buffer，连接和传输层构建被推迟到 `GetStatus()` 状态机中。

---

## 2. GetStatus() 差异 — 这是最核心的差异

### UrmaChannel (`:280`) — 被动查询

```cpp
ChannelStatus GetStatus() {
    out = TransportStatusToChannelStatus(memTransport_->GetStatus());
    // READY 后 PutSocket
}
```

建链由 `UbMemTransport` 内部异步完成，`GetStatus()` 仅查询。

### UboeChannel (`:680`) — 主动驱动状态机

```cpp
ChannelStatus GetStatus() {
    if (!IsSocketReady()) return;
    ProcessUboeState();  // 每次调用推进一步状态
}
```

完整状态机流转 (`:631`)：

```
INIT -> SEND_EID -> RECV_EID -> PROCESS_EID_DATA -> BUILD_CONN
  -> SEND_SIZE -> RECV_SIZE -> SEND_DATA/RECV_DATA -> PROCESS_DATA
  -> SEND_FIN -> RECV_FIN -> SET_READY -> READY
```

每个状态对应一个手动 socket 操作：

| 状态 | 动作 |
|------|------|
| SEND_EID / RECV_EID | 交换 EID 地址 (`EidPack` -> `SendEidData` / `RecvEidData` -> `RmtEidUnpackProc`) |
| BUILD_CONN | 调用 `BuildConnection()` 创建 `DevUbUboeConnection` |
| SEND_SIZE / RECV_SIZE | 交换序列化数据包大小 |
| SEND_DATA / RECV_DATA | 交换序列化资源 (notify/buffer/conn) |
| PROCESS_DATA | 反序列化远端资源 (`RmtBufferVecUnpackProc`, `ConnVecUnpackProc`) + 导入连接 |
| SEND_FIN / RECV_FIN | 握手确认 |

**UrmaChannel 的这些操作全部封装在 `UbMemTransport` 内部，对 Channel 透明。**

---

## 3. BuildConnection 差异

| | UrmaChannel (`:103`) | UboeChannel (`:102`) |
|--|---------------------|---------------------|
| 连接类型 | `DevUbTpConnection` 或 `DevUbCtpConnection` (按 protocol) | `DevUbUboeConnection` |
| 地址来源 | `commAddr` -> `IpAddress` | `locAddr_` / `rmtAddr_` (EID 交换得到) |
| 额外参数 | 无 | `HrtUbJfcMode::STARS_POLL`, `locIpv4Addr`, `rmtIpv4Addr` |
| 调用时机 | Init() 中 | GetStatus() 状态机 BUILD_CONN 阶段 |

---

## 4. BuildSocket 差异

| | UrmaChannel (`:203`) | UboeChannel (`:211`) |
|--|---------------------|---------------------|
| 外部传入 socket | YES | YES |
| 自动创建 | 支持 `HCOMM_SOCKET_ROLE_RESERVED` 自动模式 | **总是创建 SERVER**，端口固定 60001 |
| 指定 port/role | YES `channelDesc_.port` / `channelDesc_.role` | NO |
| StartListen | YES | NO |
| 设置 isRecvFirst | NO (在 BuildUbMemTransport 中设置) | YES |

---

## 5. 资源交换方式 — 架构级差异

### UrmaChannel：委托 UbMemTransport

```
UbMemTransport 封装了:
  - socket 交互
  - 远端资源交换
  - 远端内存管理
  - 建链状态管理
```

Channel 自身只做 `PackOpData` -> `memTransport_->GetUniqueIdV2()`。

### UboeChannel：手动实现完整交换协议

没有 `memTransport_` 成员，自行实现了：

- **序列化**：`NotifyVecPack` / `BufferVecPack`(含 tag) / `ConnVecPack` -> `BinaryStream`
- **反序列化**：`RmtBufferVecUnpackProc` / `ConnVecUnpackProc` -> 构造 `RemoteUbRmaBuffer`、导入 `ParseRmtExchangeDto` + `ImportRmtDto`
- **EID 交换**：`EidPack` / `RmtEidUnpackProc`
- **握手**：`SendFinish` / `RecvFinish` ("Uboe Comm Pipe ready!")

---

## 6. GetRemoteMem / GetUserRemoteMem 差异

| | UrmaChannel | UboeChannel |
|--|------------|------------|
| GetRemoteMem | `memTransport_->GetRemoteMem()` | 从 `rmtBufferVec_` 直接构造 `HcclMem[]` |
| GetUserRemoteMem | `memTransport_->GetUserRemoteMem()` | 从 `rmtBufferVec_[1:]` 跳过 cclBuffer 构造，带缓存 (`cacheValid_`) |
| 线程安全 | 由 transport 保证 | 自己加锁 `remoteMemsMutex_` |

---

## 7. H2DResPack 差异

| | UrmaChannel (`:316`) | UboeChannel (`:819`) |
|--|---------------------|---------------------|
| UniqueId 来源 | `memTransport_->GetUniqueIdV2()` | 自己实现 `GetUniqueIdV2()` (`:781`) |
| 打包内容 | 仅 transport uniqueId | type + notifyNum + bufferNum + rmtBufferNum + connNum + 各资源 uniqueIds |

---

## 8. Clean / Resume 差异

| | UrmaChannel | UboeChannel |
|--|------------|------------|
| Clean() | `memTransport_.reset()` | 空实现（不支持快恢） |
| Resume() | BuildSocket -> BuildConnection -> BuildUbMemTransport | 空实现（不支持快恢） |

---

## 9. UpdateMemInfo

| | UrmaChannel | UboeChannel |
|--|------------|------------|
| 实现 | YES `Makebufs -> BuildBuffer -> memTransport_->UpdateMemInfo` | NO 未 override，使用基类默认 |

---

## 10. 成员变量差异

### UboeChannel 独有（状态机 + 自管资源交换）

- `channelStatus`, `uboeStatus` — 状态机
- `bufferNum_`, `connNum_`, `recvDataSize_` — 交换计数
- `localUserMemTag_`, `remoteUserMemTag_`, `rmtMemTagTemp_` — tag 管理
- `rmtNotifyVec_`, `rmtBufferVec_`, `locBufferVec_` — 远端/本端资源
- `recvData_`, `sendData_`, `recvEidData_`, `sendEidData_`, `recvFinishMsg_`, `sendFinishMsg_` — socket 收发缓冲
- `isRecvFirst_`, `locAddr_`, `rmtAddr_` — 交换控制
- `remoteMemsMutex_`, `remoteMemsPtr_`, `cacheValid_`, `remoteUserMems_`, `tagCopies_`, `tagPointers_` — 远端内存缓存

### UrmaChannel 独有

- `isFirstPrintChannelInfo_` — 日志去重
- `attr_` (`BaseMemTransport::Attribution`) — transport 属性
- `memTransport_` (`UbMemTransport`) — **核心依赖**

---

## 总结

两者共享相同的基类接口和部分构建流程（ParseInputParam / BuildSocket / BuildNotify / BuildBuffer），但**连接建立和资源交换的架构完全不同**：

| 维度 | UrmaChannel | UboeChannel |
|------|------------|------------|
| 核心依赖 | `UbMemTransport` 封装 | 无 transport，自管状态机 |
| 建链方式 | transport 内部异步 | GetStatus() 状态机逐步推进 |
| 资源交换 | transport 内部完成 | 手动 socket 序列化/反序列化 |
| 连接类型 | DevUbTp/DevUbCtpConnection | DevUbUboeConnection |
| Socket 灵活性 | 支持 role/port/自动模式 | 固定 SERVER:60001 |
| 快恢支持 | YES | NO |
| 动态内存更新 | YES | NO |
| 代码量 | ~432 行 | ~890 行 |

UboeChannel 本质上是把 UrmaChannel 中 `UbMemTransport` 封装的功能"展开"到了 Channel 层自己实现，导致代码量翻倍且状态管理更复杂。
