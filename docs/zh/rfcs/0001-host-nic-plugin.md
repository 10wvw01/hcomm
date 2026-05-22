# RFC: Host 网卡插件机制

- 起始日期：2026-07-14
- RFC PR编号：待填写
- 相关Issue：待填写

---

## 1. 概要

为 HCOMM 增加 Host 网卡（NIC）插件机制，允许开发者以独立 `.so` 文件形式替换内置协议实现或拓展全新通信协议，无需修改 HCOMM 原始代码。

采用 C 函数指针表（ops table）嵌入 `Channel` / `Endpoint` 基类，创建时填入对应的 ops 表 + ctx 上下文，调用时通过 C 函数指针直接分派——所有接口零入口分支判断。

---

## 2. 背景与动机

HCOMM 当前支持的通信协议类型（HCCS、RoCE、PCIe、SIO、UB 系列等）均以内置方式实现。每增加一种新网卡协议需修改协议枚举和内部实现，导致：

- 外部开发者无法在不修改 HCOMM 源码的情况下贡献新网卡支持
- 内置代码与第三方代码耦合，不利于社区协作
- 实验新协议的门槛高，需要深度理解 HCOMM 内部架构

### 2.1 目标场景

| 场景 | 说明 | 典型用例 |
|------|------|---------|
| **协议替换** | 数据库厂商用自研 RoCE 驱动替换 HCOMM 内置 RoCE 实现 | `COMM_PROTOCOL_ROCE` → 自定义优化版 |
| **协议拓展** | 硬件厂商为新型 RNIC 注册一个全新协议号 | `COMM_PROTOCOL_CUSTOM_BASE + 0` → 新网卡驱动 |
| **性能实验** | 在 `experimental/` 目录快速验证新通信后端 | 自建 URMA 变体，不碰主分支代码 |

---

## 3. 设计目标与非目标

### 3.1 设计目标

| # | 目标 | 说明 |
|---|------|------|
| G1 | 协议替换 | 插件接管现有内置协议号，内置实现不再参与 |
| G2 | 协议拓展 | 插件注册新协议号（≥ `COMM_PROTOCOL_CUSTOM_BASE`），实现全新的通信后端 |
| G3 | 所有接口零分支分派 | Nbi、OnThread、Endpoint 三类接口均无插件/内置条件分支 |
| G4 | 创建时绑定 ops 表 | Endpoint / Channel 创建时填入 C ops 表，运行时直接 C 函数指针调用 |
| G5 | 独立构建 | `ENABLE_EXPERIMENTAL` 门控，插件 .so 独立编译发布，不链接 `libhcomm.so` |
| G6 | 极致性能 | 内置与插件走相同开销路径（2 loads + 1 indirect call） |
| G7 | 单协议单插件 | 同一通信协议仅支持一个插件二进制，后加载覆盖先加载 |

### 3.2 非目标

| # | 说明 |
|---|------|
| N1 | 不支持一款插件同时接管多个不同协议 |
| N2 | 不修改 `include/` 目录下的任何公开头文件 |
| N3 | 不修改任何内置 Channel/Endpoint 子类的实现代码 |
| N4 | 不支持运行时卸载或热更新插件 |

---

## 4. 总体架构

### 4.1 架构概览

核心思路：在 `Channel` / `Endpoint` 基类中嵌入两个字段 —— `nicOps_`（ops 表指针）和 `nicCtx_`（ctx 参数）。创建时填入，运行时统一走 C 函数指针调用。内置实现通过 `kBuiltinChannelOps` / `kBuiltinEndpointOps` 静态 C 包装函数表接入同一机制，插件实现通过 `dlopen` 加载的 ops 表接入。调用层无需区分内置与插件。

### 4.2 协议替换 vs 协议拓展

两种模式共享同一套机制，区别仅在于插件注册的协议号是否与内置协议冲突：

| 模式 | 协议号 | 行为 |
|------|--------|------|
| **替换** | `COMM_PROTOCOL_ROCE` (1) 等 0-8 内置协议号 | 创建 Endpoint 时查插件映射表命中，走插件路径；内置 Endpoint 工厂不被调用 |
| **拓展** | ≥ `COMM_PROTOCOL_CUSTOM_BASE` (1000) 的自定义协议号 | 框架无内置实现，创建 Endpoint 时仅插件路径，内置路径因协议号不识别直接返回错误 |

插件在 `HcommNicPluginGetInfo()` 返回的 `protocols[]` 数组中声明自己支持的协议号集合（最多 4 个）。

### 4.3 分层架构

```
┌──────────────────────────────────────────────────────────────────┐
│ include/hcomm_res.h / include/hcomm_primitives.h  (公开 C API 不变)│
├──────────────────────────────────────────────────────────────────┤
│ 调用层                                                           │
│   HcommWriteNbi(ch, ...) {                                       │
│       ch->nicOps_->writeNbi(ch->nicCtx_, dst, src, len);         │
│   }                                                               │
│   HcommWriteOnThread(thread, ch, ...) {                          │
│       ch->nicOps_->write(ch->nicCtx_, thread, dst, src, len);    │
│   }                                                               │
├──────────────────────────────────────────────────────────────────┤
│ Channel / Endpoint 基类（各新增 2 个 public 字段）                 │
│   class Channel {                                                 │
│       HcommNicChannelOps *nicOps_{nullptr};                       │
│       void               *nicCtx_{nullptr};                       │
│   };                                                              │
├──────────────────────────────────────────────────────────────────┤
│ 创建时注入                                                         │
│   内置: ch->nicOps_ = &kBuiltinChannelOps;  ch->nicCtx_ = ch;   │
│   插件: ch->nicOps_ = pluginOps;            ch->nicCtx_ = pluginCtx │
├──────────────────────────────────────────────────────────────────┤
│ kBuiltinChannelOps（静态 const 表）                                │
│   .writeNbi = ctx → ((Channel*)ctx)->Write(...)                  │
│   .write    = ctx,thread → 950? Write : HcclRemoteWrite(...)     │
└──────────────────────────────────────────────────────────────────┘
```

### 4.4 逻辑视图
```mermaid
graph TB
    subgraph HCOMM["libhcomm.so"]
        API["公开 C API<br/>HcommWriteNbi / HcommReadNbi / ..."]
        ChBase["class Channel<br/>+ nicOps_: HcommNicChannelOps*<br/>+ nicCtx_: void*<br/>纯虚方法12个(不变)"]
        EpBase["class Endpoint<br/>+ nicOps_: HcommNicEndpointOps*<br/>+ nicCtx_: void*<br/>纯虚方法6+个(不变)"]

        subgraph BUILTIN["内置路径"]
            kB["kBuiltinChannelOps<br/>kBuiltinEndpointOps<br/>静态 const 表<br/>ctx=this → 虚方法"]
            BuiltinCh["内置 Channel 子类<br/>HostCpuRoceChannel 等<br/>(10+ 子类，零修改)"]
            BuiltinEp["内置 Endpoint 子类<br/>CpuRoceEndpoint 等<br/>(零修改)"]
        end

        Loader["NicPluginLoader<br/>FindHostNicPlugin(protocol)<br/>map(Protocol → Entry*)"]
        Holder["PluginChannelHolder<br/>PluginEndpointHolder<br/>(占位子类，仅承载 ops 表)"]
    end

    subgraph SO["插件 .so（独立编译）"]
        Exports["3 个导出符号<br/>GetInfo() / CreateEndpoint() / CreateChannel()"]
        PluginOps["HcommNicChannelOps kMyOps<br/>HcommNicEndpointOps kMyOps<br/>(插件自实现的 C 函数指针表)"]
        Impl["数据面 I/O<br/>ibv_post_send / urma ops / ..."]
    end

    API -->|"ch->nicOps_->writeNbi(ch->nicCtx_, ...)"| ChBase
    API -->|"ep->nicOps_->registerMemory(ep->nicCtx_, ...)"| EpBase

    ChBase -->|"内置: SetNicOps(&kBuiltin, this)"| kB
    ChBase -.->|"插件: SetNicOps(pluginOps, pluginCtx)"| PluginOps
    EpBase -->|"内置: SetNicOps(&kBuiltin, this)"| kB
    EpBase -.->|"插件"| PluginOps

    kB -.->|"ctx=this → Write() 等虚方法"| BuiltinCh
    kB -.->|"ctx=this → 虚方法"| BuiltinEp

    PluginOps -->|"函数指针绑定"| Impl

    Loader -->|"dlopen + dlsym (运行期)"| Exports
    Exports -->|"返回"| PluginOps
    ChBase --- Holder
    EpBase --- Holder

    HCOMM -.-|"编译期: include hcomm_nic_plugin.h<br/>(结构体定义)"| SO

    style HCOMM fill:none,stroke:#01579b,stroke-width:2px
    style SO fill:none,stroke:#bf360c,stroke-width:2px,stroke-dasharray: 8 4
    style API fill:#e1f5fe,stroke:#01579b
    style BUILTIN fill:#c8e6c9,stroke:#2e7d32
    style Loader fill:#b2dfdb,stroke:#00695c
    style Exports fill:#ffe0b2,stroke:#e65100
    style PluginOps fill:#ffccbc,stroke:#bf360c
    style Impl fill:#fff3e0,stroke:#ef6c00
```

**连线说明**：

| 线条类型 | 含义 |
|---------|------|
| 实线箭头 `-->` | 数据分派流 / 强依赖 |
| 虚线箭头 `-.->` | 创建时注入 / 内部转发 |
| 双点线 `-.-` | 编译期依赖（插件 .so include `hcomm_nic_plugin.h`） |

**两大边界**：

| 边界 | 说明 |
|------|------|
| **libhcomm.so**（蓝实线框） | HCOMM 原生代码，内置 ops 表在编译期静态填充 |
| **插件 .so**（红虚线框） | 独立 .so，编译期不链接 libhcomm.so，仅依赖 `hcomm_nic_plugin.h`；运行期被 `dlopen` 加载，通过同一套 ops 表结构体与框架对接 |

**核心关系**：

| 关系 | 方向 | 说明 |
|------|------|------|
| API → 基类 | 分派 | 所有 `HcommXxx` 函数统一走 `ch->nicOps_->xxx(ch->nicCtx_, ...)` |
| 基类 → ops 表 | 持有 | `nicOps_` 指向 `kBuiltinXxxOps`（内置）或 `pluginOps`（插件），互斥 |
| 内置 ops → 子类 | 转发 | 内置包装函数 `static inline`，`ctx = Channel*` → `Write()` 虚方法 |
| 插件 ops → 实现 | 绑定 | 函数指针绑定到插件数据面 I/O 逻辑 |
| Loader → so 符号 | 加载 | `dlopen` + `dlsym` 获取 3 个导出函数指针 |
| so 符号 → ops 表 | 返回 | `CreateEndpoint/CreateChannel` 返回插件填充的 ops 表 |
#### 4.4.1 模块职责与关系表
| 所在侧 | 模块 | 职责 | 关系 |
|--------|------|------|------|
| **libhcomm.so** | 公开 C API 层 | `include/` 对外接口声明，不变 | 调用方入口，直接转为 ops 表调用 |
| **libhcomm.so** | C ops 表定义 | `hcomm_nic_plugin.h`，定义 `HcommNicChannelOps` / `HcommNicEndpointOps` 结构体 | 既是 libhcomm.so 的内置 ops 表类型，也是插件 .so 编译时依赖的唯一头文件 |
| **libhcomm.so** | Channel / Endpoint 基类 | `nicOps_` + `nicCtx_` 指针字段 + `SetNicOps()` setter | 创建时填入 ops 表指针；`nicOps_` 一经设置不可变。插件侧的 ctx 不透明 |
| **libhcomm.so** | 内置 ops 表 | `kBuiltinChannelOps` / `kBuiltinEndpointOps` 静态 const 表 | 所有内置子类共享；`ctx = this`；包装函数转发到虚方法或 `HcclRemoteXxx` |
| **libhcomm.so** | Channel / Endpoint 子类 | 内置 10+ 子类零修改；新增 `PluginXxxHolder` 占位子类 | 占位子类仅承载 ops 表并存入全局 Map，数据面逻辑完全由 ops 表代理 |
| **libhcomm.so** | 插件框架层 | `NicPluginLoader`：加载 .so、校验、协议映射 | 仅服务创建路径；与 Map 无耦合 |
| **插件 .so** | 导出符号 | `GetInfo()` / `CreateEndpoint()` / `CreateChannel()` 3 个 C 符号 | 由 libhcomm.so 通过 `dlopen`/`dlsym` 在运行期发现并调用 |
| **插件 .so** | 插件 ops 表 | 插件自行填充的 `HcommNicChannelOps` / `HcommNicEndpointOps` | 创建 Endpoint/Channel 时，框架将插件的 ops 表指针填入基类 `nicOps_` 字段，后续分派直接通过该指针调用 |
| **插件 .so** | 插件数据面实现 | RDMA write/read/notify 等实际 I/O 逻辑 | ops 表函数指针绑定到具体实现（如 `ibv_post_send`），运行在调用方线程上下文 |

#### 4.4.2 边界与依赖关系

```
libhcomm.so                             插件 .so
┌──────────────────────┐               ┌──────────────────────────┐
│                      │   dlopen/dlsym(运行期)                    │
│  NicPluginLoader     │────────────────▶│ 3 个导出符号               │
│                      │                 │                          │
│  g_EndpointMap       │  持有 ops 表指针  │                          │
│  g_ChannelMap   ─────│──▶ PluginHolder──│▶ ops 表 (函数指针表)      │
│                      │   (占位子类)     │   ├─ registerMemory      │
│                      │                 │   ├─ writeNbi            │
│                      │                 │   ├─ readNbi             │
│                      │                 │   └─ ...                 │
│                      │                 │         │                │
│  kBuiltinXxxOps      │  编译期静态填充    │         ▼                │
│  (此处也实现同一 ops 表) │                 │   数据面 I/O              │
│                      │                 │   ibv_post_send 等       │
│                      │                 │                          │
│  ← 编译期依赖 ────────│── hcomm_nic_plugin.h ──│▶ 编译期 include   │
│  (双方共享结构体定义)   │                 │                          │
└──────────────────────┘               └──────────────────────────┘

关键边界：
  ▸ 插件 .so 编译期仅依赖 hcomm_nic_plugin.h（纯 C 结构体定义），不链接 libhcomm.so
  ▸ libhcomm.so 运行期通过 dlopen 加载插件 .so，通过 dlsym 获取函数指针
  ▸ 双方通过同一张 HcommNicChannelOps / HcommNicEndpointOps 表完成对接
  ▸ 插件 ctx 对 libhcomm.so 完全不透明——libhcomm.so 只传递 nicCtx_ 指针，不解析内容
  ▸ libhcomm.so 的 kBuiltinChannelOps 与插件 ops 表互斥：一个 Channel 对象只持有其中一个
```


### 4.5 整体模块时序

```mermaid
sequenceDiagram
    participant App as 上层应用
    participant API as HCOMM C API
    participant Base as Channel/Endpoint 基类
    participant Ops as C ops 表
    participant Builtin as 内置实现
    participant Mgr as NicPluginManager
    participant SO as 插件 .so

    Note over App,SO: ═══ 初始化阶段：插件加载 ═══

    Mgr->>Mgr: std::call_once 触发 LoadAllNicPlugins()
    Mgr->>SO: dlopen + dlsym (GetInfo / CreateEndpoint / CreateChannel)
    SO-->>Mgr: 插件元信息 + 创建函数指针
    Mgr->>Mgr: 校验 + 注册到 ProtocolPlugins map

    Note over App,SO: ═══ 创建阶段：Endpoint / Channel ═══

    App->>API: HcommEndpointCreate(&desc, &handle)
    API->>Mgr: FindHostNicPlugin(desc.protocol)

    alt 命中插件
        Mgr-->>API: entry
        API->>SO: createEndpoint(&desc, &ctx, &ops)
        SO-->>API: pluginCtx + EndpointOps
        API->>Base: ep->SetNicOps(pluginOps, pluginCtx)
    else 未命中
        Mgr-->>API: null
        API->>Builtin: Endpoint::CreateEndpoint(desc)
        API->>Base: ep->SetNicOps(&kBuiltinEpOps, ep)
    end

    App->>API: HcommChannelCreate(epHandle, ...)
    API->>Base: ep->nicOps_ 是否为插件 ops？

    alt 插件 Endpoint
        API->>SO: createChannel(epCtx, &desc, &chCtx, &chOps)
        SO-->>API: chCtx + ChannelOps
        API->>Base: ch->SetNicOps(chOps, chCtx)
    else 内置 Endpoint
        API->>Builtin: Channel::CreateChannel 工厂
        API->>Base: ch->SetNicOps(&kBuiltinChannelOps, ch)
    end

    Note over App,SO: ═══ 调用阶段：数据面零分支分派 ═══

    App->>API: HcommWriteNbi(ch, dst, src, len)
    API->>Base: ch = (Channel*)ch
    API->>Ops: ch->nicOps_->writeNbi(ch->nicCtx_, dst, src, len)

    alt 内置通道
        Ops->>Builtin: BuiltinWriteNbi(ctx, ...) → Channel::Write(...)
        Builtin-->>Ops: ret
    else 插件通道
        Ops->>SO: pluginWriteNbi(pluginCtx, ...)
        SO-->>Ops: ret
    end

    Ops-->>API: ret
    API-->>App: ret

    Note over API,SO: 调用层无 if/else / 无 tag-bit / 无 #ifdef
```

## 5. 详细设计

### 5.1 C ABI 接口规范

#### 5.1.1 版本号与元信息

```c
#define HCOMM_NIC_PLUGIN_INFO_VERSION       1U
#define HCOMM_NIC_CHANNEL_OPS_VERSION       1U
#define HCOMM_NIC_ENDPOINT_OPS_VERSION      1U

typedef struct {
    CommAbiHeader header;       // magic / version / size
    const char *name;           // 插件名称
    uint32_t protocolCount;     // 协议数量
    CommProtocol protocols[HCOMM_NIC_PLUGIN_MAX_PROTOCOLS]; // 最多 4 个
    uint64_t reserved[8];       // 预留扩展
} HcommNicPluginInfo;
```

**校验规则**：
- `header.magicWord` 必须等于 `HCOMM_NIC_PLUGIN_INFO_MAGIC_WORD`
- `header.size` 小于 `offsetof(HcommNicPluginInfo, protocols) + sizeof(protocols)` 时拒绝
- `protocols[]` 中每个值必须在 `[COMM_PROTOCOL_HCCS, COMM_PROTOCOL_HCCS_ONLY]` 范围内，或 ≥ `COMM_PROTOCOL_CUSTOM_BASE`

#### 5.1.2 Channel ops 表

```c
typedef struct {
    CommAbiHeader header;

    /* 控制面 */
    int32_t (*init)(void *ctx);
    int32_t (*getNotifyNum)(void *ctx, uint32_t *num);

    /* 数据面 — Nbi/NoThread */
    int32_t (*writeNbi)          (void *ctx, void *dst, const void *src, uint64_t len);
    int32_t (*writeWithNotifyNbi)(void *ctx, void *dst, const void *src,
                                   uint64_t len, uint32_t remoteNotifyIdx);
    int32_t (*readNbi)           (void *ctx, void *dst, const void *src, uint64_t len);
    int32_t (*notifyRecordNt)    (void *ctx, uint32_t remoteNotifyIdx);
    int32_t (*notifyWaitNt)      (void *ctx, uint32_t localNotifyIdx, uint32_t timeout);
    int32_t (*fenceNt)           (void *ctx);

    /* 数据面 — OnThread */
    int32_t (*write)             (void *ctx, ThreadHandle thread, void *dst,
                                   const void *src, uint64_t len);
    int32_t (*writeWithNotify)   (void *ctx, ThreadHandle thread, void *dst, const void *src,
                                   uint64_t len, uint32_t remoteNotifyIdx);
    int32_t (*read)              (void *ctx, ThreadHandle thread, void *dst,
                                   const void *src, uint64_t len);
    int32_t (*notifyRecord)      (void *ctx, ThreadHandle thread, uint32_t remoteNotifyIdx);
    int32_t (*notifyWait)        (void *ctx, ThreadHandle thread,
                                   uint32_t localNotifyIdx, uint32_t timeout);
    int32_t (*fence)             (void *ctx, ThreadHandle thread);

    /* 生命周期与查询 */
    void    (*destroy)           (void *ctx);
    int32_t (*getStatus)         (void *ctx, int32_t *status);
    int32_t (*updateMemInfo)     (void *ctx, HcommMemHandle *memHandles, uint32_t memHandleNum);
    int32_t (*getUserRemoteMem)  (void *ctx, CommMem **mem, char ***tags, uint32_t *num);

    /* 复杂操作 */
    int32_t (*writeReduce)       (void *ctx, void *dst, const void *src, uint64_t count,
                                   HcommDataType dataType, HcommReduceOp reduceOp);
    int32_t (*readReduce)        (void *ctx, void *dst, const void *src, uint64_t count,
                                   HcommDataType dataType, HcommReduceOp reduceOp);
    int32_t (*batchTransfer)     (void *ctx, const HcommBatchTransferDesc *descs, uint32_t num);

} HcommNicChannelOps;
```

**条目存在性判断**：消费方通过 `header.size >= offsetof(ops, entryName) + sizeof(ops->entryName)` 判断函数指针是否存在。不存在的条目视为未实现，调用方应返回 `NOT_SUPPORT`。

**API 映射**：

| ops 条目 | 对应公开 API |
|---------|-------------|
| `writeNbi` | `HcommWriteNbi` |
| `write` | `HcommWriteOnThread`, `HcommWriteNbiOnThread` |
| `writeWithNotifyNbi` | `HcommWriteWithNotifyNbi` |
| `writeWithNotify` | `HcommWriteWithNotifyOnThread`, `HcommWriteWithNotifyNbiOnThread` |
| `readNbi` | `HcommReadNbi` |
| `read` | `HcommReadOnThread`, `HcommReadNbiOnThread` |
| `notifyRecordNt` | `HcommChannelNotifyRecord` |
| `notifyRecord` | `HcommChannelNotifyRecordOnThread` |
| `notifyWaitNt` | `HcommChannelNotifyWait` |
| `notifyWait` | `HcommChannelNotifyWaitOnThread` |
| `fenceNt` | `HcommChannelFence` |
| `fence` | `HcommChannelFenceOnThread`, `CommFence` |
| `updateMemInfo` | `HcommChannelUpdateMemInfo` |
| `getUserRemoteMem` | `HcommChannelGetRemoteMems` |
| `writeReduce` | `HcommWriteReduceOnThread`, `HcommWriteReduceNbi` |
| `readReduce` | `HcommReadReduceOnThread`, `HcommReadReduceNbi` |
| `batchTransfer` | `HcommBatchTransferOnThread` |

#### 5.1.3 Endpoint ops 表

```c
typedef struct {
    CommAbiHeader header;
    int32_t (*init)            (void *ctx);
    int32_t (*registerMemory)  (void *ctx, const CommMem *mem, const char *tag, void **handle);
    int32_t (*unregisterMemory)(void *ctx, void *handle);
    int32_t (*memoryExport)    (void *ctx, void *handle, void **desc, uint32_t *descLen);
    int32_t (*memoryImport)    (void *ctx, const void *desc, uint32_t descLen, CommMem *outMem);
    int32_t (*memoryUnimport)  (void *ctx, const void *desc, uint32_t descLen);
    void    (*destroy)         (void *ctx);
} HcommNicEndpointOps;
```

#### 5.1.4 导出符号

```c
typedef const HcommNicPluginInfo *(*HcommNicPluginGetInfoFunc)(void);

typedef int32_t (*HcommNicPluginCreateEndpointFunc)(
    const EndpointDesc *endpointDesc,
    void **outCtx, HcommNicEndpointOps **outOps);

typedef int32_t (*HcommNicPluginCreateChannelFunc)(
    void *epCtx, const HcommChannelDesc *channelDesc,
    void **outCtx, HcommNicChannelOps **outOps);

// 插件必须导出的 3 个 C 符号
const HcommNicPluginInfo *HcommNicPluginGetInfo(void);
int32_t HcommNicPluginCreateEndpoint(const EndpointDesc *desc,
                                      void **outCtx, HcommNicEndpointOps **outOps);
int32_t HcommNicPluginCreateChannel(void *epCtx, const HcommChannelDesc *desc,
                                     void **outCtx, HcommNicChannelOps **outOps);
```

### 5.2 核心数据结构

#### 5.2.1 Channel 基类新增字段

**文件**：`src/base_comm/resources/endpoint_pairs/channels/channel.h`

```cpp
class Channel {
public:
    // ==== 新增 ====
    void SetNicOps(HcommNicChannelOps *ops, void *ctx) { nicOps_ = ops; nicCtx_ = ctx; }
    HcommNicChannelOps *nicOps_{nullptr};
    void               *nicCtx_{nullptr};

    // ==== 以下不变（12 个纯虚方法）====
    virtual HcclResult Init() = 0;
    virtual HcclResult Write(void *dst, const void *src, uint64_t len) = 0;
    virtual HcclResult Read(void *dst, const void *src, uint64_t len) = 0;
    virtual HcclResult NotifyRecord(uint32_t idx) = 0;
    virtual HcclResult NotifyWait(uint32_t idx, uint32_t timeout) = 0;
    virtual HcclResult ChannelFence() = 0;
    virtual HcclResult WriteWithNotify(void *dst, const void *src, uint64_t len, uint32_t idx) = 0;
    virtual HcclResult GetNotifyNum(uint32_t *num) const = 0;
    virtual HcclResult GetRemoteMems(uint32_t *n, CommMem **m, char ***t) = 0;
    virtual ChannelStatus GetStatus() = 0;
    virtual HcclResult Clean() = 0;
    virtual HcclResult Resume() = 0;
};
```

**边界约束**：
- `nicOps_` 创建时 set 一次，运行时只读，不可变
- `nicCtx_` 内置 = `this`，插件 = 插件分配的私有不透明上下文
- 新增字段位于类末尾 `public` 区域，默认值 `nullptr`，已有子类内存布局不变
- `SetNicOps()` 为非虚 inline setter，不影响 vtable

#### 5.2.2 Endpoint 基类新增字段

**文件**：`src/base_comm/resources/endpoints/endpoint.h`（与 Channel 同模式）

```cpp
class Endpoint {
public:
    explicit Endpoint(const EndpointDesc &desc);
    void SetNicOps(HcommNicEndpointOps *ops, void *ctx) { nicOps_ = ops; nicCtx_ = ctx; }
    HcommNicEndpointOps *nicOps_{nullptr};
    void                *nicCtx_{nullptr};

    virtual HcclResult Init() = 0;
    virtual HcclResult RegisterMemory(HcommMem m, const char *t, void **h) = 0;
    virtual HcclResult UnregisterMemory(void *h) = 0;
    virtual HcclResult MemoryExport(void *h, void **d, uint32_t *l) = 0;
    virtual HcclResult MemoryImport(const void *d, uint32_t l, HcommMem *m) = 0;
    virtual HcclResult MemoryUnimport(const void *d, uint32_t l) = 0;
    virtual HcclResult ServerSocketListen(uint32_t port) = 0;
    virtual HcclResult GetAllMemHandles(void **h, uint32_t *n) = 0;
    // ...
};
```

#### 5.2.3 插件注册表与加载入口

```cpp
struct NicPluginEntry {
    void *soHandle;                                  // dlopen 句柄
    const HcommNicPluginInfo *info;                  // 插件元信息
    HcommNicPluginCreateEndpointFunc createEndpoint;  // V1 创建函数
    HcommNicPluginCreateChannelFunc createChannel;    // V1 创建函数
};

// 全局单例，协议号 → 插件条目
std::unordered_map<CommProtocol, const NicPluginEntry *> &ProtocolPlugins();

// 占位子类（新增），仅用于承载 ops 表并存入全局 Map
class PluginChannelHolder : public Channel {
    // 所有纯虚方法委托到 nicOps_ 表对应条目
};
class PluginEndpointHolder : public Endpoint {
    // 同上
};
```

### 5.3 内置 ops 表的实现

#### 5.3.1 kBuiltinChannelOps

**文件**：`src/base_comm/resources/endpoint_pairs/channels/builtin_channel_ops.h`

```c
// Nbi 包装函数（static inline）
static inline int32_t BuiltinWriteNbi(void *ctx, void *dst, const void *src, uint64_t len) {
    return static_cast<Channel*>(ctx)->Write(dst, src, len);
}
// ... BuiltinReadNbi, BuiltinWriteWithNotifyNbi, BuiltinNotifyRecordNt 等同理

// OnThread 包装函数 — 内置做完整 device 分发
static inline int32_t BuiltinWrite(void *ctx, ThreadHandle thread,
                                    void *dst, const void *src, uint64_t len) {
    Channel *ch = static_cast<Channel*>(ctx);
    DevType dt;
    hrtGetDeviceType(dt);
    if (dt == DevType::DEV_TYPE_950) {
        return ch->Write(dst, src, len);
    }
    AddThreadWithTag(thread);
    Thread *t = reinterpret_cast<Thread*>(thread);
    HcclBuf loc{const_cast<void*>(src), len, nullptr};
    HcclBuf rmt{dst, len, nullptr};
    Stream *s = GetStream(thread);
    return HcclRemoteWrite(s, reinterpret_cast<void*>(ch), &rmt, &loc);
}
// ... BuiltinNotifyRecord, BuiltinNotifyWait, BuiltinFence 等同理

static const HcommNicChannelOps kBuiltinChannelOps = {
    .header             = {HCOMM_NIC_CHANNEL_OPS_VERSION, HCOMM_NIC_CHANNEL_OPS_MAGIC_WORD,
                           sizeof(HcommNicChannelOps), 0},
    .init               = BuiltinInit,
    .getNotifyNum       = BuiltinGetNotifyNum,
    .writeNbi           = BuiltinWriteNbi,
    .writeWithNotifyNbi = BuiltinWriteWithNotifyNbi,
    .readNbi            = BuiltinReadNbi,
    .notifyRecordNt     = BuiltinNotifyRecordNt,
    .notifyWaitNt       = BuiltinNotifyWaitNt,
    .fenceNt            = BuiltinFenceNt,
    .write              = BuiltinWrite,
    .writeWithNotify    = BuiltinWriteWithNotify,
    .read               = BuiltinRead,
    .notifyRecord       = BuiltinNotifyRecord,
    .notifyWait         = BuiltinNotifyWait,
    .fence              = BuiltinFence,
    .destroy            = BuiltinDestroy,
    .getStatus          = BuiltinGetStatus,
    .updateMemInfo      = BuiltinUpdateMemInfo,
    .getUserRemoteMem   = BuiltinGetUserRemoteMem,
    .writeReduce        = BuiltinWriteReduce,
    .readReduce         = BuiltinReadReduce,
    .batchTransfer      = BuiltinBatchTransfer,
};
```

**设计要点**：
- 包装函数 `static inline` 定义于头文件，配合 LTO 横向内联
- OnThread 条目内置做了 `DEV_TYPE_950` vs 非 950 的双路分发（device 分支从 dispatch 层移入包装函数内部）
- `updateMemInfo` / `getUserRemoteMem` 首个版本为 NULL，调用方通过 `header.size` 判断

#### 5.3.2 kBuiltinEndpointOps

**文件**：`src/base_comm/resources/endpoints/builtin_endpoint_ops.h`

```c
static const HcommNicEndpointOps kBuiltinEndpointOps = {
    .header           = {HCOMM_NIC_ENDPOINT_OPS_VERSION, HCOMM_NIC_ENDPOINT_OPS_MAGIC_WORD,
                         sizeof(HcommNicEndpointOps), 0},
    .init             = BuiltinEpInit,
    .registerMemory   = BuiltinEpRegMem,
    .unregisterMemory = BuiltinEpUnregMem,
    .memoryExport     = BuiltinEpMemExport,
    .memoryImport     = BuiltinEpMemImport,
    .memoryUnimport   = BuiltinEpMemUnimport,
    .destroy          = BuiltinEpDestroy,
};
```

### 5.4 创建路径

#### 5.4.1 Endpoint 创建

```c
HcommResult HcommEndpointCreate(const EndpointDesc *endpoint, EndpointHandle *handle) {
    CHK_RET(ValidateEndpointDesc(endpoint, handle));
#ifdef ENABLE_EXPERIMENTAL
    if (endpoint->loc.locType == ENDPOINT_LOC_TYPE_HOST) {
        const NicPluginEntry *entry = FindHostNicPlugin(endpoint->protocol);
        if (entry != nullptr) return CreatePluginEndpoint(endpoint, entry, handle);
    }
#endif
    return CreateBuiltinEndpoint(endpoint, handle);
}
```

**ops 填入**：
- 内置路径：`ep = Endpoint::CreateEndpoint(desc)` → `ep->SetNicOps(&kBuiltinEndpointOps, ep.get())` → 存入 `g_EndpointMap`
- 插件路径：`entry->createEndpoint(&desc, &pCtx, &pOps)` → 校验 pOps → 创建 `PluginEndpointHolder` → `ep->SetNicOps(pOps, pCtx)` → 存入 `g_EndpointMap`

#### 5.4.2 Channel 创建

```c
HcommResult HcommChannelCreate(EndpointHandle epHandle, CommEngine engine,
                                HcommChannelDesc *descs, uint32_t num, ChannelHandle *channels) {
    Endpoint *ep = g_EndpointMap.GetEndpoint(epHandle);
    if (ep->nicOps_ != &kBuiltinEndpointOps) {
        // 插件 endpoint → 批量创建插件 channel
        return CreatePluginChannels(ep, engine, descs, num, channels);
    }
    // 内置 endpoint
    return ChannelProcess::CreateChannelsLoop(epHandle, engine, descs, num, channels);
}
```

**ops 填入**：
- 内置路径：`Channel::CreateChannel` 工厂 → `ch->SetNicOps(&kBuiltinChannelOps, ch.get())` → 存入 `g_ChannelMap`
- 插件路径：`entry->createChannel(epCtx, &desc, &chCtx, &chOps)` → 校验 → `ch = make_shared<PluginChannelHolder>(desc)` → `ch->SetNicOps(chOps, chCtx)` → `ch->nicOps_->init(chCtx)`（适配器内部完成连接建立 + getStatus 轮询）→ 存入 `g_ChannelMap`

#### 5.4.3 创建路径中的判断点

| 判断点 | 位置 | 执行频率 | 判断方式 |
|--------|------|---------|---------|
| 是否启用插件 | `HcommEndpointCreate` | 每个 Endpoint 创建 1 次 | `#ifdef ENABLE_EXPERIMENTAL` |
| 是否为 plugin endpoint | `HcommChannelCreate` | 每个 Channel 创建 1 次 | `ep->nicOps_ != &kBuiltinEndpointOps` |

创建路径非热路径，分支开销可忽略。

### 5.5 分派路径

> **核心原则**：所有分派函数（`cpu_primitives_c_adpt.cc` 和 `hcomm_c_adpt.cc` 中的 30+ 个 `HcommXxx` 函数）不包含任何 `if/else`、`#ifdef` 或 tag-bit 判断。

#### 5.5.1 Nbi/NoThread

```c
int32_t HcommWriteNbi(ChannelHandle channel, void *dst, const void *src, uint64_t len) {
    auto *ch = (Channel*)(uintptr_t)channel;
    return ch->nicOps_->writeNbi(ch->nicCtx_, dst, src, len);
}
// HcommReadNbi, HcommChannelNotifyRecord, HcommChannelNotifyWait,
// HcommChannelFence, HcommWriteWithNotifyNbi 同理
```

#### 5.5.2 OnThread / NbiOnThread

```c
int32_t HcommWriteOnThread(ThreadHandle thread, ChannelHandle channel,
                            void *dst, const void *src, uint64_t len) {
    auto *ch = (Channel*)(uintptr_t)channel;
    return ch->nicOps_->write(ch->nicCtx_, thread, dst, src, len);
}
// HcommWriteNbiOnThread, HcommReadOnThread, HcommReadNbiOnThread,
// HcommChannelNotifyRecordOnThread, HcommChannelNotifyWaitOnThread,
// HcommChannelFenceOnThread, CommFence 同理
```

#### 5.5.3 Endpoint

```c
HcommResult HcommMemReg(EndpointHandle handle, const char *memTag,
                        const CommMem *mem, HcommMemHandle *memHandle) {
    auto *ep = g_EndpointMap.GetEndpoint(handle);
    return ep->nicOps_->registerMemory(ep->nicCtx_, mem, memTag, (void**)memHandle);
}
// HcommMemUnreg, HcommMemExport, HcommMemImport,
// HcommMemUnimport, HcommEndpointDestroy 同理
```

### 5.6 插件发现与加载

- **触发时机**：`std::call_once` 在首次 `FindHostNicPlugin()` 时执行
- **默认路径**：`opendir($ASCEND_HOME_PATH/hcomm_plugin/)` → 逐个 `*.so`
- **备选路径**：`getenv("HCOMM_NIC_PLUGIN_SO")`，按 `:` 分隔逐文件处理
- **运行期限制**：`aclrtGetDeviceCount` 返回值 > 0 时跳过加载（HOST-only）

单个 .so 加载流程：

```
dlopen(path, RTLD_NOW)
  ├─ 失败 → WARNING 日志，跳过
  └─ 成功 →
       dlsym("HcommNicPluginGetInfo")
       dlsym("HcommNicPluginCreateEndpoint")
       dlsym("HcommNicPluginCreateChannel")
       getInfo() → 校验 magic / version / size / protocols[]
       ├─ 通过 → protocolPlugins[p] = entry（后加载覆盖 + WARNING）
       └─ 失败 → dlclose，WARNING 日志
```

**生命周期**：`dlopen` 之后不调用 `dlclose`，进程级单例。不支持运行时卸载。同协议冲突时后加载覆盖，WARNING 日志。

---

## 6. 关键交互流程

### 6.1 Endpoint 创建

```mermaid
sequenceDiagram
    participant Caller as 调用方
    participant EC as HcommEndpointCreate
    participant Mgr as NicPluginManager
    participant Map as g_EndpointMap
    participant SO as 插件 .so

    Caller->>EC: Create(&desc, &handle)

    EC->>Mgr: FindHostNicPlugin(desc.protocol)
    Mgr-->>EC: entry / null

    alt entry != null (插件 Endpoint)
        EC->>SO: createEndpoint(&desc, &pCtx, &pOps)
        SO-->>EC: pCtx + HcommNicEndpointOps
        EC->>EC: 创建 PluginEndpointHolder(desc)
        EC->>EC: ep->SetNicOps(pOps, pCtx)
        EC->>Map: AddEndpoint(handle, ep)
        Map-->>EC: ok
    else entry == null (内置 Endpoint)
        EC->>EC: ep = Endpoint::CreateEndpoint(desc)
        EC->>EC: ep->SetNicOps(&kBuiltinEpOps, ep.get())
        EC->>Map: AddEndpoint(handle, ep)
        Map-->>EC: ok
    end

    EC-->>Caller: handle
```

### 6.2 Channel 创建

```mermaid
sequenceDiagram
    participant Caller as 调用方
    participant CC as HcommChannelCreate
    participant CP as ChannelProcess
    participant SO as 插件 .so

    Caller->>CC: Create(epHandle, engine, descs, num, &channels)

    alt ep->nicOps_ != &kBuiltinEpOps (插件 Endpoint)
        CC->>CC: entry = ((PluginEpHolder*)ep)->GetEntry()
        loop i in [0, num)
            CC->>SO: createChannel(epCtx, &descs[i], &chCtx, &chOps)
            SO-->>CC: chCtx + HcommNicChannelOps
            CC->>CC: 创建 PluginChannelHolder(descs[i])
            CC->>CC: ch->SetNicOps(chOps, chCtx)
            CC->>CC: ch->nicOps_->init(chCtx)
            Note over CC: 插件内部建立连接
            CC->>CC: channels[i] = (ChannelHandle)ch.get()
            CC->>Map: g_ChannelMap.emplace(handle, ch)
        end
        loop poll getStatus 等待所有 channel 就绪
            CC->>CC: ch->nicOps_->getStatus(chCtx, &status)
        end
    else ep->nicOps_ == &kBuiltinEpOps (内置 Endpoint)
        CC->>CP: CreateChannelsLoop(ep, eng, descs, num, channels)
        CP->>CP: Channel::CreateChannel 工厂 → ch->SetNicOps(&kBuiltinChannelOps, ch.get())
        CP-->>CC: ok
    end

    CC-->>Caller: channels
```

### 6.3 数据面 Nbi 调用（零分支）

```mermaid
sequenceDiagram
    participant Caller as 上层算子
    participant WN as HcommWriteNbi
    participant Ops as HcommNicChannelOps
    participant Impl as 实现体

    Caller->>WN: WriteNbi(ch, dst, src, len)

    WN->>WN: ch = (Channel*)(uintptr_t)ch
    WN->>Ops: ch->nicOps_->writeNbi(ch->nicCtx_, dst, src, len)

    alt 内置 (nicOps_ = &kBuiltinChannelOps)
        Ops->>Impl: BuiltinWriteNbi(ctx, ...)<br/>→ ((Channel*)ctx)->Write(...)
        Impl->>Impl: HostCpuRoceChannel::Write (ibv_post_send)
        Impl-->>Ops: ret
    else 插件 (nicOps_ = pluginOps)
        Ops->>Impl: pluginWriteNbi(pluginCtx, ...)
        Impl->>Impl: 插件数据面 (自定义 RDMA/URMA)
        Impl-->>Ops: ret
    end

    Ops-->>WN: ret
    WN-->>Caller: ret

    Note over WN,Impl: 内置和插件走完全相同的 2 loads + 1 indirect call
```

### 6.4 数据面 OnThread 调用

```mermaid
sequenceDiagram
    participant Caller as 上层算子
    participant WO as HcommWriteOnThread
    participant Ops as HcommNicChannelOps
    participant BW as BuiltinWrite
    participant Ch as Channel
    participant HR as HcclRemoteWrite

    Caller->>WO: WriteOnThread(thread, ch, dst, src, len)

    WO->>WO: ch = (Channel*)(uintptr_t)ch
    WO->>Ops: ch->nicOps_->write(ch->nicCtx_, thread, dst, src, len)

    alt 插件 (nicOps_ = pluginOps)
        Ops->>Impl: pluginWrite(pluginCtx, thread, ...)
        Impl-->>Ops: ret
    else 内置 (nicOps_ = &kBuiltinChannelOps)
        Ops->>BW: BuiltinWrite(ctx, thread, ...)
        BW->>BW: hrtGetDeviceType(dt)
        alt DEV_TYPE_950
            BW->>Ch: ((Channel*)ctx)->Write(...)
        else 非 950
            BW->>BW: AddThreadWithTag / GetStream
            BW->>HR: HcclRemoteWrite(stream, channel, &rmt, &loc)
        end
    end

    Ops-->>WO: ret
    WO-->>Caller: ret
```

### 6.5 插件加载

```mermaid
sequenceDiagram
    participant Lib as libhcomm.so
    participant Loader as NicPluginLoader
    participant FS as 文件系统
    participant DL as dl 运行时

    Lib->>Loader: 首次 FindHostNicPlugin() 触发 std::call_once

    Loader->>FS: opendir($ASCEND_HOME_PATH/hcomm_plugin/)
    FS-->>Loader: *.so 列表

    loop for each .so
        Loader->>DL: dlopen(path, RTLD_NOW)
        DL-->>Loader: soHandle

        alt dlopen 成功
            Loader->>DL: dlsym("HcommNicPluginGetInfo")
            Loader->>DL: dlsym("HcommNicPluginCreateEndpoint")
            Loader->>DL: dlsym("HcommNicPluginCreateChannel")

            alt 任一符号缺失
                Loader->>DL: dlclose(soHandle)
                Note over Loader: WARNING 日志
            else 全部就绪
                Loader->>SO: getInfo()
                SO-->>Loader: info{name, protocols[], magic, version}

                Loader->>Loader: 校验: magic/version/size/protocols

                alt 校验通过
                    Loader->>Loader: protocolPlugins[protocol] = entry
                    Note over Loader: 同协议冲突: 后加载覆盖 + WARNING
                else 校验失败
                    Loader->>DL: dlclose(soHandle)
                    Note over Loader: WARNING 日志
                end
            end
        else dlopen 失败
            Note over Loader: WARNING 日志，跳过
        end
    end

    Loader->>FS: getenv("HCOMM_NIC_PLUGIN_SO")
    alt 环境变量非空
        Loader->>DL: 按 : 分隔，逐路径 dlopen/dlsym (同上)
    end
```

---

## 7. 插件开发指南

### 7.1 目录结构

```
experimental/base_comm/nic_plugin/<my_plugin>/
├── CMakeLists.txt            # 独立构建，不链接 libhcomm.so
└── src/
    └── my_plugin.c           # 3 个导出函数 + ops 表实现
```

### 7.2 必须实现的 3 个导出符号

```c
// 1. 返回插件元信息
const HcommNicPluginInfo *HcommNicPluginGetInfo(void) {
    static const HcommNicPluginInfo info = {
        .header = {
            .magicWord = HCOMM_NIC_PLUGIN_INFO_MAGIC_WORD,
            .version   = HCOMM_NIC_PLUGIN_INFO_VERSION,
            .size      = sizeof(HcommNicPluginInfo),
        },
        .name          = "my_plugin",
        .protocolCount = 1,
        .protocols     = {COMM_PROTOCOL_ROCE},  // 替换模式
        // 或 .protocols = {COMM_PROTOCOL_CUSTOM_BASE + 0},  // 拓展模式
    };
    return &info;
}

// 2. 创建 Endpoint
int32_t HcommNicPluginCreateEndpoint(const EndpointDesc *desc,
                                      void **outCtx, HcommNicEndpointOps **outOps) {
    MyEndpointCtx *ctx = malloc(sizeof(MyEndpointCtx));
    // 初始化 ctx...
    *outCtx = ctx;
    *outOps = &kMyEndpointOps;  // 插件自实现的 HcommNicEndpointOps 表
    return 0;
}

// 3. 创建 Channel
int32_t HcommNicPluginCreateChannel(void *epCtx, const HcommChannelDesc *desc,
                                     void **outCtx, HcommNicChannelOps **outOps) {
    MyChannelCtx *ctx = malloc(sizeof(MyChannelCtx));
    // 初始化 ctx（建立连接、交换内存信息等）...
    *outCtx = ctx;
    *outOps = &kMyChannelOps;  // 插件自实现的 HcommNicChannelOps 表
    return 0;
}
```

### 7.3 实现 ops 表

```c
// ---- HcommNicEndpointOps ----
static int32_t MyEpRegisterMemory(void *ctx, const CommMem *mem,
                                   const char *tag, void **handle) {
    // 实现内存注册（如 ibv_reg_mr / urma_reg_mr）
    return 0;
}
static int32_t MyEpUnregisterMemory(void *ctx, void *handle) {
    // 实现内存反注册
    return 0;
}
// ... memoryExport, memoryImport, memoryUnimport, init, destroy 同理

static HcommNicEndpointOps kMyEndpointOps = {
    .header           = {HCOMM_NIC_ENDPOINT_OPS_VERSION, HCOMM_NIC_ENDPOINT_OPS_MAGIC_WORD,
                         sizeof(HcommNicEndpointOps), 0},
    .init             = MyEpInit,
    .registerMemory   = MyEpRegisterMemory,
    .unregisterMemory = MyEpUnregisterMemory,
    .memoryExport     = MyEpMemoryExport,
    .memoryImport     = MyEpMemoryImport,
    .memoryUnimport   = MyEpMemoryUnimport,
    .destroy          = MyEpDestroy,
};

// ---- HcommNicChannelOps ----
// 至少实现 Nbi 数据面条目；若需支持 OnThread 调用也需实现对应条目
static int32_t MyChWriteNbi(void *ctx, void *dst, const void *src, uint64_t len) {
    MyChannelCtx *ch = (MyChannelCtx*)ctx;
    // 实现数据写操作（如 ibv_post_send 等）
    return 0;
}
static int32_t MyChReadNbi(void *ctx, void *dst, const void *src, uint64_t len) { /* ... */ }
static int32_t MyChNotifyRecordNt(void *ctx, uint32_t idx) { /* ... */ }
static int32_t MyChNotifyWaitNt(void *ctx, uint32_t idx, uint32_t to) { /* ... */ }
// 若需 OnThread: 实现 write, read, notifyRecord, notifyWait, fence 等

static HcommNicChannelOps kMyChannelOps = {
    .header             = {HCOMM_NIC_CHANNEL_OPS_VERSION, HCOMM_NIC_CHANNEL_OPS_MAGIC_WORD,
                           sizeof(HcommNicChannelOps), 0},
    .init               = MyChInit,
    .getNotifyNum       = MyChGetNotifyNum,
    // Nbi
    .writeNbi           = MyChWriteNbi,
    .writeWithNotifyNbi = MyChWriteWithNotifyNbi,
    .readNbi            = MyChReadNbi,
    .notifyRecordNt     = MyChNotifyRecordNt,
    .notifyWaitNt       = MyChNotifyWaitNt,
    .fenceNt            = MyChFenceNt,
    // OnThread（如不需要，填 NULL）
    .write              = NULL,
    .writeWithNotify    = NULL,
    .read               = NULL,
    .notifyRecord       = NULL,
    .notifyWait         = NULL,
    .fence              = NULL,
    .destroy            = MyChDestroy,
    .getStatus          = MyChGetStatus,
};
```

### 7.4 构建与部署

```bash
# 1. 构建
cd experimental/base_comm/nic_plugin/<my_plugin>
mkdir build && cd build
cmake .. && make -j

# CMakeLists.txt 要点：
# - 不链接 libhcomm.so
# - 编译选项与 hcomm_nic_plugin.h 头文件路径对齐
# - 生成 .so 文件（如 libmy_plugin.so）

# 2. 部署
cp build/libmy_plugin.so ${ASCEND_HOME_PATH}/hcomm_plugin/

# 3. 验证
# 重启进程，检查日志中 "[NicPlugin] protocol[X] is handled by plugin[my_plugin]" 信息

# 4. 调试（备选路径）
export HCOMM_NIC_PLUGIN_SO=/path/to/build/libmy_plugin.so
```

### 7.5 协议号选取

| 类别 | 协议号范围 | 说明 |
|------|----------|------|
| 内置协议 | 0–8 (`COMM_PROTOCOL_*`) | 替换模式：覆盖内置实现 |
| 自定义协议 | ≥ 1000 (`COMM_PROTOCOL_CUSTOM_BASE`) | 拓展模式：新增协议 |

`HcommNicPluginGetInfo()` 返回的 `protocols[]` 可同时包含内置协议号（替换）和自定义协议号（拓展），最多 4 个。

---

## 8. 性能分析

### 8.1 调用链开销

```
内置 Nbi:
  mov  rax, [rdi + nicOps_offs]   ; load nicOps_ (1 cycle)
  mov  rsi, [rdi + nicCtx_offs]   ; load nicCtx_ (parallel, 0 extra)
  call [rax + writeNbi_offs]      ; indirect call (1-3 cycles)
                                   ; callee: BuiltinWriteNbi — static inline
                                   ; LTO 内联后 ≈ ch->Write(...)
                                   ; 总计: ~2-4 cycles

插件 Nbi:
  ; 与内置完全相同的 2 loads + 1 indirect call
  ; 无分支、无 tag-bit、无额外提取
  ; 总计: ~2-4 cycles

内置 OnThread:
  call [rax + write_offs]          ; 1 indirect → BuiltinWrite
  BuiltinWrite: hrtGetDeviceType + 950? Write : HcclRemoteWrite
                                   ; device 分支在包装函数内部
```

### 8.2 开销对比

| 路径 | 开销 | 说明 |
|------|------|------|
| 内置 Nbi | ~2-4 cycles | 等价于当前虚函数调用 |
| 插件 Nbi | ~2-4 cycles | 与内置完全一致 |
| 内置 OnThread | ~3-6 cycles | 含 device 判断（从 dispatch 层移入） |
| 插件 OnThread | ~2-4 cycles | 插件自实现，无额外包装 |

---

## 9. 边界场景

| 场景 | 处理策略 |
|------|---------|
| 插件 ops 表部分条目为 NULL | 调用方通过 `header.size` 检测；若误调用，通过 `CHK_PTR` 宏防御 |
| 同一协议多插件冲突 | 按文件名字典序加载，后加载覆盖先加载，WARNING 日志 |
| 插件 .so 加载失败 | `dlclose` 释放句柄，WARNING 日志，继续处理下一个 so |

---

## 10. 约束与限制

| # | 约束 | 类型 | 说明 |
|---|------|------|------|
| C1 | `nicOps_` 不可变 | 设计约束 | 创建时 set 一次，运行时只读 |
| C2 | 插件仅在 HOST endpoint | 运行期约束 | `ENDPOINT_LOC_TYPE_HOST` + `aclrtGetDeviceCount = 0` |
| C3 | 进程级生命周期 | 运行期约束 | 不 `dlclose`；进程退出时 OS 回收 |
| C4 | 单协议单插件 | 设计约束 | `ProtocolPlugins` 为 1:1 映射 |
| C5 | 不修改内置子类 | 设计约束 | 10+ 子类零修改 |
| C6 | 公开 API 不变 | 兼容性约束 | `include/` 零改动 |
| C7 | Handle 类型不变 | 兼容性约束 | 无 tag-bit |
| C8 | Op 线程安全由插件保证 | 设计约束 | 框架不做加锁 |

---

## 11. 兼容性

- **API**：`include/hcomm_primitives.h`、`include/hcomm_res.h`、`include/hcomm_res_defs.h` 零改动
- **ABI**：基类新增字段在末尾非虚，默认 `nullptr`，已有子类布局不变
- **构建**：`ENABLE_EXPERIMENTAL=OFF` 时行为等价原版本

---

## 12. 测试方案

| 层级 | 内容 | 方法 |
|------|------|------|
| 单元 | ABI 签名稳定性 | 验证导出符号类型不变 |
| 单元 | `NicPluginLoader` 加载/校验/映射/冲突 | mock .so 全覆盖 |
| 单元 | `kBuiltinChannelOps` / `kBuiltinEndpointOps` 包装函数 | 验证转发正确性 |
| 集成 | 插件 Endpoint → Channel → Write/Read/Notify/Fence | experimental RoCE/UB 插件 + UT |
| 集成 | 拓展协议（自定义协议号）端到端 | mock 新协议插件 |
| 集成 | 内置路径回归 | `ENABLE_EXPERIMENTAL=ON` 内置通道正常 |

---

## 13. 文件变更清单

| 操作 | 文件 | 说明 |
|------|------|------|
| 修改 | `.../nic_plugin/hcomm_nic_plugin.h` | Channel ops 增加 OnThread 条目 |
| 修改 | `.../channels/channel.h` | 新增 `nicOps_` / `nicCtx_` / `SetNicOps()` |
| 修改 | `.../endpoints/endpoint.h` | 同上 |
| 新增 | `.../channels/builtin_channel_ops.h` | `kBuiltinChannelOps` 18 条目 |
| 新增 | `.../endpoints/builtin_endpoint_ops.h` | `kBuiltinEndpointOps` 7 条目 |
| 新增 | `.../nic_plugin/nic_plugin_holder.h` | `PluginChannelHolder` / `PluginEndpointHolder` |
| 修改 | `.../channel_process.cc` | `SetNicOps(&kBuiltinChannelOps, this)` |
| 修改 | `.../hcomm_c_adpt.cc` | 创建注入 + Endpoint 全接口 ops 调用 |
| 修改 | `.../cpu_primitives_c_adpt.cc` | Channel 全接口 ops 调用 |
| 修改 | `.../nic_plugin/nic_plugin_manager.h` | 精简 API |
| 修改 | `.../nic_plugin/nic_plugin_manager.cc` | 创建辅助 |
| 修改 | `experimental/.../nic_plugin_ops.h` | 适配 OnThread 条目标填 |
| 修改 | `experimental/.../host_roce_plugin.cc` | 适配 |
| 修改 | `experimental/.../host_ub_plugin.cc` | 适配 |

---

## 14. 风险评估

| 风险 | 等级 | 应对 |
|------|------|------|
| 基类新增字段影响已有子类 ABI | 低 | public 末尾非虚字段，默认 `nullptr`；UT 覆盖所有子类 |
| `kBuiltinOps` static inline 跨 .o 重复 | 低 | `static` 限定或改为 `weak` 单定义 |
| 插件 so 加载失败影响内置通道 | 极低 | `std::call_once` 内早期 return |
| `nicOps_` 为 NULL 时被分派 | 极低 | 创建流程保证每对象都填入 ops 表；UT 覆盖 |

---

## 15. 替代方案

| 方案 | 优点 | 缺点 | 结论 |
|------|------|------|------|
| 入口级 tag-bit 分支分发 | 改动最小 | 30+ 处热路径分支 | 不采用 |
| C++ 虚函数适配器子类 | 不改基类 | 虚函数开销 | 不采用 |
| **C ops 表嵌入基类** | 零分支、等价性能 | 需修改基类（非侵入式） | 采用 |

---

## 16. 评审记录

评审过程在 PR 评论区进行，详细评审意见请参阅对应的 PR 评论。
