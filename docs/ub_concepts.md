# UB 通信栈概念详解

> 基于 hcomm 仓 `ubg_resume` 分支代码整理。适用于 URMA / UBOE / UBG 三种 UB 通信实现。

---

## 目录

1. [全貌：一次通信需要什么](#1-全貌一次通信需要什么)
2. [核心概念](#2-核心概念)
   - [EID — 设备身份地址](#21-eid--设备身份地址)
   - [Socket — 控制面通道](#22-socket--控制面通道)
   - [TP — 硬件传输路径](#23-tp--硬件传输路径)
   - [Jetty — 数据收发端点](#24-jetty--数据收发端点)
   - [Connection — TP + Jetty 的组合](#25-connection--tp--jetty-的组合)
   - [Buffer — 数据搬运的货物](#26-buffer--数据搬运的货物)
   - [Notify — 同步信号灯](#27-notify--同步信号灯)
   - [RTSQ — 设备侧任务队列](#28-rtsq--设备侧任务队列)
   - [Channel — 一条完整的通信链路](#29-channel--一条完整的通信链路)
   - [通信域 — 一组 rank 的通信上下文](#210-通信域--一组-rank-的通信上下文)
3. [概念间层级关系](#3-概念间层级关系)
4. [URMA / UBOE / UBG 的区别](#4-urma--uboe--ubg-的区别)
5. [一次完整建链的数据流](#5-一次完整建链的数据流)
6. [数据面操作](#6-数据面操作)
7. [N 秒快恢中的资源清理策略](#7-n-秒快恢中的资源清理策略)

---

## 1. 全貌：一次通信需要什么

两个 rank 之间要通信，本质上需要解决三个问题：

```
1. 怎么找到对方？      → EID + Socket
2. 怎么建一条传输路径？ → TP + Jetty = Connection
3. 怎么搬数据和同步？   → Buffer + Notify + RTSQ
```

---

## 2. 核心概念

### 2.1 EID — 设备身份地址

**代码位置**: `src/legacy/ascend950/common/ip_address.h:44`

```cpp
union Eid {
    uint8_t raw[URMA_EID_LEN];      // 16字节，类似 IPv6 地址
    struct { uint64_t reserved; uint32_t prefix; uint32_t addr; } in4;
    struct { uint64_t subnetPrefix; uint64_t interfaceId; } in6;
};
```

**是什么**: 每个设备网卡的全局唯一标识，类似 IP 地址但更底层。UB 通信不直接用 IP，而是用 EID 寻址。

**代码中**: `IpAddress` 封装了 IP ↔ EID 转换，通过 `GetReverseEid()` 获取。UBG 的 `locAddr_`/`rmtAddr_` 实际是 EID 地址。

---

### 2.2 Socket — 控制面通道

**代码位置**: `src/legacy/ascend950/unified_platform/resource/socket/socket.h:26`

```cpp
class Socket {
    SocketHandle socketHandle;  // HCCP 返回的 handle
    FdHandle fdHandle;          // 连接建立后的 fd
    SocketStatus socketStatus;  // INIT → CONNECTING → OK
    NicType nicType;            // DEVICE_NIC_TYPE / HOST_NIC_TYPE
};
```

**是什么**: 两个设备网卡之间的 TCP-like 连接，走 HCCP 协议栈。

**作用**: 在建立 UB 硬件路径之前，先通过 socket 交换建链所需的元数据（notify 地址、buffer 地址、connection 信息）。建好后如果不需要持续通信（UBG 到达 READY 后），socket 可以归还到 SocketMgr 池中。

**状态枚举** (`socket.h:21`):
```
INIT, LISTEN_STARTING, LISTENING, CONNECT_STARTING, CONNECTING, SENDING, RECVING, OK, TIMEOUT
```

**SocketMgr 池化** (`socket_mgr.h:22`): socket 按 `SocketConfig` 做键复用。`GetSocket` 获取（标记 inUse=true），`PutSocket` 归还（标记 inUse=false），不销毁对象。

```
Rank A                              Rank B
  │                                   │
  │  socket (HCCP HDC 通道)            │
  │  ←─── 交换 notify/buffer/conn ───→ │
  │                                   │
  │  建好 UB 路径后，数据走 UB，不走 socket
```

---

### 2.3 TP — 硬件传输路径

**代码位置**: `src/legacy/ascend950/unified_platform/external_system/orion_adapter_hccp.h:409`

```cpp
MAKE_ENUM(TpProtocol, CTP, TP, UBOE, UBG);
```

**是什么**: UB 硬件层的一条逻辑传输路径。TPN (Transport Path Number) 是这条路径的编号。

**类比**: EID 是门牌号，TP 是从 A 门到 B 门修的一条路。

| TpProtocol | 全称 | 用途 |
|-----------|------|------|
| TP | Transport Path | 标准UB路径 |
| CTP | Compact TP | 紧凑型路径 |
| UBOE | UB Over Ethernet | UB over 以太网 |
| UBG | UB Global | 全局UB路径（跨节点） |

URMA 用 TP/CTP（`aicpu_ts_urma_channel.cc:108-122`），UBG 用 UBG 协议（`aicpu_ts_ubg_channel.cc:98`）。

---

### 2.4 Jetty — 数据收发端点

**代码位置**: `src/legacy/ascend950/unified_platform/resource/connection/dev_ub_connection.h:136-152`

```cpp
JettyHandle jettyHandle{0};       // 本端 Jetty
JettyHandle remoteJettyHandle{0}; // 对端 Jetty（import 后获得）
u32 jettyId{0};                   // Jetty 编号
u64 dbAddr{0};                    // Doorbell 地址（通知硬件有新任务）
u64 sqBuffVa{0};                  // SQ（Send Queue）缓冲区虚拟地址
u32 sqDepth{0};                   // SQ 深度（队列容量）
CqCreateInfo cqInfo_{0};          // CQ（Completion Queue）信息
```

**是什么**: Jetty 是 UB 硬件的数据收发端点。每条 connection 有一个 Jetty，Jetty 里有：

- **SQ (Send Queue)**: 放待发送的任务（WQE），`sqBuffVa` 是队列内存地址，`sqDepth` 是队列容量
- **Doorbell (`dbAddr`)**: 写 doorbell 通知硬件"队列里有新任务了"
- **CQ (Completion Queue)**: 放在 `cqInfo_` 里，任务完成通知

**建链过程**:
```
① CreateJetty  → 本端创建 Jetty，拿到 jettyId + sqBuffVa + dbAddr
② 交换 Jetty 信息 → 通过 socket 把本端 Jetty 的 EID/key 发给对端
③ ImportRmtDto  → 对端 Import 远端 Jetty，拿到 remoteJettyHandle
④ 建好后 → 本端 Jetty 和对端 Jetty 之间形成 UB 硬件路径
```

**类比**: TP 是路，Jetty 是路上的收费站/码头。数据从本端 Jetty 的 SQ 出发，通过 TP 到达对端 Jetty。

---

### 2.5 Connection — TP + Jetty 的组合

**代码位置**: `src/legacy/ascend950/unified_platform/resource/connection/dev_ub_connection.h`

**是什么**: Connection 把 TP 和 Jetty 打包在一起，是一个完整的"可用的数据传输通道"。

**状态机** (`dev_ub_connection.h:98-102`):
```
INIT
  → TP_INFO_GETTING     (获取 TP 路径信息)
  → JETTY_CREATING      (创建本端 Jetty)
  → JETTY_CREATED       (本端 Jetty 就绪)
  → JETTY_IMPORTING     (导入对端 Jetty)
  → READY               (通道就绪，可以收发数据)
```

**类继承关系**:
```
RmaConnection (基类)
  └─ DevUbConnection (UB连接基类)
       ├─ DevUbTpConnection   (TP 协议)
       ├─ DevUbCtpConnection  (CTP 协议)
       ├─ DevUbUboeConnection (UBOE 协议)
       └─ DevUbUbgConnection  (UBG 协议)
```

**析构时的资源释放** (`dev_ub_connection.cc:534-552`):
```cpp
~DevUbConnection() → ReleaseResource()
  ├─ HrtRaUbUnimportJetty(remoteJettyHandle)  // 解除远端 Jetty 映射
  ├─ ReleaseTp()                               // 释放 TP 传输路径
  └─ HrtRaUbDestroyJetty(jettyHandle)          // 销毁本端 Jetty
```

---

### 2.6 Buffer — 数据搬运的货物

**代码位置**: `src/legacy/ascend950/unified_platform/resource/buffer/local_ub_rma_buffer.h:27`

**是什么**: Buffer 是 HBM 上的一段用户内存，经过 UB 注册后可以被远端通过 RDMA 访问。

**两层含义**:
- `bufs_` (`shared_ptr<Buffer>`): 原始内存描述（addr + size + memType），不持有 UB 注册状态
- `localRmaBuffers_` (`unique_ptr<LocalUbRmaBuffer>`): UB 注册后的对象，持有 key + memHandle

**创建过程** (`local_ub_rma_buffer.cc:22-41`):
```cpp
LocalUbRmaBuffer::LocalUbRmaBuffer(buf, rdmaHandle)
{
    // buf->GetAddr() = HBM 上的用户内存地址
    HrtRaUbLocMemRegParam lmemReg{addr, size, tokenValue, tokenIdHandle, 1};
    reqReg = HrtRaUbLocalMemReg(rdmaHandle, lmemReg);
    // → 注册到 UB 框架，生成 key（访问密钥）+ handle
}
```

**远端访问过程** (`remote_rma_buffer.cc:136-158`):
```
本端 LocalUbRmaBuffer                    对端 RemoteUbRmaBuffer
  addr = 0x1000 (HBM地址)                  addr = 0x1000 (本端的地址)
  key  = "abc"  (访问密钥)      交换         key  = "abc"
  memHandle = 0x123           ──────→      memHandle = 0x456 (import后的句柄)
                                           segVa = ... (远端访问的段地址)
```

对端用 key 调 `HrtRaUbRemoteMemImport` 获得 `memHandle` + `segVa`，之后通过 connection 向 `segVa` 做 RDMA Write/Read。

**析构时** (`remote_rma_buffer.cc:119-124`): `HrtRaUbRemoteMemUnreg(rdmaHandle, memHandle)` 注销 UB 注册。

---

### 2.7 Notify — 同步信号灯

**代码位置**: `src/legacy/ascend950/unified_platform/resource/notify/ub_local_notify.h:24`

**是什么**: Notify 是一个 HBM 上的标志位，用于 rank 间同步。

**成员变量** (`ub_local_notify.h:43-49`):
```cpp
u64 addr;          // notify 在 device 上的虚拟地址
u8  key[...];      // UB 注册密钥
u32 tokenValue;    // 随机 token
u32 tokenId;       // token ID
u64 memHandle;     // UB 注册句柄
```

**与 Buffer 的区别**:

| | Buffer | Notify |
|---|--------|--------|
| 存什么 | 用户数据（tensor 等） | 一个计数值（0/1） |
| 谁写 | 本端 Write 到对端 | 对端 Post（InlineWrite 写值） |
| 谁读 | 对端 Read 从远端读 | 本端 Wait（硬件轮询地址） |
| 大小 | 用户指定 | `DevCapability::GetNotifySize()` 固定 |
| 地址来源 | `buf->GetAddr()` (HBM 堆) | `HrtGetDevResAddress` (RTS 查询) |
| 注册方式 | `HrtRaUbLocalMemReg` | `HrtRaUbLocalMemReg`（同 Buffer） |

**创建过程** (`ub_local_notify.cc:21-50`):
```cpp
UbLocalNotify::UbLocalNotify(rdmaHandle, devUsed)
{
    // 1. RTS 分配 notify 对象
    handle = HrtNotifyCreateWithFlag(deviceID, ACL_NOTIFY_DEVICE_USE_ONLY);
    id = HrtGetNotifyID(handle);

    // 2. 查询 notify 的 device 虚拟地址
    devResInfo.resType = RES_TYPE_STARS_NOTIFY_RECORD;
    devResInfo.resId = id;
    auto resAddrInfo = HrtGetDevResAddress(devResInfo);
    addr = resAddrInfo.address;

    // 3. UB 内存注册（与 Buffer 相同的注册方式）
    HrtRaUbLocMemRegParam lmemReg{addr, size, tokenValue, tokenIdHandle, 1};
    reqReg = HrtRaUbLocalMemReg(rdmaHandle, lmemReg);
}
```

**Notify 本质上是一种特殊的 Buffer**——存的是标志值而非数据。交换方式完全一样：打包成 `ExchangeUbBufferDto` 通过 socket 交换，对端用相同方式 Import。

**两个方向的操作**:
```
Post(index)  → 取 rmtNotifyVec_[index] → InlineWrite 向对端 notify 地址写 1
Wait(index)  → 取 locNotifyVec_[index] → NotifyWait 硬件轮询本端 notify 地址直到值匹配
```

---

### 2.8 RTSQ — 设备侧任务队列

**代码位置**: `src/legacy/ascend950/unified_platform/resource/stream/aicpu/rtsq_base.h:34`

```cpp
class RtsqBase {
    u32 sqDepth_;    // 队列深度
    u32 sqHead_;     // 队列头（消费位置）
    u32 sqTail_;     // 队列尾（生产位置）
    u32 taskId_;     // 任务 ID

    void NotifyWait(u32 notifyId, u32 timeout);          // 往队列放一个 NotifyWait SQE
    void Cnt1toNNotifyRecord(u32 notifyId, u32 value);   // 往队列放一个 CntNotify SQE
    // ...
};
```

**是什么**: RTSQ (Runtime Send Queue) 是 device 侧 AICPU 的任务队列。所有通信操作（Write、Read、NotifyWait、NotifyRecord）最终都变成 SQE (Send Queue Entry) 放进 RTSQ，由硬件执行。

**工作流程**:
```
host 下发算子
  → 生成通信指令序列
  → 每条指令变成一个 SQE (64字节)
  → SQE 放入 RTSQ 队列
  → 写 doorbell (dbAddr) 通知硬件
  → 硬件从 RTSQ 取 SQE 执行
```

**快恢中的 Reset** (`ns_recovery_func_lite.cc:102`):
```cpp
streamLitePtr->GetRtsq()->Reset();  // 清空队列，丢弃所有已下发未执行的 SQE
```

---

### 2.9 Channel — 一条完整的通信链路

**代码位置**: `src/base_comm/resources/endpoint_pairs/channels/aicpu/aicpu_ts_uboe_ubg_channel_helper.h:34`

**是什么**: Channel 把 socket + connection + notify + buffer 打包成一个完整的"可通信单元"。一个 channel 连接两个 rank，包含建链状态机和数据面接口。

**成员**:
```cpp
class AicpuTsUboeUbgChannelHelper : public Channel {
    Socket* socket_;                                        // 控制面通道
    vector<unique_ptr<DevUbConnection>> connections_;       // 数据面连接
    vector<unique_ptr<UbLocalNotify>> localNotifies_;       // 本端 notify
    vector<unique_ptr<LocalUbRmaBuffer>> localRmaBuffers_;  // 本端 buffer
    RemoteBufferVec rmtNotifyVec_;                          // 对端 notify 引用
    RemoteBufferVec rmtBufferVec_;                          // 对端 buffer 引用
    ChannelStatus channelStatus;                            // INIT → SOCKET_OK → READY
};
```

**UBG 状态机** (`aicpu_ts_ubg_channel.cc:91-133`):
```
INIT → BUILD_CONN → SEND_SIZE → RECV_SIZE → SEND_DATA → RECV_DATA
  → PROCESS_DATA → SEND_FIN → RECV_FIN → SET_READY → READY
```

每个状态做一件事:

| 状态 | 做什么 |
|------|-------|
| INIT | 状态机起点 |
| BUILD_CONN | 创建 Connection（TP + Jetty） |
| SEND_SIZE | 通过 socket 发送数据包大小 |
| RECV_SIZE | 接收对端数据包大小 |
| SEND_DATA | 通过 socket 发送 notify/buffer/conn 元数据 |
| RECV_DATA | 接收对端元数据 |
| PROCESS_DATA | 解析对端元数据，创建 RemoteUbRmaBuffer（import 远端内存） |
| SEND_FIN | 发送完成信号 |
| RECV_FIN | 接收对端完成信号 |
| SET_READY | 全部就绪 |
| READY | 可以做数据面通信了（socket 归还） |

**READY 后的处理** (`aicpu_ts_ubg_channel.cc:146-149`):
```cpp
if (channelDesc_.socket == nullptr && socket_ != nullptr) {
    SocketMgr::GetInstance(devicePhyId_).PutSocket(socketConfig_, socket_);
    socket_ = nullptr;  // 归还 socket，不再需要控制面
}
```

---

### 2.10 通信域 — 一组 rank 的通信上下文

**代码位置**: `src/coll_communicator_mgr/communicator/coll_comm.h`

**是什么**: 通信域是一组 rank 参与通信的上下文，管理本 rank 到所有其他 rank 的 channel 集合。

```
通信域 (CollComm)
  ├─ MyRank (本 rank 资源)
  │   ├─ Channel 列表 (到 rank 0, rank 1, rank 2, ...)
  │   │   └─ 每个 Channel = socket + connection + notify + buffer
  │   ├─ Thread 列表 (AICPU 背景线程)
  │   └─ NsRecoveryProcessor (快恢处理器)
  └─ 通信状态 (commStatus_: READY / SUSPENDING / INVALID)
```

通信域是用户创建的（`HcclCommInitRootInfo`），一个通信域包含本 rank 到组内所有其他 rank 的连接。算子（AllReduce、AllGather 等）在通信域上执行。

---

## 3. 概念间层级关系

```
通信域 (CollComm)
 │
 └── MyRank (本 rank 的所有资源)
      │
      ├── Channel 0 (到 rank 0)
      │    ├── Socket (控制面，交换元数据)
      │    ├── Connection (数据面，TP + Jetty)
      │    │    ├── TPN (传输路径编号)
      │    │    ├── Jetty (收发端点)
      │    │    │    ├── SQ (发送队列: sqBuffVa, sqDepth)
      │    │    │    ├── Doorbell (dbAddr)
      │    │    │    └── CQ (完成队列)
      │    │    └── EID (本端/对端设备地址)
      │    ├── Notify 列表 (同步)
      │    │    ├── localNotifies (本端，含 addr/key/memHandle)
      │    │    └── rmtNotifyVec (对端引用)
      │    └── Buffer 列表 (数据)
      │        ├── localRmaBuffers (本端，含 addr/key/memHandle)
      │        └── rmtBufferVec (对端引用)
      │
      ├── Channel 1 (到 rank 1)
      │    └── ... 同上
      │
      └── Thread (AICPU 背景线程)
           └── RTSQ (任务队列)
                └── SQE (任务条目: Write/Read/NotifyWait/...)
```

---

## 4. URMA / UBOE / UBG 的区别

三者都是 UB 通信的不同实现，区别在 **TpProtocol** 和 **channel 架构**:

| | URMA | UBOE | UBG |
|---|------|------|-----|
| TpProtocol | TP / CTP | UBOE | UBG |
| 适用场景 | 单机内 | UB over Ethernet | 跨节点全局 UB |
| Channel 类 | `AicpuTsUrmaChannel` | `AicpuTsUboeChannel` | `AicpuTsUbgChannel` |
| 资源管理 | 委托 `UbMemTransport` | 委托 helper | 自己管理（继承 helper） |
| Connection 类 | `DevUbTpConnection` / `DevUbCtpConnection` | `DevUbConnection` (UBOE) | `DevUbUbgConnection` |
| 地址类型 | IpAddress → EID | IpAddress → EID | CommAddr → EID |
| Jetty 超时 | 8s (默认) | 16s | 16s |

**共同点**: 都用 Jetty + TP + Buffer + Notify，交换流程类似（socket 交换元数据 → import 远端资源）。

**UBG 特殊点**: 用 EID 直接寻址（`CommAddrToIpAddress`），不走 IP→EID 转换。

---

## 5. 一次完整建链的数据流

以 UBG 为例，从 INIT 到 READY:

```
① Init
   创建 socket (控制面)
   创建 notify (RTS分配 → 查地址 → UB注册)
   创建 buffer (HBM内存 → UB注册)

② 状态机驱动 (GetStatus 轮询)
   BUILD_CONN:
     创建 Connection
       → 获取 TP 路径 (TpManager::GetTpInfo)
       → 创建 Jetty (HrtRaUbCreateJetty → jettyId + sqBuffVa + dbAddr)
       → Jetty 异步等待就绪

   SEND_DATA:
     把本端 notify 的 (addr, key, tokenValue, tokenId) 序列化
     把本端 buffer 的 (addr, key, tokenValue, tokenId) 序列化
     把本端 connection 的 (jettyId, sqBuffVa, sqDepth, tpn, eid) 序列化
     → 通过 socket 发给对端

   RECV_DATA:
     接收对端的 notify/buffer/conn 元数据

   PROCESS_DATA:
     用对端 notify 的 key → HrtRaUbRemoteMemImport → rmtNotifyVec
     用对端 buffer 的 key → HrtRaUbRemoteMemImport → rmtBufferVec
     用对端 conn 的 Jetty 信息 → ImportRmtDto → connection 可用

   SEND_FIN / RECV_FIN:
     握手确认

   READY:
     归还 socket (不再需要控制面)
     数据面就绪
```

---

## 6. 数据面操作

建链完成后，数据面操作直接走 UB 硬件:

### Write
```
Write(dst, src, len):
  → connection->PrepareWrite(rmtBuffer, locBuffer)
  → 生成 SQE 放入 RTSQ
  → 写 doorbell
  → 硬件通过 TP 把数据从本端 Jetty 搬到对端 Jetty → 写入对端 buffer
```

### Post (通知对端)
```
Post(index):
  → 取 rmtNotifyVec_[index] (对端 notify 的地址)
  → connection->InlineWrite(数据=1, rmtNotify地址)
  → 生成 SQE 放入 RTSQ
  → 硬件向对端 notify 地址写入值
```

### Wait (等待对端通知)
```
Wait(index):
  → 取 locNotifyVec_[index]->GetId() (本端 notify 的 id)
  → rtsq->NotifyWait(notifyId)
  → 生成 SQE 放入 RTSQ
  → 硬件轮询本端 notify 地址直到值匹配
```

---

## 7. N 秒快恢中的资源清理策略

### 7.1 快恢流程总览

```
HBM 故障
  │  RTS 触发 TaskAbort 回调
  ▼
ProcessTaskAbortHandleCallback
  ├─ PRE 阶段:  comm->Suspend()        停止算子下发
  └─ POST 阶段: comm->Clean()          清理残留
                CcuSetTaskKill/Done    杀 CCU task
  │
  ▼  HBM 修复后，框架调
HcclCommResume
  └─ CollComm::Resume → MyRank::Resume → ChannelResume
      └─ 每个 channel.Resume() + 轮询 GetStatus 等就绪
```

### 7.2 两层 Clean 的职责划分

```
┌─────── Host 侧 Clean ───────┐    ┌─────── Device 侧 Clean ───────┐
│                              │    │                                │
│  CollComm::Clean             │    │  NS_CLEAN → device 背景线程     │
│    └─ MyRank::Clean          │    │    ├─ StreamClean              │
│        ├─ ChannelClean       │    │    │   └─ RTSQ::Reset()        │
│        │   └─ Channel::Clean │    │    └─ CollCommAicpu::Clean     │
│        └─ 发 NS_CLEAN ──────────→ │        └─ UbTransportLite      │
│                              │    │            ::Clean             │
│  清理 host 持有的 device 资源引用 │  清理 device 侧运行时状态        │
│                              │    │                                │
└──────────────────────────────┘    └────────────────────────────────┘
```

### 7.3 清理原则

> **无法确认 ECC 是否影响某资源，就按会影响处理。**

### 7.4 需要清理的资源（不可信，必须释放重建）

| 资源 | host 侧成员 | 申请时机 | 为什么要清 | 当前状态 |
|------|-----------|---------|-----------|---------|
| Connection (TP+Jetty) | `connections_`, `commonRes_.connVec` | BuildConnection | 硬件路径状态不可信 | ✓ 已清 |
| 远端 notify 引用 | `rmtNotifyVec_` | RecvDataProcess | 对端地址失效 | ✓ 已清 |
| 远端 buffer 引用 | `rmtBufferVec_` | RecvDataProcess | 对端地址失效 | ✓ 已清 |
| 本端 buffer UB注册 | `localRmaBuffers_`, `commonRes_.bufferVec`, `bufferVecTemp_` | BuildBuffer | HBM 堆内存，ECC 可能影响物理页和 UB 注册 key | ✓ 已清 |
| 本端 notify UB注册 | `localNotifies_`, `commonRes_.notifyVec` | BuildNotify | notify 地址经 HBM 虚拟地址映射，ECC 可能影响映射和 UB key | ✓ 已清 |
| 交换数据 | `sendData_`, `recvData_`, `sendFinishMsg_`, `recvFinishMsg_`, `recvDataSize_`, `bufferNum_`, `connNum_` | 状态机各阶段 | 状态机重置后旧数据无意义 | ✓ 已清 |
| 远端内存缓存 | `cacheValid_`, `remoteUserMems_`, `memInfoCopies_`, `memInfoPointers_` | GetRemoteMems | 远端信息已失效 | ✓ 已清 |
| 状态机 | `channelStatus`, `ubgStatus` | — | 回到 INIT，让 Resume 重新驱动 | ✓ 已清 |
| RTSQ 任务队列 (device侧) | — (device侧) | 算子下发时 | 已下发未执行的 SQE 不可信 | ✓ device 侧 StreamClean 已 Reset |
| Socket (READY后已归还) | `socket_` (已为 nullptr) | BuildSocket | READY 时已 PutSocket | ✓ 已是 nullptr |

### 7.5 不需要清理的资源（可信，可复用）

| 资源 | host 侧成员 | 为什么要保留 |
|------|-----------|-----------|
| 原始 Buffer 内存描述 | `bufs_` | 只含 addr+size+memType 描述信息，不持有 UB 注册状态；HBM 内存分配由上层管理，channel 不应释放；Resume 后 BuildBuffer 用它重新注册 |
| RdmaHandle | `rdmaHandle_` | 设备级 handle，RTS 管理，不受 HBM 堆 ECC 影响 |
| Endpoint 描述 | `localEp_`, `remoteEp_`, `endpointHandle_` | 地址描述信息，不含运行时状态 |
| ChannelDesc | `channelDesc_` | 入参，描述 channel 配置 |
| SocketMgr 中的 socket 池 | `socketMap_` | SocketMgr 管理的池化资源，PutSocket 已归还 |

### 7.6 Resume 应该重建什么

```
Resume():
  BuildSocket()          ← 已有
  BuildConnection()      ← 已有
  BuildNotify()          ← 已增加：重新 aclrtCreateNotify + HrtGetDevResAddress + HrtRaUbLocalMemReg
  BuildBuffer(bufs_)     ← 已增加：用已有 bufs_ 重新 HrtRaUbLocalMemReg，生成新 key
  状态机重置              ← 已有
```

### 7.7 URMA vs UBG 的 Clean 对比

| | URMA | UBG |
|---|------|-----|
| Clean 方式 | `memTransport_.reset()` 一键清理 | 手动逐个 clear |
| 远端引用清理 | 靠 transport 析构间接清理 | 手动 `rmtNotifyVec_.clear()` |
| connection 清理 | Resume 的 BuildConnection 内部 clear | Clean 中 `connections_.clear()` |
| notify/buffer | **都不碰** (共同问题) | **都不碰** (共同问题) |

两者都有同样的 ECC 风险。UBG 已修复，URMA 待后续同步修复（Clean 中释放 `localNotifies_`/`localRmaBuffers_`，Resume 中调 `BuildNotify()`/`BuildBuffer()`）。

---

*文档基于 hcomm 仓 `ubg_resume` 分支代码整理。*
