# rank_info_detect 模块分析文档

## 元数据

- **分析日期**：2026-06-24
- **分析版本**：v1.0
- **代码路径**：`src/legacy/ascend950/framework/topo/rank_info_detect/`
- **平台**：Ascend 950 (CANN)

---

## 目录

- [1. 模块概述](#1-模块概述)
- [2. 组件功能说明](#2-组件功能说明)
- [3. 软件架构图](#3-软件架构图)
- [4. 类图](#4-类图)
- [5. 时序图](#5-时序图)
- [6. 架构元素交互流程](#6-架构元素交互流程)
- [7. 关键输入输出](#7-关键输入输出)
- [8. 网络通信模型](#8-网络通信模型)
- [9. 设计模式](#9-设计模式)
- [10. 外部调用入口](#10-外部调用入口)
- [11. 总结](#11-总结)

---

## 1. 模块概述

`rank_info_detect` 模块实现了 HCCL v2（Ascend 950 / CANN 平台）的**rank 信息检测 / 拓扑发现机制**。其目标是让一组分布式 HCCL rank（运行在 NPU 上的进程）交换各自的本地 rank/设备/网络拓扑信息，并共同构建一个所有 rank 共享的**全局 `RankTableInfo`**。该全局表是构建通信通信器和拓扑图的基础。

模块采用 **Root/Worker（主/从）+ Client/Server** 架构：

- 一个特殊 rank（rank 0 / "root"）充当**服务器**。它在 host NIC socket 上监听，接受所有其他 rank 的连接，收集每个 rank 的本地拓扑信息，合并为全局 rank 表，并**广播**完整表回所有已连接 rank。
- 所有其他 rank 充当**客户端/agent**。它们连接到 root 服务器，发送自己的本地 rank 信息，并等待接收组装好的全局 rank 表。

整个交换过程在**host（CPU）网络**上通过 HCCP "Ra" socket（华为 RDMA/socket 抽象）进行，发生在任何集合通信开始**之前**。

### 关键特点

- Root rank 同时运行服务器（后台线程）和客户端（作为自己的服务器的客户端）。
- Worker rank 仅运行客户端。
- 服务器聚合收集后广播（gather-then-broadcast 模式）。
- 通过带外 `HcclRootHandleV2`（IP/端口/标识符）引导连接建立。

---

## 2. 组件功能说明

| 组件 | 文件 | 功能说明 |
|---|---|---|
| **RankInfoDetect** | `rank_info_detect.{h,cc}` | **主入口 / 外观模式**。编排服务器端（`SetupServer`）和客户端（`SetupAgent`）流程。构建 `HcclRootHandleV2`，创建服务器 socket，启动服务线程，创建客户端，并通过静态状态映射跟踪服务器状态以供 `WaitComplete` 使用。 |
| **RankInfoDetectService** | `rank_info_detect_service.{h,cc}` | **服务器端逻辑**。接受所有 rank 的连接，接收每个 agent 的 agentId + rankSize + 本地 rank 表，聚合、排序，并广播全局表（将广播委托给 dispatcher）。 |
| **RankInfoDetectClient** | `rank_info_detect_client.{h,cc}` | **客户端端逻辑**。连接到 root 服务器，发送自己的 agentId + rankSize + 本地 rank 表，然后接收并验证全局 rank 表（包括 TLS 一致性检查）。 |
| **RankInfoDispather** | `rank_info_dispatcher.{h,cc}` | **广播分发器**（注意代码中拼写为 "Dispather"）。使用 epoll + 工作线程池并发/高效地向所有已连接 socket 扇出全局 rank 表。 |
| **HcclRootHandleV2** | `root_handle_v2.h` | **仅头文件**，定义 root 信息结构体（`HcclRootHandleDefV2`），在 root 和 agent 间共享（IP、端口、网络模式、标识符）。还定义关键常量（`MAX_BUFFER_LEN`、`RANK_INFO_DETECT_TAG`）。 |
| **SocketAgent** | `socket_agent.{h,cc}` | **socket 薄包装器**，提供长度前缀消息的发送/接收（帧协议：`[8字节长度][负载]`）。 |
| **PreemptPortManager** | `preempt_port_manager.{h,cc}` | **单例**，管理**端口抢占**。当未配置固定端口时，扫描端口范围寻找空闲端口，按 IP 引用计数（使同一主机上多个进程可共享），完成后释放。 |
| **bootstrap_ip** | `bootstrap_ip.{h,cc}` | 解析给定设备的**本地 host 引导 IP**。按 `devPhyId` 缓存结果。使用白名单过滤 + 环境配置（`HCCL_IF_IP`、`HCCL_SOCKET_IFNAME`）+ NIC 类别启发式（normal/docker/lo）选择有效 IP。 |

---

## 3. 软件架构图

```plantuml
@startuml
title rank_info_detect 软件架构图

skinparam componentStyle rectangle
skinparam packageStyle frame

actor "用户\n(应用层)" as User
actor "Root Rank\n(rank 0)" as RootRank
actor "Worker Ranks\n(rank 1..N)" as WorkerRanks

package "rank_info_detect 模块" {

    package "入口/外观层" {
        [RankInfoDetect\n外观/编排器] as RID
    }

    package "服务器端" {
        [RankInfoDetectService\n服务器逻辑] as RIDS
        [RankInfoDispather\n广播分发器] as RIDisp
    }

    package "客户端端" {
        [RankInfoDetectClient\n客户端逻辑] as RIDC
    }

    package "基础设施层" {
        [PreemptPortManager\n端口抢占管理器(单例)] as PPM
        [bootstrap_ip\n引导IP解析] as BootstrapIP
        [SocketAgent\n消息帧封装] as SockAgent
        [HcclRootHandleV2\nRoot信息结构体] as RootHandle
    }
}

package "外部依赖" {
    [Socket\nHCCP Ra Socket抽象] as Socket
    [HostSocketHandleManager] as HSHM
    [EnvConfig\n环境配置] as EnvCfg
    [PhyTopoBuilder\n物理拓扑构建器] as PhyTopoBuilder
    [SocketManager] as SockMgr
}

' Root 侧流程
User -> RootRank : HcclGetRootInfoV2()
RootRank -> RID : SetupServer(rootHandle)
RID -> BootstrapIP : GetBootstrapIp(devPhyId)
RID -> PPM : ListenPreempt / Release
RID -> Socket : 创建SERVER socket
RID -> RootHandle : 填充 ip/port/identifier
RID -> RIDS : 后台线程启动
RIDS -> SockAgent : 接收客户端消息
RIDS -> RIDisp : 广播全局rank表
RIDisp -> Socket : epoll + ISend 扇出

' Worker 侧流程
User -> WorkerRanks : HcclCommInitRootInfoV2(rootInfo)
WorkerRanks -> RID : SetupAgent(rankSize, rankId, rootHandle)
RID -> BootstrapIP : GetBootstrapIp(devPhyId)
RID -> Socket : 创建CLIENT socket
RID -> RIDC : 创建客户端
RIDC -> SockAgent : 发送/接收消息
RIDC -> PhyTopoBuilder : HostListenPortDetect
RIDC -> SockMgr : ServerInitAll

' 基础设施依赖
SockAgent -> Socket : Send/Recv
PPM -> Socket : Listen(port)
BootstrapIP -> EnvCfg : 读取环境变量
RID -> HSHM : Create socket handle

' 状态跟踪
RID --> RID : g_detectServerStatus_\n(静态状态映射)
RIDC --> RID : WaitComplete 轮询状态

' RootHandle 在 root 和 worker 间传递
RootHandle ..> RootRank : 产出
RootHandle ..> WorkerRanks : 带外传递

@enduml
```

---

## 4. 类图

### 4.1 核心组件类图

```plantuml
@startuml
title rank_info_detect 核心组件类图

skinparam classAttributeIconSize 0

class RankInfoDetect {
    - devLogicId_: s32
    - devPhyId_: u32
    - rankTable_: RankTableInfo
    - hostIp_: IpAddress
    - hostPort_: u32
    - wlistInfo_: vector<RaSocketWhitelist>
    - identifier_: string
    - rankInfoDetectClient: RankInfoDetectClient
    - {static} g_detectServerStatus_: ConcurrentMap<u32, u32>
    + RankInfoDetect()
    + ~RankInfoDetect()
    + SetupServer(rootHandle: HcclRootHandleV2)
    + SetupAgent(rankSize: u32, rankId: u32, rootHandle: HcclRootHandleV2)
    + GetRankTable(rankTable: RankTableInfo)
    + WaitComplete(listenPort: u32, listenStatus: u32)
    - SetupRankInfoDetectService(serverSocket, devLogicId, devPhyId, identifier, wlistInfo)
    - ServerInit(): Socket
    - ClientInit(rootHandle): Socket
    - AddHostSocketWhitelist(socketHandle, hostSocketWlist)
    - GetHostListenPort(): u32
    - GetRootHandle(rootHandle: HcclRootHandleV2)
    - GetHostSocketHandle(): SocketHandle
}

class RankInfoDetectService {
    - devPhyId_: u32
    - serverSocket_: Socket
    - connSockets_: map<string, Socket>
    - hostIp_: IpAddress
    - rankTable_: RankTableInfo
    - failedAgentIdList_: string
    - currentStep_: u32
    - identifier_: string
    - wlistInfo_: vector<RaSocketWhitelist>
    + RankInfoDetectService(devPhyId, serverSocket, identifier, wlistInfo)
    + ~RankInfoDetectService()
    + Setup()
    - GetConnections()
    - GetRankTable()
    - BroadcastRankTable()
    - Disconnect()
    - TearDown()
    - RecvRemoteAgentId(connSocketAgent, agentId): bool
    - RecvRemoteRankSize(connSocketAgent, rankSize): bool
    - RecvRankInfoMsg(connSocketAgent, rankInfoMsg)
    - SendRankTable(connSocket)
    - SortRankTable()
    - ParseRankTable(rankInfoMsg)
    - RecvAndVerifyRemoteAgentIdAndRankSize(connSocket, expectedSocketNum, previousRankSize): bool
    - VerifyRemoteRankSize(previousRankSize, remoteRankSize): bool
}

class RankInfoDetectClient {
    - devPhyId_: u32
    - rankSize_: u32
    - rankId_: u32
    - clientSocket_: Socket
    - currentStep_: u32
    - rankTable_: RankTableInfo
    - socketAgent_: SocketAgent
    + RankInfoDetectClient(devPhyId, rankSize, rankId, clientSocket)
    + ~RankInfoDetectClient()
    + Setup(rankTable: RankTableInfo)
    - Connect()
    - CheckStatus()
    - SendAgentIdAndRankSize()
    - SendLocalRankTable(localRankTable)
    - ConstructRankTable(localRankTable)
    - VerifyRankTable()
    - RecvRankTable()
    - RecvRankTableMsg(rankInfoMsg)
    - ParseRankTable(rankInfoMsg)
    - GetLocalRankTableJson(parseJson, localRankTableJson)
    - GetLocalDevInfoJson(parseJson, localDevInfoJson)
    - ConstructSingleRank(localRankTable)
    - GetLocalTlsStatus(tlsStatus): HcclResult
    - VerifyTlsConsistency(): HcclResult
    - HostListenPortDetect(rankInfo)
    - TearDown()
}

class RankInfoDispather {
    - rankInfoDetectServer_: RankInfoDetectService
    - threadNum_: u32
    - rankNum_: u32
    - workerThreads_: vector<thread>
    - taskQueue_: queue<WorkerTask>
    - taskQueueMutex_: mutex
    - fdHandleToFdContextMap_: map<FdHandle, FdContext>
    - fdHandleMapMutex_: mutex
    - epollFds_: s32
    - sendDoneCount_: atomic<u32>
    - rankTableMsg_: vector<char>
    - wakeMutex_: mutex
    - epollCreate_: atomic<bool>
    - ready_: atomic<bool>
    - stop_: atomic<bool>
    - wakeManager_: condition_variable
    + RankInfoDispather(server, threadNum)
    + ~RankInfoDispather()
    + BroadcastRankTable(connectSockets, clusterInfo, failedAgentIdList, step)
    - InitWorkerThread()
    - WorkerWait(workId)
    - WakeWoker()
    - RunWorkerThread(workId)
    - GetTask(workTask): bool
    - PrepareResource(connectSockets, clusterInfo, failedAgentIdList, step)
    - SendOnce()
    - ProcessOneSendEvent(epollFd, fdHandle)
    - ProcessSend()
    - CleanResource()
    - CloseEpollFd()
}

class SocketAgent {
    - socket_: Socket
    + SocketAgent(socket: Socket)
    + SendMsg(data, dataLen: u64)
    + RecvMsg(msg, revMsgLen: u64): bool
}

class PreemptPortManager {
    - {static} initialized: bool
    - deviceLogicId_: s32
    - devicePhyId_: u32
    - preemptMutex_: mutex
    - preemptSockets_: map<HrtNetworkMode, IpPortRef>
    + {static} GetInstance(deviceLogicId: s32): PreemptPortManager
    + ~PreemptPortManager()
    + ListenPreempt(listenSocket, portRange, usePort)
    + Release(listenSocket)
    - PreemptPortInRange(listenSocket, netMode, portRange, usePort)
    - ReleasePreempt(portRef, listenSocket, netMode)
    - IsAlreadyListening(ipPortRef, ipAddr, port): bool
    - GetRangeStr(portRangeVec): string
}

class HcclRootHandleV2 << (S,#FFFFAA) >> {
    + ip: char[64]
    + listenPort: u32
    + netMode: HrtNetworkMode
    + identifier: char[128]
}

' 关系
RankInfoDetect --> RankInfoDetectService : 创建并启动后台线程
RankInfoDetect --> RankInfoDetectClient : 创建并调用Setup
RankInfoDetectService --> RankInfoDispather : 创建并调用广播
RankInfoDetectService --> SocketAgent : 使用（接收消息）
RankInfoDetectClient --> SocketAgent : 使用（发送/接收消息）
RankInfoDetect --> PreemptPortManager : 端口抢占
RankInfoDetect --> HcclRootHandleV2 : 填充/传递
RankInfoDetectClient ..> HcclRootHandleV2 : 读取连接信息

note bottom of RankInfoDetect
  外观/编排器模式
  - SetupServer: root侧，启动服务器
  - SetupAgent: 所有rank侧，启动客户端
  - WaitComplete: 轮询服务器状态
  - g_detectServerStatus_: 静态状态映射
    IDLE=0, RUNNING=1, ERROR=2
end note

note bottom of RankInfoDispather
  Reactor + 线程池模式
  epoll 驱动非阻塞扇出发送
  EPOLLOUT | EPOLLET | EPOLLONESHOT
  线程数 = clamp(rankNum/512, 1, 4)
end note

@enduml
```

### 4.2 Dispatcher 内部结构类图

```plantuml
@startuml
title RankInfoDispather 内部结构类图

skinparam classAttributeIconSize 0

class RankInfoDispather {
    - rankInfoDetectServer_: RankInfoDetectService
    - threadNum_: u32
    - rankNum_: u32
    - workerThreads_: vector<thread>
    - taskQueue_: queue<WorkerTask>
    - taskQueueMutex_: mutex
    - fdHandleToFdContextMap_: map<FdHandle, FdContext>
    - fdHandleMapMutex_: mutex
    - epollFds_: s32
    - sendDoneCount_: atomic<u32>
    - rankTableMsg_: vector<char>
    - wakeMutex_: mutex
    - wakeManager_: condition_variable
    + BroadcastRankTable(connectSockets, clusterInfo, failedAgentIdList, step)
    - PrepareResource(...)
    - ProcessSend()
    - SendOnce()
    - ProcessOneSendEvent(epollFd, fdHandle)
    - RunWorkerThread(workId)
}

class SendState << (S,#AAFFAA) >> {
    + rankId: u32
    + header: u64
    + headerLen: size_t
    + headerSended: size_t
    + bodyLen: size_t
    + bodySended: size_t
    + data: void
    + firstSendFlag_: bool
    + Send(socket: Socket): bool
    + SendHeader(socket): bool
    + SendBody(socket): bool
    + SendHelper(socket, buf, dataLen, sendedLen): bool
    + IsOk(): bool
}

class FdContext << (S,#AAAAFF) >> {
    + socket: Socket
    + txState: SendState
}

RankInfoDispather *-- "1..*" FdContext : fdHandleToFdContextMap_
FdContext *-- SendState : txState

note right of SendState
  消息帧格式:
  [u64 header=bodyLen][body]
  非阻塞发送(ISend)
  epoll EPOLLOUT 驱动
end note

note bottom of RankInfoDispather
  广播流程:
  1. PrepareResource: 计算线程数, 创建epoll, 序列化消息, 建立FdContext映射
  2. SendOnce: 同步尝试发送一次, 未完成的加入epoll
  3. ProcessSend: epoll_wait循环, 就绪事件派发到任务队列
  4. RunWorkerThread: 工作线程取任务执行SendState::Send
  5. 完成: sendDoneCount_ == rankNum_ 或超时
end note

@enduml
```

### 4.3 辅助组件类图

```plantuml
@startuml
title rank_info_detect 辅助组件类图

skinparam classAttributeIconSize 0

class PreemptPortManager {
    - {static} initialized: bool
    - deviceLogicId_: s32
    - devicePhyId_: u32
    - preemptMutex_: mutex
    - preemptSockets_: map<HrtNetworkMode, IpPortRef>
    + {static} GetInstance(deviceLogicId: s32): PreemptPortManager
    + ListenPreempt(listenSocket, portRange, usePort)
    + Release(listenSocket)
    - PreemptPortInRange(listenSocket, netMode, portRange, usePort)
    - ReleasePreempt(portRef, listenSocket, netMode)
    - IsAlreadyListening(ipPortRef, ipAddr, port): bool
}

class EnumClassHash << (S,#DDDDDD) >> {
    + operator(t: T): size_t
}

class IpPortRef << (T,#DDDDDD) >> {
    + key: string
    + value: pair<u32, Referenced>
}

class SocketAgent {
    - socket_: Socket
    + SendMsg(data, dataLen)
    + RecvMsg(msg, revMsgLen): bool
}

class HcclRootHandleV2 << (S,#FFFFAA) >> {
    + ip: char[64]
    + listenPort: u32
    + netMode: HrtNetworkMode
    + identifier: char[128]
}

note right of PreemptPortManager
  按设备单例 (per deviceLogicId)
  static instance[MAX_MODULE_DEVICE_NUM=65]
  
  端口抢占逻辑:
  1. 若该IP已抢占端口 -> 复用并 Ref()
  2. 否则遍历端口范围尝试 Listen
  3. 成功则记录 (ip -> (port, refcount))
  4. Release: Unref(), refcount=0时 StopListen
end note

note right of SocketAgent
  消息帧协议:
  [u64 dataLen (8字节)][payload (dataLen字节)]
  Send: 先发长度再发负载
  Recv: 先读8字节长度, 校验
        0 < len <= MAX_BUFFER_LEN(100MB)
        再读len字节负载
end note

note right of HcclRootHandleV2
  带外引导令牌:
  - ip: root服务器host IP
  - listenPort: root监听端口
  - netMode: HDC(默认)
  - identifier: "<ip>_<port>_<devPhyId>_<timestamp>"
  
  通过 HcclRootInfo.internal[4096] 传递
end note

PreemptPortManager ..> EnumClassHash : 使用hash
PreemptPortManager ..> IpPortRef : 使用
PreemptPortManager ..> HcclRootHandleV2 : 间接(端口管理)

@enduml
```

---

## 5. 时序图

### 5.1 Root 侧（服务器端）时序图

```plantuml
@startuml
title rank_info_detect Root 侧（服务器端）流程时序图

actor "用户" as User
participant "HcclGetRootInfoV2\n(op_base_v2.cc)" as GetRootInfo
participant "RankInfoDetect\n(外观)" as RID
participant "bootstrap_ip" as BootIP
participant "PreemptPortManager\n(端口抢占)" as PPM
participant "Socket\n(Ra Socket)" as Socket
participant "RankInfoDetectService\n(服务器)" as RIDS
participant "RankInfoDispather\n(广播分发器)" as Disp
participant "SocketAgent\n(消息帧)" as Agent

User -> GetRootInfo: HcclGetRootInfoV2()
GetRootInfo -> RID: new RankInfoDetect()
GetRootInfo -> RID: SetupServer(rootHandle)

== 初始化阶段 ==

RID -> BootIP: GetBootstrapIp(devPhyId)
BootIP --> RID: hostIp_
note right
  优先级:
  1. HCCL_IF_IP 精确匹配
  2. HCCL_SOCKET_IFNAME 接口名匹配
  3. NIC类别启发式 (normal>docker>lo)
end note

RID -> RID: GetHostListenPort()
note right
  1. HCCL_HOST_SOCKET_PORT_RANGE 配置 -> INVALID
  2. HCCL_IF_BASE_PORT 配置 -> basePort + devPhyId
  3. 默认 -> INVALID (触发端口抢占)
end note

RID -> RID: ServerInit()
RID -> Socket: new Socket(SERVER, HOST_NIC)

alt 端口抢占模式 (端口=INVALID)
    RID -> PPM: ListenPreempt(socket, portRange, usePort)
    PPM -> PPM: 检查该IP是否已抢占端口
    alt 已抢占
        PPM -> Socket: Listen(usePort) + Ref()
    else 未抢占
        loop 遍历端口范围 [60000, 60015]
            PPM -> Socket: Listen(port)
            alt 成功
                PPM -> PPM: 记录 (ip -> (port, refcount))
            end
        end
    end
    PPM --> RID: usePort
else 固定端口模式
    RID -> Socket: Listen(port)
end

RID -> RID: GetRootHandle(rootHandle)
note right
  填充: ip, listenPort, netMode=HDC
  identifier = "<ip>_<port>_<devPhyId>_<timestamp>"
end note
RID --> GetRootInfo: rootHandle (填充完成)
GetRootInfo --> User: HcclRootInfo (rootHandle序列化到internal[4096])

== 服务器后台线程 ==

RID -> RIDS: new RankInfoDetectService(devPhyId, serverSocket, identifier, wlistInfo)
RID -> RIDS: thread -> Setup()  (detach后台线程)

RIDS -> RIDS: g_detectServerStatus_[port] = RUNNING

group 步骤1: GetConnections (接受连接)
    loop 接受 rankSize 个客户端连接
        RIDS -> Socket: GetStatus(timeout)
        Socket --> RIDS: connSocket (新连接)
        RIDS -> Agent: new SocketAgent(connSocket)
        RIDS -> Agent: RecvMsg() -> agentId
        Agent --> RIDS: agentId (16字符rankId)
        RIDS -> RIDS: connSockets_[agentId] = connSocket
        RIDS -> Agent: RecvMsg() -> rankSize
        Agent --> RIDS: rankSize
        RIDS -> RIDS: VerifyRemoteRankSize (校验所有客户端一致)
    end
end

group 步骤2: GetRankTable (收集本地表)
    loop 每个已连接客户端
        RIDS -> Agent: RecvMsg() -> rankInfoMsg
        Agent --> RIDS: rankInfoMsg
        note right
          BinaryStream: [rankTable数据][step(u32)]
        end note
        RIDS -> RIDS: ParseRankTable(rankInfoMsg)
        RIDS -> RIDS: rankTable_.UpdateRankTable(localRankInfo)
    end
    RIDS -> RIDS: SortRankTable() (按rankId排序)
end

group 步骤3: BroadcastRankTable (广播全局表)
    RIDS -> Disp: new RankInfoDispather(this)
    RIDS -> Disp: BroadcastRankTable(connSockets_, rankTable_, failedAgentIdList_, step)
    
    Disp -> Disp: PrepareResource()
    note right
      1. 计算线程数 = clamp(rankNum/512, 1, 4)
      2. 创建epoll handle
      3. 序列化全局表: BinaryStream
         [rankTable数据][step][failedAgentIdList]
      4. 建立 fdHandleToFdContextMap_
    end note
    
    Disp -> Disp: ProcessSend()
    
    group SendOnce (首次同步发送)
        loop 每个socket
            Disp -> Socket: ISend(header) + ISend(body)
            alt 发送完成
                Disp -> Disp: sendDoneCount_++
            else 未完成
                Disp -> Socket: epoll_ctl ADD (EPOLLOUT|EPOLLET|EPOLLONESHOT)
            end
        end
    end
    
    loop epoll_wait 循环
        Disp -> Disp: HrtRaWaitEventHandle(epoll, timeout=100ms)
        alt 有就绪事件
            loop 每个就绪事件
                Disp -> Disp: taskQueue_.push(ProcessOneSendEvent)
                Disp -> Disp: WakeWorker()
            end
        end
        
        group 工作线程 (RunWorkerThread)
            loop 取任务执行
                Disp -> Disp: GetTask()
                Disp -> Socket: SendState::Send(socket)
                note right
                  先发header(u64=bodyLen)
                  再发body(全局表数据)
                  非阻塞ISend
                end note
                alt 发送完成
                    Disp -> Disp: sendDoneCount_++
                else 未完成
                    Disp -> Socket: epoll_ctl MOD (重新注册)
                end
            end
        end
        
        alt sendDoneCount_ == rankNum_ 或超时
            Disp -> Disp: 退出循环
        end
    end
    
    Disp -> Disp: CleanResource()
    Disp --> RIDS: 广播完成
end

RIDS -> RIDS: g_detectServerStatus_[port] = IDLE
RIDS -> Socket: Destroy()
RIDS -> PPM: Release(serverSocket)

@enduml
```

### 5.2 Worker 侧（客户端端）时序图

```plantuml
@startuml
title rank_info_detect Worker 侧（客户端端）流程时序图

actor "用户" as User
participant "HcclCommInitRootInfoV2\n(op_base_v2.cc)" as InitRootInfo
participant "RootInfoDetect\n(op_base_v2.cc)" as RootDetect
participant "RankInfoDetect\n(外观)" as RID
participant "RankInfoDetectClient\n(客户端)" as RIDC
participant "SocketAgent\n(消息帧)" as Agent
participant "Socket\n(Ra Socket)" as Socket
participant "RankInfoDetectService\n(服务器)" as RIDS

User -> InitRootInfo: HcclCommInitRootInfoV2(rootInfo)
InitRootInfo -> RootDetect: RootInfoDetect(nRanks, rank, rootHandle)

RootDetect -> RID: new RankInfoDetect()
RootDetect -> RID: SetupAgent(rankSize, rankId, rootHandle)

== 初始化阶段 ==

RID -> RID: GetBootstrapIp(devPhyId) -> hostIp_
RID -> RID: ClientInit(rootHandle)
note right
  serverIp = rootHandle.ip
  serverPort = rootHandle.listenPort
  tag = RANK_INFO_DETECT_TAG + identifier + port
end note
RID -> Socket: new Socket(CLIENT, HOST_NIC, tag)

RID -> RIDC: new RankInfoDetectClient(devPhyId, rankSize, rankId, clientSocket)
RID -> RIDC: Setup(rankTable_)

== 构建本地 Rank 表 ==

RIDC -> RIDC: ConstructRankTable(localRankTable)
alt rankSize == 1
    RIDC -> RIDC: ConstructSingleRank()
else rankSize > 1
    alt /etc/hccl_rootinfo.json 存在
        RIDC -> RIDC: 解析 JSON
        RIDC -> RIDC: CheckRootInfoJson (校验version="2.0")
        RIDC -> RIDC: GetLocalDevInfoJson (匹配deviceId)
        RIDC -> RIDC: Deserialize -> localRankTable
    else 调用 TopoAddrInfoGet
        RIDC -> RIDC: TopoAddrInfoGet(devPhyId) -> localRankTable
    end
end

RIDC -> RIDC: SocketManager::ServerInitAll(localRankTable.ranks[0])
RIDC -> RIDC: HostListenPortDetect(rankInfo)
note right
  调用 PhyTopoBuilder::Build(topoPath)
  查询 PhyTopo 获取 host RDMA 链路
  设置 host 监听端口
end note

== 连接服务器 ==

RIDC -> RIDC: Connect()
RIDC -> Socket: Connect()  (连接 root ip:port)
RIDC -> RIDC: CheckStatus()
loop 轮询直到连接成功或超时
    RIDC -> Socket: GetStatus()
    Socket --> RIDC: OK / PENDING / ERROR
    alt 连接成功
        RIDC -> RIDC: 退出轮询
    else 超时
        RIDC -> RIDC: sleep(WAIT_ERROR_BROADCAST_TIME=20s)
        note right
          等待服务器广播
          "last words"(failedAgentIdList)
        end note
    end
end

== 发送本地信息 ==

RIDC -> Agent: new SocketAgent(clientSocket_)

group 步骤1: 发送 agentId
    RIDC -> Agent: SendMsg(agentId, len)
    note right
      agentId = 16字符零填充rankId
      帧格式: [u64 len][agentId]
    end note
    Agent -> Socket: Send(len) + Send(agentId)
    Socket -> RIDS: [agentId]
end

group 步骤2: 发送 rankSize
    RIDC -> Agent: SendMsg(&rankSize, sizeof(u32))
    Agent -> Socket: Send(len) + Send(rankSize)
    Socket -> RIDS: [rankSize]
end

group 步骤3: 发送本地 Rank 表
    RIDC -> RIDC: 序列化 localRankTable -> BinaryStream
    note right
      [rankTable数据][step(u32=0)]
    end note
    RIDC -> Agent: SendMsg(data, dataLen)
    Agent -> Socket: Send(len) + Send(data)
    Socket -> RIDS: [localRankTable][step]
end

== 接收全局 Rank 表 ==

group 步骤4: 接收广播全局表
    RIDC -> RIDC: RecvRankTable()
    RIDC -> Agent: RecvRankTableMsg(rankInfoMsg)
    Agent -> Socket: Recv(len) + Recv(body)
    Socket --> Agent: [globalRankTable][step][failedAgentIdList]
    Agent --> RIDC: rankInfoMsg
    
    RIDC -> RIDC: ParseRankTable(rankInfoMsg)
    note right
      反序列化 BinaryStream:
      [RankTableInfo][step(u32)][failedAgentIdList(string)]
    end note
end

== 验证 ==

group 步骤5: 验证全局表
    RIDC -> RIDC: VerifyRankTable()
    note right
      1. rankCount 校验 (== rankSize_)
      2. rankTable_.Check() 数据完整性
      3. VerifyTlsConsistency() TLS一致性
         - 所有rank的tlsStatus必须一致
         - 不一致则分组报告:
           enable ranks / disable ranks / unknown ranks
    end note
end

RIDC -> RIDC: TearDown()

== 等待完成并获取结果 ==

RootDetect -> RID: WaitComplete(rootHandle.listenPort, IDLE)
note right
  轮询 g_detectServerStatus_[port]
  直到 IDLE 或 ERROR 或超时
  (1ms sleep 间隔)
end note

RootDetect -> RID: GetRankTable(rankTable)
RID --> RootDetect: rankTable (全局RankTableInfo)

RootDetect -> RootDetect: 创建 HcclCommunicator(rankTable)
RootDetect --> InitRootInfo: 返回
InitRootInfo --> User: HcclCommunicator*

@enduml
```

### 5.3 服务器-客户端消息交换协议时序图

```plantuml
@startuml
title rank_info_detect 消息交换协议时序图

participant "Root Server\n(RankInfoDetectService)" as Server
participant "Worker Client\n(RankInfoDetectClient)" as Client
participant "SocketAgent\n(帧封装)" as Agent_S
participant "SocketAgent\n(帧封装)" as Agent_C
participant "Dispatcher\n(广播)" as Disp

== 连接建立 ==
Client -> Server: Socket::Connect(ip, port)
Server -> Server: GetStatus() -> 接受连接 (connSocket)

== 步骤1: 发送 agentId ==
Client -> Agent_C: SendMsg(agentId, 16字节)
Agent_C -> Agent_C: [u64 len=16][agentId]
Agent_C -> Server: Socket::Send
Server -> Agent_S: RecvMsg()
Agent_S -> Agent_S: 读8字节len, 读16字节payload
Agent_S --> Server: agentId
Server -> Server: connSockets_[agentId] = connSocket

== 步骤2: 发送 rankSize ==
Client -> Agent_C: SendMsg(&rankSize, 4字节)
Agent_C -> Server: [u64 len=4][rankSize]
Server -> Agent_S: RecvMsg() -> rankSize
Server -> Server: VerifyRemoteRankSize()

== 步骤3: 发送本地 Rank 表 ==
Client -> Agent_C: SendMsg(BinaryStream)
note right
  BinaryStream内容:
  [RankTableInfo序列化数据]
  [step = 0 (u32)]
end note
Agent_C -> Server: [u64 len][data]
Server -> Agent_S: RecvMsg() -> rankInfoMsg
Server -> Server: ParseRankTable()
Server -> Server: rankTable_.UpdateRankTable(local)

note over Server
  服务器收集所有客户端的本地表后:
  1. SortRankTable (按rankId排序)
  2. 准备全局表广播
end note

== 步骤4: 广播全局 Rank 表 (所有客户端同时) ==
Server -> Disp: BroadcastRankTable(connSockets_, rankTable_, failedAgentIdList_, step=1)

Disp -> Disp: PrepareResource()
note right
  序列化全局表:
  [RankTableInfo序列化数据]
  [step = 1 (u32)]
  [failedAgentIdList (string)]
end note

par 并行广播给所有客户端
    Disp -> Client: SendState::Send(socket_i)
    note right
      帧格式(非阻塞ISend):
      [u64 header=bodyLen][body]
      epoll驱动 EPOLLOUT
    end note
else
    Disp -> Client: SendState::Send(socket_j)
else
    Disp -> Client: SendState::Send(socket_k)
end

Client -> Agent_C: RecvMsg()
Agent_C -> Agent_C: 读8字节len, 读len字节payload
Agent_C --> Client: rankInfoMsg
Client -> Client: ParseRankTable()
note right
  反序列化:
  [RankTableInfo][step=1][failedAgentIdList]
end note

== 步骤5: 客户端验证 ==
Client -> Client: VerifyRankTable()
note right
  - rankCount == rankSize ?
  - Check() 数据完整性
  - TLS一致性检查
end note

@enduml
```

---

## 6. 架构元素交互流程

### 6.1 整体 Root-Worker 引导流程

整个模块采用**带外引导的 Root-Worker 模式**：

1. **Root rank（rank 0）** 调用 `HcclGetRootInfoV2` → `RankInfoDetect::SetupServer`：
   - 确定自己的 host IP（`GetBootstrapIp`）和监听端口（`GetHostListenPort`）。
   - 填充 `HcclRootHandleV2`（`{ip, listenPort, netMode=HDC, identifier}`）。
   - 启动后台服务器线程（`RankInfoDetectService`）接受连接。
   - 将 `HcclRootHandleV2` 返回给用户（序列化到 `HcclRootInfo.internal[4096]`）。

2. **用户将 `HcclRootInfo` 分发**给所有 worker rank（通过 MPI、文件或任何带外机制 — 不属于本模块）。

3. **Worker rank**（以及 root rank 自身，它也是自己服务器的客户端）调用 `HcclCommInitRootInfoV2` / `HcclCommInitRootInfoConfig` → `RootInfoDetect` → `RankInfoDetect::SetupAgent`：
   - 连接到 root 的 `{ip, listenPort}`。
   - 发送本地 rank 信息。
   - 接收全局 rank 表。

4. **Root rank 也调用 `SetupAgent`**（它是自己服务器的客户端）。所有客户端完成后，调用方通过 `WaitComplete(listenPort, IDLE)` 轮询静态 `g_detectServerStatus_` 映射，直到后台服务器线程发出完成信号。

5. **关键非对称性**：Root 在后台分离线程中运行*服务器*，同时充当*客户端*。Worker 只运行*客户端*。服务器聚合收集；每个客户端贡献一个本地表并接收一个全局表。

### 6.2 类间调用关系

| 调用方 | 被调用方 | 调用目的 |
|---|---|---|
| `RankInfoDetect` | `GetBootstrapIp` | 获取本地 host IP |
| `RankInfoDetect` | `PreemptPortManager` | 端口抢占/释放 |
| `RankInfoDetect` | `HostSocketHandleManager` | 创建 socket handle |
| `RankInfoDetect` | `Socket` | 创建 SERVER/CLIENT socket |
| `RankInfoDetect` | `RankInfoDetectService` | 创建并启动服务器后台线程 |
| `RankInfoDetect` | `RankInfoDetectClient` | 创建并调用 `Setup` |
| `RankInfoDetectService` | `SocketAgent` | 接收客户端消息（帧协议） |
| `RankInfoDetectService` | `RankInfoDispather` | 创建并调用广播 |
| `RankInfoDetectService` | `PreemptPortManager` | 释放端口 |
| `RankInfoDetectClient` | `SocketAgent` | 发送/接收消息 |
| `RankInfoDetectClient` | `SocketManager` | `ServerInitAll` |
| `RankInfoDetectClient` | `PhyTopoBuilder`/`PhyTopo` | `HostListenPortDetect` |
| `RankInfoDispather` | `Socket` | `ISend`（非阻塞发送） |
| `RankInfoDispather` | `BinaryStream` / `RankTableInfo::GetBinStream` | 序列化全局表 |
| `SocketAgent` | `Socket::Send` / `Socket::Recv` | 底层 socket 操作 |
| `PreemptPortManager` | `Socket::Listen` / `Socket::StopListen` | 端口监听管理 |

### 6.3 服务器生命周期状态机

服务器通过静态 `UniversalConcurrentMap<u32, volatile u32> RankInfoDetect::g_detectServerStatus_`（按监听端口索引）跟踪生命周期：

```plantuml
@startuml
title 服务器生命周期状态机

[*] --> IDLE : 初始状态

IDLE --> RUNNING : SetupServer() 启动后台线程

RUNNING --> IDLE : 正常完成\n(GetConnections + GetRankTable + BroadcastRankTable)
RUNNING --> ERROR : 异常发生\n(EXCEPTION_CATCH 捕获)

IDLE --> [*] : WaitComplete() 检测到 IDLE\n(调用方继续)
ERROR --> [*] : WaitComplete() 检测到 ERROR\n(调用方抛出异常)

note right of RUNNING
  状态值:
  IDLE = 0
  RUNNING = 1
  ERROR = 2
  存储于 g_detectServerStatus_[port]
  WaitComplete 按 1ms 间隔轮询
end note

@enduml
```

---

## 7. 关键输入输出

### 7.1 模块整体输入输出

| 方向 | 内容 | 说明 |
|---|---|---|
| **输入** | `devPhyId` / `devLogicId` | 来自设备 |
| **输入** | `rankSize` + `rankId` | 来自调用方 |
| **输入** | `HcclRootHandleV2` | IP/port/identifier，由用户带外提供（worker 侧） |
| **输入** | 环境配置 | `HCCL_HOST_SOCKET_PORT_RANGE`、`HCCL_IF_BASE_PORT`、`HCCL_IF_IP`、`HCCL_SOCKET_IFNAME`、`HCCL_WHITELIST_FILE` 等 |
| **输入** | `/etc/hccl_rootinfo.json` 或 `TopoAddrInfoGet` | 本地 rank 信息来源 |
| **输出**（Root 侧） | `HcclRootHandleV2` | 填充后由用户分发给 worker |
| **输出**（所有 rank） | `RankTableInfo` | 组装的全局 rank 表 |

### 7.2 各组件输入输出

| 组件 | 输入 | 输出 |
|---|---|---|
| **RankInfoDetect** | `devPhyId`、`rootHandle`（或 `rankSize`+`rankId`+`rootHandle`） | `RankTableInfo`（通过 `GetRankTable`） |
| **RankInfoDetectService** | `serverSocket`、`identifier`、`wlistInfo` | 填充并广播的 `RankTableInfo` |
| **RankInfoDetectClient** | `rankSize`、`rankId`、`clientSocket` | 接收的 `RankTableInfo`（通过 `Setup` 参数） |
| **RankInfoDispather** | `connSockets`、`clusterInfo`、`failedAgentIdList`、`step` | 向所有 socket 扇出发送全局表 |
| **SocketAgent** | `data` + `dataLen`（发送）或 `msg` 缓冲区（接收） | 帧封装/解封装后的消息 |
| **PreemptPortManager** | `listenSocket`、`portRange` | `usePort`（抢占到的端口） |
| **bootstrap_ip** | `devPhyId` | `IpAddress`（本地 host IP） |

### 7.3 关键数据结构

| 数据结构 | 说明 |
|---|---|
| `HcclRootHandleV2` | 带外引导令牌：`ip[64]`、`listenPort`、`netMode`、`identifier[128]`。在 root 和 worker 间传递。 |
| `RankTableInfo` | 全局拓扑表：`version`、`rankCount`、`ranks[]`（`NewRankInfo`）、`detour`。 |
| `NewRankInfo` | 每 rank 信息：`rankId`、`deviceId`、`localId`、`replacedLocalId`、`devicePort`、`hostPort`、`rankLevelInfos[]`、`controlPlane`、`tlsStatus`。 |
| `RaSocketWhitelist` | Socket 白名单：`remoteIp`、`connLimit`、`tag`。 |
| `IpPortRef` | 端口引用计数映射：`<ipStr, <port, refCount>>`。 |

### 7.4 关键常量

| 常量 | 值 | 说明 |
|---|---|---|
| `HOST_CONTROL_BASE_PORT` | 60000 | 控制面起始端口 |
| 端口范围 | [60000, 60015] | 默认端口抢占范围 |
| `MAX_BUFFER_LEN` | 100MB (100*1024*1024) | 最大消息长度 |
| `WAIT_ERROR_BROADCAST_TIME` | 20秒（生产）/ 1秒（测试） | 连接超时后等待服务器广播的睡眠时间 |
| `SOCKET_ACCEPT_TIMEOUT` | 60秒 | 服务器 Accept 最大超时 |
| `DEFAULT_THREAD_NUM` | 1 | Dispatcher 默认线程数 |
| `MAX_THREAD_NUM` | 4 | Dispatcher 最大线程数 |
| `RANK_CAPACITY_PER_THREAD` | 512 | 每线程处理的 rank 容量 |
| `EPOLL_TIMEOUT_MS` | 100ms | epoll 等待超时 |
| `LAST_EPOLL_TIMEOUT_MS` | 5ms | 最后一轮 epoll 超时 |
| `HOST_SOCKET_CONN_LIMIT` | 8 | 白名单连接限制 |
| `IP_ADDRESS_BUFFER_LEN` | 64 | IP 地址缓冲区长度 |
| `ROOTINFO_INDENTIFIER_MAX_LENGTH` | 128 | 标识符最大长度 |

---

## 8. 网络通信模型

### 8.1 Socket 与端口

- 通信通过 **host NIC**（`NicType::HOST_NIC_TYPE`）使用 HCCP "Ra" socket 进行。
- Socket handle 由 `HostSocketHandleManager::GetInstance().Create(devPhyId_, hostIp_)` 获取。
- **默认控制面端口范围**：`[60000, 60015]`（`HOST_CONTROL_BASE_PORT` = 60000）。
- 端口选择逻辑（`GetHostListenPort`）：
  1. 若配置 `HCCL_HOST_SOCKET_PORT_RANGE` → 返回 `HCCL_INVALID_PORT`（触发 `PreemptPortManager` 轮询）。
  2. 若配置 `HCCL_IF_BASE_PORT` → `listenPort = basePort + devPhyId_`。
  3. 默认 → `HCCL_INVALID_PORT` → `PreemptPortManager` 轮询 `[60000, 60015]`。

### 8.2 端口抢占机制（PreemptPortManager）

- 按 `deviceLogicId` 的单例（`GetInstance(deviceLogicId)`，由 `static instance[MAX_MODULE_DEVICE_NUM=65]` 支撑）。
- `ListenPreempt`：对于给定 IP，若该 IP 已抢占端口，则**复用**（调用 `listenSocket->Listen(usePort)` 并 `Ref()`）。否则遍历端口范围尝试 `listenSocket->Listen(port)` 直到成功；记录 `(ip -> (port, refcount))`。
- `Release`：`Unref()`；仅当 refcount 降为 0 时 `StopListen()` 并删除 IP 条目。
- 支持按 `NicType` 分键的 `PEER`（host nic）和 `HDC`（device nic）两种网络模式映射。
- 通过 `preemptMutex_` 保证线程安全。

### 8.3 引导 IP 解析（bootstrap_ip）

`GetBootstrapIp(devPhyId)` 解析本地 host IP，缓存在 `UniversalConcurrentMap<u32, IpAddress> bootstrapIps` 中：

1. 通过 `HrtGetHostIf(devPhyId)` 获取 host 网络接口。
2. 若启用白名单，按白名单文件（`HCCL_WHITELIST_FILE`）过滤接口。
3. `FindLocalHostIp` 优先级：
   - a. `HCCL_IF_IP` 环境变量 → 精确 IP 匹配（`FindHostIpbyControlIfIp`）。
   - b. `HCCL_SOCKET_IFNAME` 环境变量 → 接口名前缀匹配（`FindHostIpByIfName`），先尝试 IPv4 再 IPv6。
   - c. NIC 类别启发式：将接口分类为 `normal`/`docker`/`lo`，按优先级选择第一个（`FindHostIPByNicClass`）。

### 8.4 消息帧协议（SocketAgent）

`SocketAgent` 在原始 `Socket::Send`/`Recv` 之上实现**长度前缀帧协议**：

- **发送**（`SendMsg`）：`[u64 dataLen (8字节)][payload (dataLen字节)]`。
- **接收**（`RecvMsg`）：先读 8 字节长度，校验 `0 < len <= MAX_BUFFER_LEN`（100MB），再读 `len` 字节负载。

### 8.5 高层消息交换协议

客户端与服务器之间的交换遵循固定的多步协议，每个 `SocketAgent` 消息为一个帧块：

| 步骤 | 方向 | 内容 | 通道 |
|---|---|---|---|
| 1 | Client → Server | `agentId`（16字符零填充 rankId 字符串，≤256字节） | `SocketAgent::SendMsg` |
| 2 | Client → Server | `rankSize`（u32，4字节） | `SocketAgent::SendMsg` |
| 3 | Client → Server | 本地 rank 表二进制流：`[rankTable数据][step(u32)]` | `SocketAgent::SendMsg` |
| 4 | Server → 所有Client（广播） | 全局 rank 表二进制流：`[rankTable数据][step(u32)][failedAgentIdList]` | `RankInfoDispather`（epoll，帧：`[u64 bodyLen][body]`） |

> 注：`step`（`currentStep_`）为序列号，确保客户端与服务器间的协议阶段同步。服务器从 step 0 开始，收集后递增为 1；客户端从 step 0 开始，发送后递增为 1。
>
> 广播消息使用与 `SocketAgent` **不同的帧格式**：`SendState` 通过 `socket->ISend`（非阻塞）直接发送 `[u64 header=bodyLen][body]`，由 epoll `EPOLLOUT | EPOLLET | EPOLLONESHOT` 事件驱动。

### 8.6 Dispatcher 广播机制（RankInfoDispather）

- `BroadcastRankTable` → `PrepareResource` + `ProcessSend`。
- `PrepareResource`：计算线程数 = `clamp(rankNum/512, 1, 4)`；创建 epoll handle；通过 `BinaryStream` 序列化全局表（`GetBinStream` + `<< step` + `<< failedAgentIdList`）；建立 `fdHandleToFdContextMap_`（每个 socket → `FdContext{socket, SendState}`）。
- `ProcessSend`：
  1. `SendOnce` — 同步尝试向所有 socket 发送一次；未完全发送的加入 epoll（`EPOLLOUT_LET_ONESHOT`）。
  2. 循环 `HrtRaWaitEventHandle`（epoll_wait），超时 `EPOLL_TIMEOUT_MS`（100ms）/ 最后一轮 `LAST_EPOLL_TIMEOUT_MS`（5ms）。
  3. 每个就绪事件，将 `ProcessOneSendEvent` 任务推入 `taskQueue_`，唤醒工作线程。
  4. 工作线程（`RunWorkerThread`，命名 "Hccl_RunWorker"）弹出任务调用 `SendState::Send`（先 header 后 body，通过 `ISend`），未完成则用 `EPOLL_CTL_MOD` 重新注册 epoll，完成则 `sendDoneCount_++`。
  5. 当 `sendDoneCount_ == rankNum_` 或超时时终止。
- 同步机制：`wakeMutex_` + `wakeManager_` 条件变量用于工作线程唤醒/等待；`taskQueueMutex_` 保护任务队列；`fdHandleMapMutex_` 保护 fd 映射；`stop_` 原子量用于错误关闭。

---

## 9. 设计模式

1. **外观 / 编排器模式** — `RankInfoDetect` 是外观，通过 `SetupServer`/`SetupAgent` 隐藏服务器与客户端的复杂性，委托给 `RankInfoDetectService` 和 `RankInfoDetectClient`。

2. **Client-Server 模式（请求-响应 + 广播）** — `RankInfoDetectService`（服务器）vs `RankInfoDetectClient`（客户端），数据流为 gather-then-broadcast（类似 reduce-scatter）。

3. **Master/Worker 引导模式** — 带外 `HcclRootHandleV2` 分发；root 同时是自己服务器的 worker-client。

4. **Dispatcher / 生产者-消费者 + 线程池模式** — `RankInfoDispather` 使用固定工作线程池，由任务队列喂入，条件变量同步，结合 **epoll（Reactor 模式）** 实现可扩展的非阻塞扇出发送。（`EPOLLOUT | EPOLLET | EPOLLONESHOT` 避免共享 fd 上的惊群效应。）

5. **单例模式（按设备）** — `PreemptPortManager::GetInstance(deviceLogicId)` 从静态数组返回按逻辑设备的单例；`bootstrapIps` 为进程级并发映射缓存。

6. **引用计数模式** — `PreemptPortManager` 使用 `Referenced` 在同一 IP 上的多个进程间共享抢占端口。

7. **长度前缀帧协议（协议层）** — `SocketAgent` 将传输（`Socket::Send/Recv` 固定字节）与消息帧（`[len][payload]`）分离。

8. **异常安全 / RAII** — 析构函数（`~RankInfoDetectService`、`~RankInfoDetectClient`、`~RankInfoDispather`）调用 `TearDown`/`CleanResource`，包装在 `DECTOR_TRY_CATCH` 中；后台服务器线程用 `EXCEPTION_CATCH` 包装并通过并发状态映射报告状态。

9. **超时 + "遗言" 机制** — 连接超时时，客户端睡眠 `WAIT_ERROR_BROADCAST_TIME`（20秒），让服务器仍能向存活的客户端广播 `failedAgentIdList`；服务器跟踪从未连接的 rank 的 `failedAgentIdList_`。

10. **验证 / 校验模式** — `VerifyRemoteRankSize`（所有客户端报告相同 rankSize）、`VerifyRankTable`（rankCount 匹配 + `Check()`）、`VerifyTlsConsistency`（所有 rank 的 TLS 开关必须一致，不一致则分组报告 enable/disable/unknown ranks）。

---

## 10. 外部调用入口

本模块由 HCCL v2 入口层 **`src/legacy/ascend950/framework/entrance/op_base/op_base_v2.cc`** 独家消费：

| 外部函数 | 行号 | 说明 |
|---|---|---|
| `HcclGetRootInfoV2` | `op_base_v2.cc:504-534` | **Root 入口**。创建 `RankInfoDetect`，调用 `SetupServer(rootHandle)`，将 `HcclRootHandleV2` 复制到 `HcclRootInfo.internal` 供用户分发。 |
| `RootInfoDetect` | `op_base_v2.cc:1646-1671` | **Worker 入口**。创建 `RankInfoDetect`，调用 `SetupAgent(nRanks, rank, rootHandle)`，然后 `WaitComplete`，最后 `GetRankTable(rankTable)`。 |
| `CommInitRootInfo` | `op_base_v2.cc:1673` | 调用 `RootInfoDetect`，然后用结果 `rankTable` 创建并初始化 `HcclCommunicator`。 |
| `HcclCommInitRootInfoV2` | `op_base_v2.cc:1750` | 公共 API；反序列化 `HcclRootInfo` → `HcclRootHandleV2`，调用 `CommInitRootInfo`。 |
| `HcclCommInitRootInfoConfig` / `HcclCommInitRootInfoConfigV2` | `op_base_v2.cc:1788/1815` | 基于配置的公共 API；调用 `RootInfoDetect` 然后 `CreateCommConfigRootInfo`。 |

**两个公共入口点**为 `HcclGetRootInfoV2`（root）和 `HcclCommInitRootInfoV2`/`HcclCommInitRootInfoConfig`（worker，包括 root-as-worker）。

单元测试位于 `test/legacy/ut/framework/topo/rank_info_detect/`（`ut_rank_info_detect.cc`、`ut_rank_info_detect_service.cc`、`ut_rank_info_detect_client.cc`、`ut_rankinfo_dispatcher.cc`）。

---

## 11. 总结

`rank_info_detect` 模块是 HCCL 拓扑发现的引导子系统，采用 **Root/Worker + Client/Server** 架构实现分布式 rank 信息的收集与全局 rank 表的构建分发。

**核心流程**：
1. **Root rank** 启动服务器，通过 `GetBootstrapIp` 获取本地 IP，通过 `PreemptPortManager` 抢占端口，填充 `HcclRootHandleV2` 供带外分发。
2. **所有 rank**（含 root）作为客户端连接服务器，通过 `SocketAgent` 帧协议发送本地 rank 信息（agentId → rankSize → 本地 rank 表）。
3. **服务器**收集所有本地表后聚合排序，通过 `RankInfoDispather`（epoll + 线程池 Reactor 模式）并发广播全局 rank 表。
4. **客户端**接收并验证全局表（rankCount 校验、数据完整性、TLS 一致性）。

**设计亮点**：外观模式隐藏 server/client 复杂性、端口抢占 + 引用计数支持同主机多进程共享、epoll + EPOLLONESHOT 避免惊群、长度前缀帧协议分离传输与消息边界、"遗言"机制处理部分失败、完整的 TLS 一致性验证。产出的全局 `RankTableInfo` 是后续 `new_topo_builder` 构建拓扑图和通信运行时初始化的基础输入。
