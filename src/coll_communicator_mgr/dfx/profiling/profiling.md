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
| Profiling SDK 调用方式 | DlProfFunction（dlopen 动态加载 libprofapi.so） | \_\_attribute\_\_((weak)) 弱符号链接 |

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

### Profiling 文件交互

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
    end

    subgraph AICPU侧
        HCPL[HcclCommProfilingLite]
        PRL[ProfilingReporterLite]
        PHL[ProfilingHandlerLite]
        MTML[MirrorTaskManagerLite]
    end

    subgraph 外部组件
        Profapi[profapi组件]
        RTS[rts组件]
    end

    Caller -->|Profiling接口| HCP
    Caller -->|Profiling接口| HCPL
    HCP --> PR
    HCP --> PH
    PR --> MTM
    PR --> PH
    PH -->|dlMsprofReportApi等| Profapi
    HCPL --> PRL
    PRL --> MTML
    PRL --> PHL
    PHL -->|MsprofReportAdditionalInfo| Profapi
    HCP -->|dlMsprofSysCycleTime/dlMsprofStr2Id| Profapi
    PH -->|orion_adapter_rts.h| RTS
```

## 3. 流程描述

### 3.1 初始化流程

#### 3.1.1 Host 侧初始化流程

```mermaid
sequenceDiagram
    participant Caller as CollComm
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter
    participant PH as ProfilingHandler
    participant Profapi as profapi组件

    Caller->>HCP: 构造函数(deviceId, mirrorTaskManager)
    Note right of HCP: 保存 mirrorTaskManager 指针
    HCP->>PR: make_unique(mirrorTaskManager, ProfilingHandler::GetInstance())
    Note right of PR: 创建 ProfilingReporter，关联任务管理器和上报处理器
    HCP->>PH: GetInstance()
    Note right of PH: 获取单例；Init时通过dlMsprofRegisterCallback注册回调到profapi组件
```

#### 3.1.2 AICPU 侧初始化流程

```mermaid
sequenceDiagram
    participant Caller as CollComm
    participant HCPL as HcclCommProfilingLite
    participant PRL as ProfilingReporterLite
    participant PHL as ProfilingHandlerLite

    Caller->>HCPL: 构造函数(deviceId, mirrorTaskManagerLite)
    Note right of HCPL: 保存 mirrorTaskManagerLite 指针
    HCPL->>PRL: make_unique(mirrorTaskManagerLite, ProfilingHandlerLite::GetInstance(), true)
    Note right of PRL: 创建 ProfilingReporterLite，isIndop=true
    HCPL->>PHL: GetInstance()
    Note right of PHL: 获取单例；通过弱符号链接profapi组件的MsprofRegisterCallback
```

### 3.2 任务上报流程

#### 3.2.1 Host 侧任务上报流程

```mermaid
sequenceDiagram
    participant Caller as CollComm
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter
    participant PH as ProfilingHandler
    participant Profapi as profapi组件

    Caller->>HCP: ReportAllTasks(cachedReq)
    alt profilingReporter_ 非空
        HCP->>PR: ReportAllTasks(cachedReq)
        Note right of PR: 遍历MirrorTaskManager中的任务队列
        PR->>PH: ReportHcclTaskDetails(taskInfo, cachedReq)
        Note right of PH: 组装MsprofHcclInfo/MsprofDpuHcclTrack
        PH->>Profapi: dlMsprofReportAdditionalInfo
        Note right of Profapi: 上报Task详细信息
    else profilingReporter_ 为空
        Note right of HCP: 跳过上报
    end
```

#### 3.2.2 AICPU 侧任务上报流程

```mermaid
sequenceDiagram
    participant Caller as CollComm
    participant HCPL as HcclCommProfilingLite
    participant PRL as ProfilingReporterLite
    participant PHL as ProfilingHandlerLite
    participant Profapi as profapi组件

    Caller->>HCPL: ReportAllTasks()
    alt profilingReporterLite_ 非空
        HCPL->>PRL: ReportAllTasks()
        Note right of PRL: 遍历MirrorTaskManagerLite中的任务队列
        PRL->>PHL: ReportHcclTaskDetails(taskInfo)
        Note right of PHL: 组装MsprofAicpuHcclTaskInfo
        PHL->>Profapi: MsprofReportAdditionalInfo
        Note right of Profapi: 通过弱符号调用上报Task详细信息
    else profilingReporterLite_ 为空
        Note right of HCPL: 跳过上报
    end
```

### 3.3 算子与通信信息上报流程（仅 Host 侧）

#### 3.3.1 算子信息上报流程

```mermaid
sequenceDiagram
    participant Caller as CollComm
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter
    participant PH as ProfilingHandler
    participant Profapi as profapi组件

    Caller->>HCP: ReportOp(beginTime, cachedReq, opbased)
    alt profilingReporter_ 非空
        HCP->>PR: ReportOp(beginTime, cachedReq, opbased)
        PR->>PH: ReportHostApi(opType, beginTime, endTime, cachedReq, isAiCpu)
        PH->>Profapi: dlMsprofReportApi(MsprofApi)
        Note right of Profapi: level=ACL_LEVEL, 上报Host API时间戳
    end
```

#### 3.3.2 MC2 通信信息上报流程

```mermaid
sequenceDiagram
    participant Caller as CollComm
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter
    participant PH as ProfilingHandler
    participant Profapi as profapi组件

    Caller->>HCP: ReportMc2CommInfo(mc2CommInfo)
    alt profilingReporter_ 非空
        HCP->>PR: CallReportMc2CommInfo(FreeStreamId, streamsId, ...)
        PR->>PH: ReportHcclMC2CommInfo(...)
        Note right of PH: 组装ProfilingDeviceCommResInfo，每8个streamId一组
        PH->>Profapi: dlMsprofReportAdditionalInfo(MsprofAdditionalInfo)
        Note right of Profapi: level=NODE_LEVEL, type=MC2_COMMINFO
    end
```

#### 3.3.3 Kernel 上报流程

```mermaid
sequenceDiagram
    participant Caller as CollComm
    participant HCP as HcclCommProfiling
    participant PH as ProfilingHandler
    participant Profapi as profapi组件

    Caller->>HCP: ReportKernel(beginTime, commTag, kernelName, threadId, cachedReq)
    HCP->>Profapi: dlMsprofSysCycleTime()
    Note right of Profapi: 获取当前系统周期时间作为 endTime
    HCP->>Profapi: dlMsprofStr2Id(kernelName)
    Note right of Profapi: 将 kernelName 哈希为 cmdItemId
    HCP->>PH: ReportNodeApi(beginTime, endTime, cmdItemId, threadId, cachedReq)
    PH->>Profapi: dlMsprofReportApi(MsprofApi)
    Note right of Profapi: level=NODE_LEVEL, type=NODE_LAUNCH_TYPE
    HCP->>PH: ReportNodeBasicInfo(endTime, cmdItemId, threadId, cachedReq)
    PH->>Profapi: dlMsprofReportCompactInfo(MsprofCompactInfo)
    Note right of Profapi: level=NODE_LEVEL, type=NODE_BASIC_INFO_TYPE
```

### 3.4 Profiling 状态更新流程

#### 3.4.1 Host 侧状态更新流程

```mermaid
sequenceDiagram
    participant Caller as CollComm
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter

    Caller->>HCP: UpdateProfStat()
    alt profilingReporter_ 非空
        HCP->>PR: UpdateProfStat()
        Note right of PR: 更新任务队列消费位置(lastPoses)统计
    end
```

#### 3.4.2 AICPU 侧状态更新流程

```mermaid
sequenceDiagram
    participant Caller as CollComm
    participant HCPL as HcclCommProfilingLite
    participant PRL as ProfilingReporterLite

    Caller->>HCPL: UpdateProfStat()
    alt profilingReporterLite_ 非空
        HCPL->>PRL: UpdateProfStat()
        Note right of PRL: 更新任务队列消费位置(lastPoses)统计
    end
```

### 3.5 Profiling 开关控制流程

#### 3.5.1 Host 侧开关控制流程

```mermaid
sequenceDiagram
    participant Profapi as profapi组件
    participant PH as ProfilingHandler
    participant DPF as DlProfFunction

    Profapi->>PH: CommandHandleWrapper(rtType, data, len)
    Note right of PH: profapi组件通过回调通知开关状态变更
    PH->>PH: CommandHandle(rtType, data, len)
    Note right of PH: 根据rtType解析开关掩码，更新enableHostApi_/enableHcclNode_/enableHcclL0_/enableHcclL1_
    PH->>DPF: dlMsprofRegTypeInfo(level, type, name)
    Note right of DPF: 向profapi组件注册类型映射
```

#### 3.5.2 AICPU 侧开关控制流程

```mermaid
sequenceDiagram
    participant Profapi as profapi组件
    participant PHL as ProfilingHandlerLite

    PHL->>PHL: UpdateProfSwitch()
    Note right of PHL: 主动查询profapi组件开关状态
    PHL->>Profapi: AdprofCheckFeatureIsOn(feature)
    Note right of Profapi: 检查L0/L1开关是否开启
    PHL->>PHL: SetProL0On/SetProL1On
    Note right of PHL: 更新enableHcclL0_/enableHcclL1_
```

### 3.6 上报级别与类型常量汇总

| 常量名 | 值 | 说明 |
|--------|-----|------|
| MSPROF_REPORT_ACL_LEVEL | 20000 | ACL 级别，用于 Host API 上报 |
| MSPROF_REPORT_NODE_LEVEL | 10000 | Node 级别，用于 Node BasicInfo / HCCL OP / MC2 CommInfo 上报 |
| MSPROF_REPORT_HCCL_NODE_LEVEL | 5500 | HCCL Node 级别，用于 Task 详细信息 / CCU 信息上报 |
| MSPROF_REPORT_ACL_HOST_HCCL_BASE_TYPE | 0x070000 | ACL Host HCCL 基础类型 |
| MSPROF_REPORT_NODE_LAUNCH_TYPE | 5 | Node Launch 类型，用于 ReportNodeApi |
| MSPROF_REPORT_NODE_BASIC_INFO_TYPE | 0 | Node 基本信息类型，用于 ReportNodeBasicInfo |
| MSPROF_REPORT_NODE_HCCL_OP_INFO_TYPE | 10 | Node HCCL OP 信息类型 |
| MSPROF_REPORT_NODE_MC2_COMMINFO_TYPE | 12 | Node MC2 通信资源信息类型 |
| MSPROF_REPORT_HCCL_MASTER_TYPE | 0x010001 | HCCL 主流类型 |
| MSPROF_REPORT_HCCL_SLAVE_TYPE | 0x010002 | HCCL 从流类型 |
| MSPROF_REPORT_CCU_TASK_INFO | 14 | CCU Task 信息类型 |
| MSPROF_REPORT_CCU_WAIT_SIGNAL_INFO | 15 | CCU Wait Signal 信息类型 |
| MSPROF_REPORT_CCU_GROUP_INFO | 16 | CCU Group 信息类型 |

### 3.7 开关控制与上报内容对应关系

| 开关 | 对应 Mask | 控制的上报内容 |
|------|----------|---------------|
| enableHostApi_ | PROF_ACL_API_MASK (0x1) | Host API 时间戳上报（ReportAclApi、ReportNodeApi、ReportHcclOpApi、ReportHcclOpInfo、ReportMc2AdditionInfo） |
| enableHcclL0_ | PROF_TASK_TIME_MASK (0x800) | HCCL 算子粒度打点（ReportHcclOpApi） |
| enableHcclNode_ | PROF_TASK_TIME_L1_MASK (0x2) | Task 粒度打点（ReportHcclTaskApi） |
| enableHcclL1_ | PROF_TASK_TIME_L1_MASK (0x2) | Task 详细信息上报（CallAddtionInfo、ReportNodeBasicInfo） |
| enableHcclL2_ | PROF_TASK_TIME_L2_MASK (0x2000) | CCU 详细信息上报（ReportCcuInfo） |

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
        +CallReportMc2CommInfo(u32 kfcStreamId, vector~u32~ aicpuStreamsId, string id, RankId myRank, u32 rankSize, RankId rankInParentComm) void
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
    HcclCommProfiling ..> profapi组件 : dlMsprofSysCycleTime/dlMsprofStr2Id
    HcclCommProfiling --> Mc2CommInfo : 使用

    HcclCommProfilingLite o-- ProfilingReporterLite : 持有
    HcclCommProfilingLite o-- MirrorTaskManagerLite : 持有指针
    HcclCommProfilingLite ..> ProfilingHandlerLite : 通过Reporter间接访问

    ProfilingReporter o-- MirrorTaskManager : 持有指针
    ProfilingReporter ..> ProfilingHandler : 调用上报接口

    ProfilingReporterLite o-- MirrorTaskManagerLite : 持有指针
    ProfilingReporterLite ..> ProfilingHandlerLite : 调用上报接口

    ProfilingHandler ..> profapi组件 : dlMsprofReportApi/dlMsprofReportCompactInfo/dlMsprofReportAdditionalInfo
    ProfilingHandler ..> rts组件 : orion_adapter_rts.h
    ProfilingHandlerLite ..> profapi组件 : MsprofReportAdditionalInfo/AdprofReportAdditionalInfo
```

## 5. 接口描述

### HcclCommProfiling（Host 侧）

| 接口名 | 类型 | 参数 | 返回值 | 功能说明 |
|--------|------|------|--------|----------|
| HcclCommProfiling | 公有 | u32 deviceId, MirrorTaskManager\* mirrorTaskManager | - | 构造函数，保存任务管理器指针，创建 ProfilingReporter 实例（关联 ProfilingHandler::GetInstance()） |
| ReportAllTasks | 公有 | bool cachedReq = false | void | 上报所有通信任务；cachedReq=true 表示缓存请求模式，委托 ProfilingReporter::ReportAllTasks 遍历任务队列并通过 ProfilingHandler 上报 |
| ReportOp | 公有 | uint64_t beginTime, bool cachedReq, bool opbased | void | 上报算子信息，委托 ProfilingReporter::ReportOp，最终通过 ProfilingHandler::ReportHostApi 调用 profapi 组件 dlMsprofReportApi 上报 |
| ReportMc2CommInfo | 公有 | const Mc2CommInfo& mc2CommInfo | void | 上报 MC2 通信域信息，将 Mc2CommInfo 字段拆分后调用 ProfilingReporter::CallReportMc2CommInfo，最终通过 dlMsprofReportAdditionalInfo 上报 |
| UpdateProfStat | 公有 | - | void | 更新 Profiling 统计，委托 ProfilingReporter::UpdateProfStat 更新任务队列消费位置 |
| GetMirrorTaskManager | 公有 | - | MirrorTaskManager\* | 获取内部持有的 MirrorTaskManager 指针 |
| ReportKernel | 公有 | uint64_t beginTime, const string& commTag, const string& kernelName, uint32_t threadId, bool cachedReq | HcclResult | 上报 CCU Kernel 信息；调用 profapi 组件 dlMsprofSysCycleTime 获取 endTime、dlMsprofStr2Id 获取 cmdItemId，再调用 ProfilingHandler 上报 NodeApi 和 NodeBasicInfo；EXCEPTION_CATCH 宏捕获异常，失败返回 HCCL_E_PTR |

### HcclCommProfilingLite（AICPU 侧）

| 接口名 | 类型 | 参数 | 返回值 | 功能说明 |
|--------|------|------|--------|----------|
| HcclCommProfilingLite | 公有 | DevId deviceId, MirrorTaskManagerLite\* mirrorTaskManagerLite | - | 构造函数，保存任务管理器指针，创建 ProfilingReporterLite 实例（isIndop=true，关联 ProfilingHandlerLite::GetInstance()） |
| ReportAllTasks | 公有 | - | void | 上报所有通信任务，委托 ProfilingReporterLite::ReportAllTasks，最终通过弱符号调用 profapi 组件 MsprofReportAdditionalInfo 上报 |
| UpdateProfStat | 公有 | - | void | 更新 Profiling 统计，委托 ProfilingReporterLite::UpdateProfStat 更新任务队列消费位置 |
| GetMirrorTaskManagerLite | 公有 | - | MirrorTaskManagerLite\* | 获取内部持有的 MirrorTaskManagerLite 指针 |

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
| CCU 信息上报 | ✅ | ❌ | 仅 Host 侧支持 CCU Task/WaitSignal/Group 信息上报 |

### 规格约束

1. **设备数上限**：Host 侧 ProfilingReporter 的 `allLastPoses_` 静态数组大小为 `REPORTER_MAX_MODULE_DEVICE_NUM = 65`，即最多支持 65 个设备的 Profiling 位置记录
2. **ProfilingHandler 单例模式**：Host 侧和 AICPU 侧的 ProfilingHandler/ProfilingHandlerLite 均为单例，全局唯一，禁止拷贝和赋值
3. **DlProfFunction 动态加载**：Host 侧通过 DlProfFunction 以 `dlopen` 动态加载 `libprofapi.so`，若 SDK 不可用则回退到 Stub 函数（打印 WARNING 日志并跳过）
4. **AICPU 侧弱符号链接**：AICPU 侧通过 `__attribute__((weak))` 声明 profapi 组件函数（MsprofReportAdditionalInfo、AdprofReportAdditionalInfo 等），运行时按优先级选择：MsprofReportBatchAdditionalInfo > AdprofReportAdditionalInfo > MsprofReportAdditionalInfo
5. **空指针保护**：所有上报接口在调用 Reporter 前均检查指针非空，避免空指针解引用
6. **EXCEPTION_CATCH 宏**：ReportKernel 中使用 EXCEPTION_CATCH 宏捕获 ProfilingHandler 上报异常，失败时返回 HCCL_E_PTR
7. **MC2 Stream 分组上报**：ReportMc2CommInfo 每 8 个 streamId 为一组通过 ProfilingDeviceCommResInfo 上报，commStreamIds 数组大小固定为 8

### 已知限制

1. **aicpu_ts_urma_dfx_kernel 已废弃**：AICPU 侧的 aicpu_ts_urma_dfx_kernel.h/.cc 文件已废弃，不再维护，但 CMakeLists.txt 中仍保留编译项
2. **AICPU 侧能力有限**：AICPU 侧不支持 ReportOp、ReportMc2CommInfo、ReportKernel，仅支持基本的任务上报和状态更新
3. **Mc2CommInfo 无校验**：ReportMc2CommInfo 接口不校验 mc2CommInfo 中 streamsId 向量的长度，由底层 CallReportMc2CommInfo 处理
4. **线程安全**：Host 侧 ProfilingHandler 内部通过多个 mutex（cacheTaskInfosMutex_、cachedTaskApiInfoMutex_、cacheHcclOpInfoMutex_、cacheHcclAdditionInfoMutex_）保护缓存数据；AICPU 侧 ProfilingHandlerLite 未使用锁，依赖单线程执行环境
5. **AICPU 侧开关查询模式**：与 Host 侧通过回调被动接收开关状态不同，AICPU 侧 ProfilingHandlerLite 需主动调用 UpdateProfSwitch() 查询 profapi 组件的开关状态
