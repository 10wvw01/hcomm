# Profiling 模块代码解析

## 1. 功能描述

Profiling 模块负责 HCCL 集合通信任务的性能数据采集与上报，是 HCCL DFX（诊断与可观测性）体系的核心组件。模块在 Host 侧和 AICPU 侧分别部署，提供统一的 Profiling 能力。

核心能力：

1. **通信任务上报**：将集合通信任务（AllReduce、Broadcast 等）的执行信息上报给 Profiling 框架
2. **算子信息上报**：上报通信算子的起止时间、算子类型等关键指标（仅 Host 侧）
3. **MC2 通信信息上报**：上报 MC2 通信域的 Stream、Rank 等元信息（仅 Host 侧）
4. **Kernel 上报**：上报 CCU Kernel 的执行时间线信息（仅 Host 侧）
5. **Profiling 状态更新**：根据任务队列消费进度更新 Profiling 统计信息
6. **Profiling 开关管理**：响应 Profiling 框架的订阅/取消订阅命令，控制数据采集的启停

### 运行环境分工

| 能力 | Host 侧（HcclCommProfiling） | AICPU 侧（HcclCommProfilingLite） |
|------|------|------|
| 通信任务上报 | ✅ 支持 cachedReq 参数 | ✅ 不区分缓存请求 |
| 算子信息上报 | ✅ ReportOp | ❌ 不支持 |
| MC2 通信信息上报 | ✅ ReportMc2CommInfo | ❌ 不支持 |
| Kernel 上报 | ✅ ReportKernel | ❌ 不支持 |
| Profiling 状态更新 | ✅ | ✅ |
| 任务管理器 | MirrorTaskManager（多设备） | MirrorTaskManagerLite（单设备） |
| 上报处理器 | ProfilingHandler（单例） | ProfilingHandlerLite（单例） |

## 2. 目录描述

```
profiling/
├── CMakeLists.txt                          # 顶层构建，包含 aicpu 和 host 子目录
├── host/
│   ├── CMakeLists.txt                      # Host 侧构建，编译 hcclCommProfiling.cc
│   ├── hcclCommProfiling.h                 # Host 侧 Profiling 门面类定义
│   └── hcclCommProfiling.cc                # Host 侧 Profiling 门面类实现
└── aicpu/
    ├── CMakeLists.txt                      # AICPU 侧构建，编译 hcclCommProfilingLite.cc
    ├── hcclCommProfilingLite.h             # AICPU 侧 Profiling 门面类定义
    ├── hcclCommProfilingLite.cc            # AICPU 侧 Profiling 门面类实现
    ├── aicpu_ts_urma_dfx_kernel.h          # [已废弃] URMA DFX Kernel
    └── aicpu_ts_urma_dfx_kernel.cc         # [已废弃] URMA DFX Kernel
```

### 文件关系

| 文件 | 功能 | 依赖关系 |
|------|------|----------|
| host/hcclCommProfiling.h | Host 侧 Profiling 门面类声明 | 依赖 MirrorTaskManager、ProfilingReporter |
| host/hcclCommProfiling.cc | Host 侧 Profiling 门面类实现 | 依赖 profiling_reporter.h、profiling_handler.h、dlprof_function.h |
| aicpu/hcclCommProfilingLite.h | AICPU 侧 Profiling 门面类声明 | 依赖 MirrorTaskManagerLite、ProfilingReporterLite |
| aicpu/hcclCommProfilingLite.cc | AICPU 侧 Profiling 门面类实现 | 依赖 profiling_reporter_lite.h、mirror_task_manager_lite.h |

### 模块文件交互

```mermaid
graph TB
    subgraph 外部调用者
        Caller[CollComm 通信域]
    end

    subgraph Host侧
        HCP[HcclCommProfiling]
        PR[ProfilingReporter]
        PH[ProfilingHandler]
        MTM[MirrorTaskManager]
        DPF[DlProfFunction]
    end

    subgraph AICPU侧
        HCPL[HcclCommProfilingLite]
        PRL[ProfilingReporterLite]
        PHL[ProfilingHandlerLite]
        MTML[MirrorTaskManagerLite]
    end

    Caller -->|Profiling接口| HCP
    Caller -->|Profiling接口| HCPL
    HCP --> PR
    HCP --> PH
    PR --> MTM
    PR --> PH
    PH --> DPF
    HCPL --> PRL
    HCPL --> PHL
    PRL --> MTML
    PRL --> PHL
```

## 3. 流程描述

### 3.1 初始化流程

#### 3.1.1 Host 侧初始化流程

```mermaid
sequenceDiagram
    participant Caller as 外部调用者
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter
    participant PH as ProfilingHandler

    Caller->>HCP: 构造函数(deviceId, mirrorTaskManager)
    Note right of HCP: 保存 mirrorTaskManager 指针
    HCP->>PR: make_unique(mirrorTaskManager, ProfilingHandler::GetInstance())
    Note right of PR: 创建 ProfilingReporter 实例
```

#### 3.1.2 AICPU 侧初始化流程

```mermaid
sequenceDiagram
    participant Caller as 外部调用者
    participant HCPL as HcclCommProfilingLite
    participant PRL as ProfilingReporterLite
    participant PHL as ProfilingHandlerLite

    Caller->>HCPL: 构造函数(deviceId, mirrorTaskManagerLite)
    Note right of HCPL: 保存 mirrorTaskManagerLite 指针
    HCPL->>PRL: make_unique(mirrorTaskManagerLite, ProfilingHandlerLite::GetInstance(), true)
    Note right of PRL: 创建 ProfilingReporterLite，isIndop=true
```

### 3.2 任务上报流程

#### 3.2.1 Host 侧任务上报流程

```mermaid
sequenceDiagram
    participant Caller as 外部调用者
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter

    Caller->>HCP: ReportAllTasks(cachedReq)
    alt profilingReporter_ 非空
        HCP->>PR: ReportAllTasks(cachedReq)
        Note right of PR: 遍历任务队列上报
    else profilingReporter_ 为空
        Note right of HCP: 跳过上报
    end
```

#### 3.2.2 AICPU 侧任务上报流程

```mermaid
sequenceDiagram
    participant Caller as 外部调用者
    participant HCPL as HcclCommProfilingLite
    participant PRL as ProfilingReporterLite

    Caller->>HCPL: ReportAllTasks()
    alt profilingReporterLite_ 非空
        HCPL->>PRL: ReportAllTasks()
        Note right of PRL: 遍历任务队列上报
    else profilingReporterLite_ 为空
        Note right of HCPL: 跳过上报
    end
```

### 3.3 算子与通信信息上报流程（仅 Host 侧）

#### 3.3.1 算子信息上报流程

```mermaid
sequenceDiagram
    participant Caller as 外部调用者
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter

    Caller->>HCP: ReportOp(beginTime, cachedReq, opbased)
    alt profilingReporter_ 非空
        HCP->>PR: ReportOp(beginTime, cachedReq, opbased)
        Note right of PR: 上报算子起止时间和类型
    end
```

#### 3.3.2 MC2 通信信息上报流程

```mermaid
sequenceDiagram
    participant Caller as 外部调用者
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter

    Caller->>HCP: ReportMc2CommInfo(mc2CommInfo)
    alt profilingReporter_ 非空
        HCP->>PR: CallReportMc2CommInfo(FreeStreamId, streamsId, groupname, myRankId, rankSize, parentRankId)
        Note right of PR: 上报MC2通信域Stream和Rank信息
    end
```

#### 3.3.3 Kernel 上报流程

```mermaid
sequenceDiagram
    participant Caller as 外部调用者
    participant HCP as HcclCommProfiling
    participant DPF as DlProfFunction
    participant PH as ProfilingHandler

    Caller->>HCP: ReportKernel(beginTime, commTag, kernelName, threadId, cachedReq)
    HCP->>DPF: dlMsprofSysCycleTime()
    Note right of DPF: 获取当前系统周期时间作为 endTime
    HCP->>DPF: dlMsprofStr2Id(kernelName)
    Note right of DPF: 将 kernelName 哈希为 cmdItemId
    HCP->>PH: ReportNodeApi(beginTime, endTime, cmdItemId, threadId, cachedReq)
    Note right of PH: 上报 Node API 事件
    HCP->>PH: ReportNodeBasicInfo(endTime, cmdItemId, threadId, cachedReq)
    Note right of PH: 上报 Node 基础信息
```

### 3.4 Profiling 状态更新流程

#### 3.4.1 Host 侧状态更新流程

```mermaid
sequenceDiagram
    participant Caller as 外部调用者
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter

    Caller->>HCP: UpdateProfStat()
    alt profilingReporter_ 非空
        HCP->>PR: UpdateProfStat()
        Note right of PR: 更新任务队列消费位置统计
    end
```

#### 3.4.2 AICPU 侧状态更新流程

```mermaid
sequenceDiagram
    participant Caller as 外部调用者
    participant HCPL as HcclCommProfilingLite
    participant PRL as ProfilingReporterLite

    Caller->>HCPL: UpdateProfStat()
    alt profilingReporterLite_ 非空
        HCPL->>PRL: UpdateProfStat()
        Note right of PRL: 更新任务队列消费位置统计
    end
```

## 4. 接口描述（类图）

```mermaid
classDiagram
    class HcclCommProfiling {
        -MirrorTaskManager* mirrorTaskManager_
        -unique_ptr~ProfilingReporter~ profilingReporter_
        +HcclCommProfiling(u32 deviceId, MirrorTaskManager* mirrorTaskManager)
        +ReportAllTasks(bool cachedReq) void
        +ReportOp(uint64_t beginTime, bool cachedReq, bool opbased) void
        +ReportMc2CommInfo(Mc2CommInfo& mc2CommInfo) void
        +UpdateProfStat() void
        +GetMirrorTaskManager() MirrorTaskManager*
        +ReportKernel(uint64_t beginTime, string& commTag, string& kernelName, uint32_t threadId, bool cachedReq) HcclResult
    }

    class HcclCommProfilingLite {
        -MirrorTaskManagerLite* mirrorTaskManagerLite_
        -unique_ptr~ProfilingReporterLite~ profilingReporterLite_
        +HcclCommProfilingLite(DevId deviceId, MirrorTaskManagerLite* mirrorTaskManagerLite)
        +ReportAllTasks() void
        +UpdateProfStat() void
        +GetMirrorTaskManagerLite() MirrorTaskManagerLite*
    }

    class ProfilingReporter {
        -MirrorTaskManager* mirrorTaskMgr_
        -bool enableHcclL1_
        -ProfilingHandler* profilingHandler_
        +ProfilingReporter(MirrorTaskManager*, ProfilingHandler*)
        +Init() void
        +ReportOp(uint64_t beginTime, bool cachedReq, bool opbased) void
        +ReportAllTasks(bool cachedReq) void
        +UpdateProfStat() void
        +CallReportMc2CommInfo(...) void
    }

    class ProfilingReporterLite {
        -MirrorTaskManagerLite* mirrorTaskMgrLite_
        -ProfilingHandlerLite* profilingHandlerLite_
        -map lastPoses_
        +ProfilingReporterLite(MirrorTaskManagerLite*, ProfilingHandlerLite*, bool isIndop)
        +Init() void
        +ReportAllTasks() void
        +UpdateProfStat() void
    }

    class ProfilingHandler {
        -static ProfilingHandler instance_
        -bool enableHostApi_
        -bool enableHcclNode_
        -bool enableHcclL0_
        -bool enableHcclL1_
        +GetInstance() ProfilingHandler&$
        +ReportNodeApi(uint64_t beginTime, uint64_t endTime, uint64_t cmdItemId, uint32_t threadId, bool cachedReq) void
        +ReportNodeBasicInfo(uint64_t timeStamp, uint64_t cmdItemId, uint32_t threadId, bool cachedReq) void
        +ReportHostApi(OpType opType, uint64_t beginTime, uint64_t endTime, bool cachedReq, bool isAiCpu) void
        +ReportHcclOp(DfxOpInfo& opInfo, bool cachedReq) void
    }

    class ProfilingHandlerLite {
        -static ProfilingHandlerLite instance_
        -bool enableHcclL0_
        -bool enableHcclL1_
        +GetInstance() ProfilingHandlerLite&$
        +ReportHcclOpInfo(DfxOpInfo& opInfo) void
        +ReportHcclTaskDetails(vector~TaskInfo~& taskInfo) void
        +UpdateProfSwitch() void
    }

    class DlProfFunction {
        -static DlProfFunction instance_
        -bool initializedFlag_
        -void* handle_
        +GetInstance() DlProfFunction&$
        +dlMsprofSysCycleTime() function
        +dlMsprofStr2Id() function
    }

    class Mc2CommInfo {
        +u32 FreeStreamId
        +vector~u32~ streamsId
        +string groupname
        +u32 myRankId
        +u32 rankSize
        +u32 parentRankId
    }

    HcclCommProfiling o-- ProfilingReporter : 持有
    HcclCommProfiling o-- MirrorTaskManager : 持有指针
    HcclCommProfiling ..> ProfilingHandler : 通过Reporter间接访问
    HcclCommProfiling ..> DlProfFunction : ReportKernel直接调用
    HcclCommProfiling --> Mc2CommInfo : 使用

    HcclCommProfilingLite o-- ProfilingReporterLite : 持有
    HcclCommProfilingLite o-- MirrorTaskManagerLite : 持有指针
    HcclCommProfilingLite ..> ProfilingHandlerLite : 通过Reporter间接访问

    ProfilingReporter o-- MirrorTaskManager : 持有指针
    ProfilingReporter ..> ProfilingHandler : 调用上报接口

    ProfilingReporterLite o-- MirrorTaskManagerLite : 持有指针
    ProfilingReporterLite ..> ProfilingHandlerLite : 调用上报接口

    ProfilingHandler ..> DlProfFunction : 通过dlopen调用Profiling SDK
```

## 5. 接口描述

### HcclCommProfiling（Host 侧）

| 接口名 | 类型 | 参数 | 返回值 | 功能说明 |
|--------|------|------|--------|----------|
| HcclCommProfiling | 公有 | u32 deviceId, MirrorTaskManager* mirrorTaskManager | - | 构造函数，保存任务管理器指针，创建 ProfilingReporter 实例 |
| ReportAllTasks | 公有 | bool cachedReq = false | void | 上报所有通信任务；cachedReq=true 表示缓存请求模式，通过 ProfilingReporter::ReportAllTasks 实现 |
| ReportOp | 公有 | uint64_t beginTime, bool cachedReq, bool opbased | void | 上报算子信息，包括起止时间和算子模式（opbased），通过 ProfilingReporter::ReportOp 实现 |
| ReportMc2CommInfo | 公有 | const Mc2CommInfo& mc2CommInfo | void | 上报 MC2 通信域信息，将 Mc2CommInfo 字段拆分后调用 ProfilingReporter::CallReportMc2CommInfo |
| UpdateProfStat | 公有 | - | void | 更新 Profiling 统计，通过 ProfilingReporter::UpdateProfStat 实现 |
| GetMirrorTaskManager | 公有 | - | MirrorTaskManager* | 获取内部持有的 MirrorTaskManager 指针 |
| ReportKernel | 公有 | uint64_t beginTime, const string& commTag, const string& kernelName, uint32_t threadId, bool cachedReq | HcclResult | 上报 CCU Kernel 信息；调用 DlProfFunction 获取 endTime 和 cmdItemId，再调用 ProfilingHandler 上报 NodeApi 和 NodeBasicInfo |

### HcclCommProfilingLite（AICPU 侧）

| 接口名 | 类型 | 参数 | 返回值 | 功能说明 |
|--------|------|------|--------|----------|
| HcclCommProfilingLite | 公有 | DevId deviceId, MirrorTaskManagerLite* mirrorTaskManagerLite | - | 构造函数，保存任务管理器指针，创建 ProfilingReporterLite 实例（isIndop=true） |
| ReportAllTasks | 公有 | - | void | 上报所有通信任务，通过 ProfilingReporterLite::ReportAllTasks 实现 |
| UpdateProfStat | 公有 | - | void | 更新 Profiling 统计，通过 ProfilingReporterLite::UpdateProfStat 实现 |
| GetMirrorTaskManagerLite | 公有 | - | MirrorTaskManagerLite* | 获取内部持有的 MirrorTaskManagerLite 指针 |

## 6. 使用限制

### 支持的场景

| 场景 | Host 侧 | AICPU 侧 | 说明 |
|------|---------|----------|------|
| 通信任务上报 | ✅ | ✅ | Host 侧支持 cachedReq 参数区分缓存模式 |
| 算子信息上报 | ✅ | ❌ | 仅 Host 侧支持 ReportOp |
| MC2 通信信息上报 | ✅ | ❌ | 仅 Host 侧支持 ReportMc2CommInfo |
| Kernel 上报 | ✅ | ❌ | 仅 Host 侧支持 ReportKernel |
| Profiling 状态更新 | ✅ | ✅ | 两端均支持 |
| 多设备任务管理 | ✅ | ❌ | Host 侧 MirrorTaskManager 支持多设备队列映射 |

### 规格约束

1. **设备数上限**：Host 侧 ProfilingReporter 的 `allLastPoses_` 静态数组大小为 `REPORTER_MAX_MODULE_DEVICE_NUM = 65`，即最多支持 65 个设备的 Profiling 位置记录
2. **ProfilingHandler 单例模式**：Host 侧和 AICPU 侧的 ProfilingHandler/ProfilingHandlerLite 均为单例，全局唯一，禁止拷贝和赋值
3. **DlProfFunction 动态加载**：Host 侧 ReportKernel 依赖 DlProfFunction 通过 `dlopen` 动态加载 Profiling SDK 函数，若 SDK 不可用则调用 stub 函数
4. **空指针保护**：所有上报接口在调用 Reporter 前均检查指针非空，避免空指针解引用
5. **EXCEPTION_CATCH 宏**：ReportKernel 中使用 EXCEPTION_CATCH 宏捕获 ProfilingHandler 上报异常，失败时返回 HCCL_E_PTR

### 已知限制

1. **aicpu_ts_urma_dfx_kernel 已废弃**：AICPU 侧的 aicpu_ts_urma_dfx_kernel.h/.cc 文件已废弃，不再维护，但 CMakeLists.txt 中仍保留编译项
2. **AICPU 侧能力有限**：AICPU 侧不支持 ReportOp、ReportMc2CommInfo、ReportKernel，仅支持基本的任务上报和状态更新
3. **Mc2CommInfo 无校验**：ReportMc2CommInfo 接口不校验 mc2CommInfo 中 streamsId 向量的长度，由底层 CallReportMc2CommInfo 处理
4. **线程安全**：Host 侧 ProfilingHandler 内部通过多个 mutex（cacheTaskInfosMutex_、cachedTaskApiInfoMutex_ 等）保护缓存数据；AICPU 侧 ProfilingHandlerLite 未使用锁，依赖单线程执行环境
