# ClusterMonitor 集群心跳检测功能说明

---

## 1. 功能描述

`ClusterMonitor` 是 HCCL（华为集合通信库）在 `coll_communicator_mgr/dfx` 路径下的集群级心跳监控模块，主要用于 **在集合通信域（Communicator）建立后，对所有参与节点进行可达性与存活状态的持续探测和异常扩散**。

核心能力包括：

1. **节点 UID 标识**：将每个 Rank 通过 `netInstId + localId` 编码为唯一的 `ClusterUIDType`（最大 2048 字节），用于跨层（device / server / pod / superPod）标识节点。
2. **双 Ring 建链**：在每个 `netLayer` 平面内，对节点按 `localId` 或 `netInstId` 排序后构成 Ring 拓扑；每个 Rank 与环上"左手"和"右手"两个邻居建立心跳 socket 连接（仅 2 个节点时只连一个邻居）。
3. **异步建链**：每个远端 UID 启动独立线程 `CreateLinkWithRemotePonit` 进行 `SocketCreate` + 状态轮询，受 `HCCL_CONNECT_TIMEOUT` 控制超时。
4. **周期心跳收发**：后台 `MonitorThread` 以 `BROADCAST_INTERVAL` 周期遍历所有 socket，先 `SocketSendNb` 发心跳再 `SocketRecvNb` 收心跳；每 `HEARTBEAT_COUNT` 个周期累加 `lostNum`，达到 `HCCL_LOST_THRESHOLD`（30s）即判定 `LOST`。
5. **异常状态传播**：节点 `LOST` 或 `CQE_ERR` 状态通过 Ring 链路向其他邻居广播（`SetStatus` → `errRankQueue_` → `ProcessExceptionEvent` → `SendFrame`）。
6. **错误信息上抛**：通过 `__attribute__((constructor))` 注册的 `GetCqeErrInfoFromTaskException` 回调，将 AICPU/CCU 任务的 CQE 错误归集到 `cqeErrInfo_`，并以 `SetStatus(..., CLUSTER_MONITOR_CQE_ERR, true)` 触发广播；查询接口 `GetErrStatusVecFromCluserMonitor` 按优先级（CQE_ERR > LOST）格式化错误描述返回给上层。

模块整体属于 DFX（Design For X）范畴，是 HCCL 在集群级提供"进程卡住 / 网络断连 / 对端 CoreDump"可观测性的关键组件。

---

## 2. 目录描述

```
cluster_monitor/
├── CMakeLists.txt          # 构建脚本，仅将 cluster_monitor.cc 加入 hcomm 目标
├── cluster_monitor.h       # 类与数据结构定义（ClusterMonitor、Frame、SockCtx、UID 等）
└── cluster_monitor.cc      # 模块实现，包含心跳主线程、异步建链、收发帧、异常处理
```

**目录特征**：

- 位于 `coll_communicator_mgr/dfx/`，隶属 DFX 监控类功能；
- 模块自治：单例（`GetInstance(u32 deviceId)`），不依赖目录内其它文件；
- 依赖外部：`ring_buffer`、`reference_map`、`hcclCommSocket`、`hccl_communicator`、`hcclCommDfx`、`coll_comm`、`log`、`comm_addr_logger` 等。

---

## 3. 流程描述（Mermaid 时序图）

### 3.1 整体注册 / 建链 / 心跳 / 注销主流程

```mermaid
sequenceDiagram
    autonumber
    actor Caller as 外部调用方
    participant Mgr as CollCommMgr
    participant CM as ClusterMonitor(单例)
    participant MT as MonitorThread<br/>(Hccl_HeartBeat)
    participant LT as LinkThread<br/>(hb<UID>)
    participant Sock as Socket层
    participant Peer as 对端Rank

    %% ===== 注册阶段 =====
    rect rgb(230, 245, 255)
    Note over Caller, CM: 注册阶段
    Caller->>Mgr: RegisterToClusterMonitor(comm)
    Mgr->>CM: GetInstance(deviceId)
    CM->>CM: GetRemEndpointDescs<br/>(遍历 netLayer,收集 UID 上下文)
    CM->>CM: GetConnectRank<br/>(排序 + 双Ring)
    CM->>CM: clusterLinkContext_[commId].push(...)
    alt 首次注册
        CM->>MT: RunMonitorThread()
    end
    end

    %% ===== 异步建链 =====
    rect rgb(255, 248, 230)
    Note over MT, Sock: 异步建链阶段
    MT->>LT: CreateHBLinksAsync<br/>→ new thread(CreateLinkWithRemotePonit)
    LT->>Sock: SocketCreate(socketDesc)
    loop 轮询直到完成 / 超时
        LT->>Sock: SocketGetStatus
        Sock-->>LT: CONNECTING / OK / TIMEOUT
    end
    LT->>Sock: recvBuffer.Init(frameSize*BASE_NUMBER)
    LT->>CM: monitorLinkStatusMap_[rem]=COMPLETED<br/>uid2SocketRefMap_.insert(rem, ctx)<br/>commIdMap_[commId][rem]=true
    end

    %% ===== 心跳阶段 =====
    rect rgb(230, 255, 230)
    Note over MT, Peer: 心跳阶段(BROADCAST_INTERVAL 周期)
    loop 每个周期
        MT->>Sock: SocketSendNb(heartbeat frame)
        MT->>Sock: SocketRecvNb(parse frame)
        Sock-->>MT: compSize / frame
        alt 收包且非 OK
            MT->>CM: ParseFrame → SetStatus(crimer, informer, status)
            CM->>CM: errRankQueue_.push(crimer)
        end
        alt lostNum >= threshold
            MT->>CM: SetStatus(rem, myRank, LOST)
        end
        MT->>CM: ProcessExceptionEvent()
        CM->>Peer: SendFrame(广播给除 informer 外的邻居)
    end
    end

    %% ===== 注销 / 析构 =====
    rect rgb(255, 230, 230)
    Note over Caller, CM: 注销 / 析构阶段
    Caller->>CM: UnRegisterToClusterMonitor(collComm)
    CM->>CM: clusterLinkContext_.erase(commId)
    CM->>Sock: SocketDestroy / erase refMap
    alt commIdMap_.empty()
        CM->>MT: DeInit() → clusterMonitorThreadFlag_=false<br/>→ join monitor thread
    end
    end
```

### 3.2 CQE 异常上抛与广播时序

```mermaid
sequenceDiagram
    autonumber
    participant Cb as Task异常回调<br/>(AICPU/CCU)
    participant Init as ClusterMonitorCallBackInit
    participant CM as ClusterMonitor
    participant MT as MonitorThread
    participant Peer as Ring邻居

    rect rgb(240, 240, 255)
    Note over Init: 模块加载时(__attribute__((constructor)))
    Init->>Init: 注册 GetCqeErrInfoFromTaskException<br/>与 GetErrStatusVecFromCluserMonitor 回调
    end

    rect rgb(255, 245, 230)
    Note over Cb, CM: CQE 异常入口
    Cb->>CM: GetCqeErrInfoFromTaskException(remoteLocalId, status, eid, insId)
    CM->>CM: cqeErrInfo_ 赋值
    CM->>CM: SetStatus(myUID, remoteUID, CQE_ERR, true)
    CM->>CM: errRankQueue_.push(myUID)<br/>errStatusQueue_.push(frame)
    end

    rect rgb(230, 255, 230)
    Note over MT, Peer: MonitorThread 周期广播
    MT->>CM: ProcessExceptionEvent()
    loop errRankQueue_ 非空
        CM->>Peer: SendFrame(rem, crimer=myUID,<br/>informer=remoteUID, CQE_ERR)
    end
    end

    rect rgb(245, 245, 245)
    Note over CM: 上层查询错误
    Note right of CM: GetErrStatusVecFromCluserMonitor()<br/>按 CQE_ERR > LOST 优先级格式化字符串
    end
```

---

## 4. 数据描述（Mermaid 类图）

```mermaid
classDiagram
    direction LR

    %% ===== 枚举与辅助 =====
    class ClusterMonitorStatus {
        <<enum>>
        CLUSTER_MONITOR_OK
        CLUSTER_MONITOR_LOST
        CLUSTER_MONITOR_NOTIFY
        CLUSTER_MONITOR_CQE_ERR
        CLUSTER_MONITOR_OPRETRY_NOT_SUPPORT
        CLUSTER_MONITOR_STUCK
        CLUSTER_MONITOR_INCONSISTENT
    }

    class MonitorLinkStatus {
        <<enum>>
        MONITOR_LINK_NOT_START
        MONITOR_LINK_BUILDING
        MONITOR_LINK_COMPLETED
    }

    %% ===== UID 标识 =====
    class HcclClusterMonitorUID {
        +char id[2048]
        +operator==()
        +operator!=()
        +operator<()
    }

    class ClusterUIDCxt {
        +string netInstId
        +uint32_t localId
    }

    class UIDContext {
        +ClusterUIDType uid
        +uint32_t netLayer
        +uint32_t rankId
        +uint32_t localId
        +string netInstId
    }

    %% ===== 帧与 Socket =====
    class ClusterMonitorFrame {
        +ClusterUIDType src
        +ClusterUIDType dst
        +ClusterUIDType crimer
        +ClusterUIDType informer
        +ClusterMonitorStatus status
        +HcclUs TOARelative
        +HcclSystemTime TOASystem
        +char reserved[256]
    }

    class ClusterMonitorSocketCtx {
        +SocketDesc socketDesc
        +SocketHandle socketHandler
        +queue~ClusterMonitorFrame~ sendBuffer
        +u32 restSize
        +RingBuffer recvBuffer
        +u32 lostNum
        +bool newConn
    }

    class ErrorCqeInfo {
        +u32 cqeLocalId
        +u32 cqeRemoteLocalId
        +uint16_t cqeStatus
        +string cqeLocalEid
        +string cqeRemoteEid
        +string cqeRemoteInsId
        +string cqeLocalInsId
    }

    %% ===== FrameStatus(嵌套) =====
    class FrameStatus {
        +ClusterMonitorStatus status
        +ClusterUIDType informer
        +bool needBroadcast
    }

    %% ===== ClusterMonitor 类 =====
    class ClusterMonitor {
        +RegisterToClusterMonitor(comm)
        +UnRegisterToClusterMonitor(collComm)
        +FormatUID(ClusterUIDCxt)
        +GetUID(const ClusterUIDType&)
        +FormatConnTag(role, uidPair)
        +InsertClusterMonitorCxt(comm, remoteCtx, needConnectRank)
        +GetSamePlaneRank(comm, singlePlaneCtx, needConnectRank)
        +GetConnectRank(comm, needConnectRank, uidCtxs, netLayersVector)
        +CreateHBLinksAsync()
        +SetStatus(crimer, informer, status, needBroadcast)
        +MonitorThread()
        +RunMonitorThread()
        +SendFrame(dst, crimer, informer, status)
        +RecvFrame(rem)
        +ParseFrame(cmFrame, src)
        +DelErrorSocket()
        +ProcessExceptionEvent()
        +DeInit()
        +GetInstance(deviceId)$ static
        +GetCqeErrInfoFromTaskException(remoteLocalId, status, localEid, remoteEid, remoteInsId)
        +GetErrStatusVecFromCluserMonitor()
        +PrintEvents(keyEvents)
        +MakeErrMsg(keyEvents, errStatusVec)
        -GetRemEndpointDescs(comm, uidCtxs, netLayersVector)
        -GetRemEndpointDescsPerLayer(netLayer, comm, rankGraph, collComm, uidCtxs, rankIdsSet)
        -CreateTransportHandle(info)
        -CreateLinkWithRemotePonit(group, rem, ctx)
        -uid2SocketRefMap_ ReferenceMap~ClusterUIDType,ClusterMonitorSocketCtx~
        -uid2FrameStatusMap_ ReferenceMap~ClusterUIDType,FrameStatus~
        -monitorLinkStatusMap_ map~ClusterUIDType,MonitorLinkStatus~
        -commIdMap_ map~string, map~ClusterUIDType,bool~~
        -clusterLinkContext_ map~string, queue~pair~
        -linkThreadMap_ map~ClusterUIDType, thread~
        -errRankQueue_ queue~ClusterUIDType~
        -errStatusQueue_ queue~ClusterMonitorFrame~
        -cqeErrInfo_ ErrorCqeInfo
    }

    %% ===== 关系 =====
    ClusterMonitorFrame --> HcclClusterMonitorUID : src/dst/crimer/informer
    ClusterMonitorFrame --> ClusterMonitorStatus : status
    ClusterMonitorSocketCtx --> ClusterMonitorFrame : sendBuffer
    UIDContext --> HcclClusterMonitorUID : uid
    HcclClusterMonitorUID ..> ClusterUIDCxt : 由其构造
    FrameStatus --> ClusterMonitorStatus : status

    ClusterMonitor "1" o-- "*" FrameStatus : uid2FrameStatusMap_
    ClusterMonitor "1" o-- "*" ClusterMonitorSocketCtx : uid2SocketRefMap_
    ClusterMonitor "1" o-- "*" MonitorLinkStatus : monitorLinkStatusMap_
    ClusterMonitor "1" o-- "*" HcclClusterMonitorUID : commIdMap_/clusterLinkContext_/linkThreadMap_
    ClusterMonitor "1" o-- "*" ClusterMonitorFrame : errStatusQueue_
    ClusterMonitor "1" *-- "1" ErrorCqeInfo : cqeErrInfo_
    ClusterMonitor ..> MonitorLinkStatus : 嵌套枚举
    ClusterMonitor ..> FrameStatus : 嵌套结构
```

---

## 5. 接口描述

### 5.1 公共 API（对外）

| 接口 | 说明 |
|------|------|
| `static ClusterMonitor& GetInstance(u32 deviceId)` | 按 device 取模块单例（通过 `CollCommMgr` 间接持有）。 |
| `HcclResult RegisterToClusterMonitor(HcclComm comm)` | 注册一个通信域：建立 UID 上下文、计算 Ring 待连接集合、推入 `clusterLinkContext_` 等待后台建链；首次注册会启动 `MonitorThread`。 |
| `HcclResult UnRegisterToClusterMonitor(hccl::CollComm* collComm)` | 注销一个通信域：清空该 commId 在 `clusterLinkContext_`、`commIdMap_`、`monitorLinkStatusMap_`、`uid2SocketRefMap_` 中的引用计数；最后一个 commId 注销时触发 `DeInit`。 |
| `void GetCqeErrInfoFromTaskException(u32 remoteLocalId, uint16_t status, std::string localEid, std::string remoteEid, std::string remoteInsId)` | 由 AICPU/CCU CQE 错误回调调用，记录 CQE 错误并以广播形式扩散。 |
| `std::vector<std::string> GetErrStatusVecFromCluserMonitor()` | 排空 `errStatusQueue_`，按优先级（CQE_ERR > LOST）格式化错误描述，供上层查询。 |
| `HcclResult RunMonitorThread()` | 显式启动后台心跳线程（`MonitorThread`）。 |
| `HcclResult DeInit()` | 停止心跳线程、销毁 socket、清理所有内部容器；幂等。 |
| `void SetStatus(crimer, informer, status, needBroadcast=true)` | 设置 / 更新某节点的状态，必要时压入 `errRankQueue_` 触发广播。 |
| `ClusterUIDType FormatUID(ClusterUIDCxt cxt)` | 用 `netInstId/localId` 拼装 UID。 |
| `std::string FormatConnTag(role, uidPair)` | 生成形如 `HeartBeat_<src>_to_<dst>` 的 socket tag。 |

### 5.2 内部 / 私有接口

| 接口 | 说明 |
|------|------|
| `GetRemEndpointDescs / GetRemEndpointDescsPerLayer` | 从 `RankGraph` 枚举各 `netLayer` 全部 rank，生成 `UIDContext`，初始化 `uid2FrameStatusMap_`、`commIdMap_`。 |
| `InsertClusterMonitorCxt` | 给定对端 UID，查询 RankGraph 得到 link、devicePort，决策 SERVER/CLIENT 角色并构造 `SocketDesc`。 |
| `GetSamePlaneRank` | 同一平面按 Ring 拓扑选出左右邻居（size==2 时仅一个邻居）。 |
| `GetConnectRank` | 合并 netLayer=0 平面（按 `localId` 排序）与 `>=1` 平面（按 `netInstId` 排序），分别成环。 |
| `CreateHBLinksAsync` | 后台线程入口，遍历 `clusterLinkContext_` 为每个 remUID 启动 / 重启独立建链线程。 |
| `CreateLinkWithRemotePonit` | 单个 remUID 的建链线程入口：`SocketCreate` → 轮询 `SocketGetStatus` → 初始化 `recvBuffer` → 注册到 `uid2SocketRefMap_`。 |
| `CreateTransportHandle` | 包装 `SocketCreate`，避免重复创建。 |
| `SendFrame` / `RecvFrame` / `ParseFrame` | 心跳帧的非阻塞发送（含部分发送续传）、非阻塞接收（含环形缓冲区）、合法性校验与状态更新。 |
| `MonitorThread` | 后台主循环：`CreateHBLinksAsync` → 每 `HEARTBEAT_COUNT` 周期发心跳 + 累加 `lostNum` → 收心跳 → 处理 `lostNum` 超阈 → `ProcessExceptionEvent`。 |
| `DelErrorSocket` | 销毁 `errorSocket_` 中标记为异常的 socket。 |
| `ProcessExceptionEvent` | 消费 `errRankQueue_`，对所有"非 informer 且状态 OK"的邻居广播异常帧。 |
| `PrintEvents / MakeErrMsg` | 把 `ClusterMonitorFrame` 队列格式化为可读字符串向量。 |

### 5.3 跨模块回调注册（`__attribute__((constructor))`）

```cpp
ClusterMonitorCallBackInit() {
    RegisterGetAicpuCqeErrInfoCallBackHcomm(GetCqeErrInfoFromTaskException);
    RegisterGetCcuCqeErrInfoCallBackHcomm(GetCqeErrInfoFromTaskException);
    RegisterAicpuGetErrStatusVecCallBack(GetErrStatusVecFromCluserMonitor);
    RegisterCcuGetErrStatusVecCallBack(GetErrStatusVecFromCluserMonitor);
}
```

模块在加载时即向 AICPU/CCU 框架注册两个回调：**异常入口**（错误上抛）和 **错误查询**（错误格式化导出），是模块与上层 Task 异常系统的唯一耦合点。

---

## 6. 使用限制（支持场景与约束规格）

### 6.1 支持场景

1. **多 Rank 通信域**：rankSize >= 2 的通信域；rankSize == 1 时 `RegisterToClusterMonitor` 直接返回 `HCCL_SUCCESS` 并打 `WARNING`，不会建链。
2. **多平面拓扑**：支持 `netLayer = 0`（同 server/device 内，按 `localId` 排序）与 `netLayer >= 1`（跨 server/pod/superPod，按 `netInstId` 排序）的双 Ring 建链。
3. **跨通信域共享 socket**：通过 `hccl::ReferenceMap` 计数，多个通信域连接同一远端时只创建一份 socket；注销时引用计数 `--`，归零才真正销毁。
4. **环形故障传播**：单点 `LOST` / `CQE_ERR` 状态可沿 Ring 链路向其他节点扩散，便于在任意节点上查询到全集群异常。
5. **CQE 错误捕获**：通过 AICPU/CCU 回调接收 `Task` 异常，格式化为带本地 / 远端 `instanceId / localId / Eid` 的可读日志。
6. **可关闭开关**：通过环境变量 `HCCL_DFS_CONFIG.cluster_heartbeat` 关闭心跳注册 / CQE 错误捕获链路。
7. **HCCL v2 通信域**：依赖 `HcclCommunicator::GetRankGraphV2` 与 `RankGraph`，仅当 `CommunicatorV2` 存在时生效；否则在 `GetRemEndpointDescs` 中 `CHK_PTR_NULL` 失败。

### 6.2 约束规格

| 类别 | 约束 |
|------|------|
| **线程模型** | 1 个 `MonitorThread`（Hccl_HeartBeat）+ N 个 `LinkThread`（hb<UID>）；`threadLock_` 保护 `commIdMap_ / uid2SocketRefMap_ / uid2FrameStatusMap_ / monitorLinkStatusMap_ / errRankQueue_ / errStatusQueue_`；`clusertMonitorLinkMtx_` 保护 `clusterLinkContext_`。 |
| **生命周期** | 模块单例随 `CollCommMgr` 持有；`DeInit` 由最后一个 commId 注销或 `~ClusterMonitor` 触发，幂等（`isDeInit_` 守护）。 |
| **超时控制** | 建链超时取自 `EnvConfig::GetSocketConfig().GetLinkTimeOut()`（即 `HCCL_CONNECT_TIMEOUT`）；心跳丢失阈值 `lostThreshold_ = HCCL_LOST_THRESHOLD`（30s）。 |
| **端口合法性** | `devicePort` / `rmtPort` 必须 `<= Hccl::MAX_VALUE_TCPPORT`，否则返回 `HCCL_E_PARA`。 |
| **帧大小** | `ClusterMonitorFrame` 含 4 个 2048 字节 UID + 状态 + 双时间戳 + 256 字节预留，总长固定（`sizeof(ClusterMonitorFrame)`）；`recvBuffer.Init` 容量为 `BASE_NUMBER * frameSize`（约 2 倍）。 |
| **UID 长度** | `HcclClusterMonitorUID.id` 固定 2048 字节，要求 `netInstId + "/" + localId` 不超过 2048 字节。 |
| **角色决策** | SERVER/CLIENT 由 `localIpAddr < remoteIpAddr` 决定；本地为 SERVER 时填本地 `listenPort`，否则填对端 `rmtPort`，需与 SocketConfig 中监听方策略一致。 |
| **广播策略** | `ProcessExceptionEvent` 仅向 "`rem != informer` 且 `status == OK`" 的邻居广播，避免回环风暴；非 OK 邻居已自感知。 |
| **状态优先级** | 错误查询顺序：CQE_ERR > LOST（`PrintEvents` 内调用顺序）。 |
| **设备范围** | 仅按 device 维护单例；多 device 场景下每个 device 独立心跳，互不影响。 |
| **平台依赖** | 依赖 `HcclCommunicator`（v2）、`RankGraph`、Socket 抽象层（`SocketCreate/SendNb/RecvNb/GetStatus/Destroy`）；v1 communicator 路径不受支持。 |
| **环境开关** | `clusterHeartBeatEnable = false` 时，注册阶段不发起新 socket（保留 commIdMap_ 标记），CQE 错误回调直接 `return`。 |
| **错误传播路径** | 异常帧通过 Ring 链路逐步扩散，传播延迟 ≈ `BROADCAST_INTERVAL` × Ring 跳数；非即时同步。 |
| **资源释放** | `DeInit` / `UnRegister` 中均会 `SocketDestroy` 并清空引用映射；多次调用安全（`isDeInit_` 守护、`while(uid2SocketRefMap_.erase(rem)) {}` 自旋）。 |

---