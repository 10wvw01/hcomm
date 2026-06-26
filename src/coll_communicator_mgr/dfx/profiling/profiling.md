# Profiling 模块代码解析

## 1. 功能描述

Profiling 模块负责 HCCL 集合通信任务的性能数据采集与上报，是 HCCL DFX（诊断与可观测性）体系的核心组件。模块在 Host 侧和 Device 侧分别部署，提供统一的 Profiling 能力。

核心能力：

1. **算子信息注册**：接收外部注册的算子信息（DfxOpInfo），存储到任务管理器供后续上报使用
2. **通信任务上报**：将集合通信任务（AllReduce、Broadcast 等）的执行信息上报给 Profiling 框架
3. **算子信息上报**：上报通信算子的起止时间、算子类型等关键指标
4. **MC2 通信信息上报**：上报 MC2 通信域的 Stream、Rank 等元信息
5. **Kernel 上报**：上报 AICPU/AIV Kernel 的执行时间线信息；Device 侧上报内核启停任务事件
6. **Profiling 状态更新**：根据任务队列消费进度更新 Profiling 统计信息
7. **Profiling 开关管理**：响应 Profiling 框架的订阅/取消订阅命令，控制数据采集的启停

### 对外接口

| 头文件 | 接口 | 侧别 | 功能说明 |
|--------|------|------|----------|
| hccl_diag.h | HcclDfxRegOpInfoByCommId | Host + Device | 注册算子信息到通信域，记录 beginTime 并存入 MirrorTaskManager |
| hccl_diag.h | HcclProfilingReportOp | Host | 上报算子执行事件：先 ReportAllTasks 再 ReportOp |
| hccl_diag.h | HcclReportAicpuKernel | Host | 上报 AICPU Kernel 执行事件，记录 taskId/streamId 并添加任务信息 |
| hccl_diag.h | HcclReportAivKernel | Host | 上报 AIV Kernel 执行事件，记录 taskId/streamId 并添加任务信息 |
| hccl_diag.h | HcommGetProfilingSysCycleTime | Host | 获取 Profiling 系统周期时间 |
| hcomm_diag.h | HcommProfilingReportDeviceOp | Device | 上报 Device 算子执行事件：先 ReportAllTasks 再通过 ProfilingHandlerLite 上报 OP 信息 |
| hcomm_diag.h | HcommProfilingReportKernelStartTask | Device | 上报内核启动任务事件，通过 ProfilingHandlerLite 上报 HEAD 类型的 FlagTaskInfo |
| hcomm_diag.h | HcommProfilingReportKernelEndTask | Device | 上报内核结束任务事件，通过 ProfilingHandlerLite 上报 TAIL 类型的 FlagTaskInfo |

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
        HCCL[hccl]
    end

    subgraph Host侧
        HCD[HcclCommDfx]
        HCP[HcclCommProfiling]
        PR[ProfilingReporter]
        PH[ProfilingHandler]
        MTM[MirrorTaskManager]
    end

    subgraph Device侧
        AIP[AicpuIndopProcess]
        HCDL[HcclCommDfxLite]
        HCPL[HcclCommProfilingLite]
        PRL[ProfilingReporterLite]
        PHL[ProfilingHandlerLite]
        MTML[MirrorTaskManagerLite]
    end

    subgraph 外部组件
        Profapi[profapi组件]
    end

    HCCL -->|hccl_diag.h| HCD
    HCCL -->|hcomm_diag.h| AIP
    HCD --> HCP
    HCP --> PR
    PR --> MTM
    PR --> PH
    PH -->|dlMsprofReportApi等| Profapi
    AIP --> HCDL
    AIP --> PHL
    HCDL --> HCPL
    HCPL --> PRL
    PRL --> MTML
    PRL --> PHL
    PHL -->|MsprofReportAdditionalInfo| Profapi
    HCP -->|dlMsprofSysCycleTime/dlMsprofStr2Id| Profapi
```

## 3. 流程描述

### 3.1 Host Profiling 流程

#### 3.1.1 算子信息注册流程（HcclDfxRegOpInfoByCommId）

```mermaid
sequenceDiagram
    participant HCCL as hccl
    participant HCD as HcclCommDfx
    participant PH as ProfilingHandler
    participant MTM as MirrorTaskManager
    participant Profapi as profapi组件

    HCCL->>HCD: HcclDfxRegOpInfoByCommId(commId, hcclDfxOpInfo)
    Note right of HCD: HcclDfxOpInfo转为DfxOpInfo
    HCD->>Profapi: hrtMsprofSysCycleTime()
    Note right of Profapi: 获取beginTime
    HCD->>HCD: UpdateProfStat()
    Note right of HCD: 更新任务队列消费位置
    HCD->>MTM: SetCurrDfxOpInfo(dfxOpInfoOnce)
    Note right of MTM: 存储当前算子信息，供后续上报使用
    HCD->>PH: SetIsOpbase(isOpBase)
    Note right of PH: 设置算子模式标记
```

#### 3.1.2 算子上报流程（HcclProfilingReportOp）

```mermaid
sequenceDiagram
    participant HCCL as hccl
    participant HCD as HcclCommDfx
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter
    participant PH as ProfilingHandler
    participant Profapi as profapi组件

    HCCL->>HCD: HcclProfilingReportOp(comm, beginTime)
    alt currDfxOpInfo 为空
        Note right of HCD: 跳过上报，返回成功
    else currDfxOpInfo 非空
        HCD->>HCD: IsOpBase(isBaseOpMode)
        HCD->>HCP: ReportAllTasks(cachedReq)
        HCP->>PR: ReportAllTasks(cachedReq)
        Note right of PR: 遍历MirrorTaskManager中的任务队列
        PR->>PH: ReportHcclTaskDetails(taskInfo, cachedReq)
        PH->>Profapi: dlMsprofReportAdditionalInfo
        Note right of Profapi: 上报Task详细信息
        HCD->>HCP: ReportOp(beginTime, cachedReq, opbased)
        HCP->>PR: ReportOp(beginTime, cachedReq, opbased)
        PR->>PH: ReportHostApi(opType, beginTime, endTime, cachedReq, isAiCpu)
        PH->>Profapi: dlMsprofReportApi(MsprofApi)
        Note right of Profapi: level=ACL_LEVEL，上报Host API时间戳
    end
```

#### 3.1.3 AICPU Kernel 上报流程（HcclReportAicpuKernel）

```mermaid
sequenceDiagram
    participant HCCL as hccl
    participant HCD as HcclCommDfx
    participant HCP as HcclCommProfiling
    participant PH as ProfilingHandler
    participant DPF as DlProfFunction
    participant Profapi as profapi组件

    HCCL->>HCD: HcclReportAicpuKernel(comm, beginTime, kernelName)
    alt currDfxOpInfo 为空
        Note right of HCD: 跳过上报，返回成功
    else currDfxOpInfo 非空
        HCD->>HCP: ReportKernel(beginTime, commTag, kernelName, threadId, cachedReq)
        HCP->>DPF: dlMsprofSysCycleTime()
        Note right of DPF: 获取endTime
        HCP->>DPF: dlMsprofStr2Id(kernelName)
        Note right of DPF: 将kernelName哈希为cmdItemId
        HCP->>PH: ReportNodeApi(beginTime, endTime, cmdItemId, threadId, cachedReq)
        PH->>Profapi: dlMsprofReportApi(MsprofApi)
        Note right of Profapi: level=NODE_LEVEL, type=NODE_LAUNCH_TYPE
        HCP->>PH: ReportNodeBasicInfo(endTime, cmdItemId, threadId, cachedReq)
        PH->>Profapi: dlMsprofReportCompactInfo(MsprofCompactInfo)
        Note right of Profapi: level=NODE_LEVEL, type=NODE_BASIC_INFO_TYPE
        DPF->>Profapi: dlMsprofSysCycleTime()
        Note right of Profapi: 获取endTime用于taskParam
        HCD->>HCD: AddTaskInfoCallback(streamId, taskId, taskParam)
        Note right of HCD: 记录AICPU Kernel任务信息
    end
```

#### 3.1.4 AIV Kernel 上报流程（HcclReportAivKernel）

```mermaid
sequenceDiagram
    participant HCCL as hccl
    participant HCD as HcclCommDfx
    participant DPF as DlProfFunction
    participant Profapi as profapi组件

    HCCL->>HCD: HcclReportAivKernel(comm, beginTime)
    DPF->>Profapi: dlMsprofSysCycleTime()
    Note right of Profapi: 获取endTime
    HCD->>HCD: AddTaskInfoCallback(streamId, taskId, taskParam)
    Note right of HCD: taskType=TASK_AIV, isMaster=true
```

#### 3.1.5 MC2 通信信息上报流程

```mermaid
sequenceDiagram
    participant HCD as HcclCommDfx
    participant HCP as HcclCommProfiling
    participant PR as ProfilingReporter
    participant PH as ProfilingHandler
    participant Profapi as profapi组件

    HCD->>HCP: ReportMc2CommInfo(mc2CommInfo)
    HCP->>PR: CallReportMc2CommInfo(FreeStreamId, streamsId, ...)
    PR->>PH: ReportHcclMC2CommInfo(...)
    Note right of PH: 组装ProfilingDeviceCommResInfo，每8个streamId一组
    PH->>Profapi: dlMsprofReportAdditionalInfo(MsprofAdditionalInfo)
    Note right of Profapi: level=NODE_LEVEL, type=MC2_COMMINFO
```

#### 3.1.6 Host 侧开关控制流程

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

### 3.2 Device Profiling 流程

#### 3.2.1 算子信息注册流程（HcclDfxRegOpInfoByCommId）

```mermaid
sequenceDiagram
    participant HCCL as hccl
    participant AIP as AicpuIndopProcess
    participant HCDL as HcclCommDfxLite
    participant MTML as MirrorTaskManagerLite

    HCCL->>AIP: HcclDfxRegOpInfoByCommId(commId, hcclDfxOpInfo)
    AIP->>AIP: HcommThreadGetNotifyId()
    Note right of AIP: 获取cpuWaitAicpuNotifyId
    AIP->>AIP: AicpuDfxOpInfoInit(aicpuDfxInfo, commId)
    Note right of AIP: HcclDfxOpInfo转为DfxOpInfo
    AIP->>HCDL: UpdateProfStat()
    AIP->>MTML: SetCurrDfxOpInfo(dfxOpInfoOnce)
    Note right of MTML: 存储当前算子信息，供后续上报使用
```

#### 3.2.2 Device 算子上报流程（HcommProfilingReportDeviceOp）

```mermaid
sequenceDiagram
    participant HCCL as hccl
    participant AIP as AicpuIndopProcess
    participant HCDL as HcclCommDfxLite
    participant HCPL as HcclCommProfilingLite
    participant PRL as ProfilingReporterLite
    participant PHL as ProfilingHandlerLite
    participant Profapi as profapi组件

    HCCL->>AIP: HcommProfilingReportDeviceOp(groupname)
    alt currDfxOpInfo 为空
        Note right of AIP: 跳过上报，返回成功
    else currDfxOpInfo 非空
        AIP->>HCDL: ReportAllTasks()
        HCDL->>HCPL: ReportAllTasks()
        HCPL->>PRL: ReportAllTasks()
        Note right of PRL: 遍历MirrorTaskManagerLite中的任务队列
        PRL->>PHL: ReportHcclTaskDetails(taskInfo)
        PHL->>Profapi: MsprofReportAdditionalInfo
        Note right of Profapi: 上报Task详细信息
        AIP->>PHL: ReportHcclOpInfo(*currDfxOpInfo)
        PHL->>Profapi: MsprofReportAdditionalInfo
        Note right of Profapi: 上报HCCL OP信息
    end
```

#### 3.2.3 内核启动任务上报流程（HcommProfilingReportKernelStartTask）

```mermaid
sequenceDiagram
    participant HCCL as hccl
    participant AIP as AicpuIndopProcess
    participant PHL as ProfilingHandlerLite
    participant Profapi as profapi组件

    HCCL->>AIP: HcommProfilingReportKernelStartTask(thread, groupname)
    AIP->>AIP: UpdateTask(groupname)
    Note right of AIP: 更新Profiling状态
    AIP->>PHL: ReportMainStreamTask(flagTaskInfo)
    Note right of PHL: type=HEAD，记录主流首任务
    PHL->>Profapi: MsprofReportAdditionalInfo
    Note right of Profapi: 上报FlagTaskInfo
```

#### 3.2.4 内核结束任务上报流程（HcommProfilingReportKernelEndTask）

```mermaid
sequenceDiagram
    participant HCCL as hccl
    participant AIP as AicpuIndopProcess
    participant PHL as ProfilingHandlerLite
    participant Profapi as profapi组件

    HCCL->>AIP: HcommProfilingReportKernelEndTask(thread, groupname)
    AIP->>PHL: ReportMainStreamTask(flagTaskInfo)
    Note right of PHL: type=TAIL，记录主流尾任务
    PHL->>Profapi: MsprofReportAdditionalInfo
    Note right of Profapi: 上报FlagTaskInfo
```

#### 3.2.5 Device 侧开关控制流程

```mermaid
sequenceDiagram
    participant PHL as ProfilingHandlerLite
    participant Profapi as profapi组件

    PHL->>PHL: UpdateProfSwitch()
    Note right of PHL: 主动查询profapi组件开关状态
    PHL->>Profapi: AdprofCheckFeatureIsOn(feature)
    Note right of Profapi: 检查L0/L1开关是否开启
    PHL->>PHL: SetProL0On/SetProL1On
    Note right of PHL: 更新enableHcclL0_/enableHcclL1_
```

### 上报级别与类型常量汇总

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

### 开关控制与上报内容对应关系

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
        +ReportMainStreamTask(FlagTaskInfo& flagTaskInfo) void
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

### HcclCommProfilingLite（Device 侧）

| 接口名 | 类型 | 参数 | 返回值 | 功能说明 |
|--------|------|------|--------|----------|
| HcclCommProfilingLite | 公有 | DevId deviceId, MirrorTaskManagerLite\* mirrorTaskManagerLite | - | 构造函数，保存任务管理器指针，创建 ProfilingReporterLite 实例（isIndop=true，关联 ProfilingHandlerLite::GetInstance()） |
| ReportAllTasks | 公有 | - | void | 上报所有通信任务，委托 ProfilingReporterLite::ReportAllTasks，最终通过弱符号调用 profapi 组件 MsprofReportAdditionalInfo 上报 |
| UpdateProfStat | 公有 | - | void | 更新 Profiling 统计，委托 ProfilingReporterLite::UpdateProfStat 更新任务队列消费位置 |
| GetMirrorTaskManagerLite | 公有 | - | MirrorTaskManagerLite\* | 获取内部持有的 MirrorTaskManagerLite 指针 |

## 6. 使用限制

### 支持的场景

| 场景 | Host 侧 | Device 侧 | 说明 |
|------|---------|----------|------|
| 算子信息注册 | ✅ | ✅ | 通过 HcclDfxRegOpInfoByCommId 注册 |
| 算子上报 | ✅ | ✅ | Host 通过 HcclProfilingReportOp；Device 通过 HcommProfilingReportDeviceOp |
| Kernel 上报 | ✅ | ✅ | Host 支持 AICPU/AIV Kernel 上报；Device 支持内核启停任务上报 |
| MC2 通信信息上报 | ✅ | ❌ | 仅 Host 侧支持 ReportMc2CommInfo |
| Profiling 状态更新 | ✅ | ✅ | 两端均支持 |
| 多设备任务管理 | ✅ | ❌ | Host 侧 MirrorTaskManager 支持多设备队列映射 |
| CCU 信息上报 | ✅ | ❌ | 仅 Host 侧支持 CCU Task/WaitSignal/Group 信息上报 |
| 系统周期时间获取 | ✅ | ❌ | 仅 Host 侧支持 HcommGetProfilingSysCycleTime |

### 规格约束

1. **设备数上限**：Host 侧 ProfilingReporter 的 `allLastPoses_` 静态数组大小为 `REPORTER_MAX_MODULE_DEVICE_NUM = 65`，即最多支持 65 个设备的 Profiling 位置记录
2. **ProfilingHandler 单例模式**：Host 侧和 Device 侧的 ProfilingHandler/ProfilingHandlerLite 均为单例，全局唯一，禁止拷贝和赋值
3. **DlProfFunction 动态加载**：Host 侧通过 DlProfFunction 以 `dlopen` 动态加载 `libprofapi.so`，若 SDK 不可用则回退到 Stub 函数（打印 WARNING 日志并跳过）
4. **Device 侧弱符号链接**：Device 侧通过 `__attribute__((weak))` 声明 profapi 组件函数（MsprofReportAdditionalInfo、AdprofReportAdditionalInfo 等），运行时按优先级选择：MsprofReportBatchAdditionalInfo > AdprofReportAdditionalInfo > MsprofReportAdditionalInfo
5. **空指针保护**：所有上报接口在调用 Reporter 前均检查指针非空，避免空指针解引用
6. **EXCEPTION_CATCH 宏**：ReportKernel 中使用 EXCEPTION_CATCH 宏捕获 ProfilingHandler 上报异常，失败时返回 HCCL_E_PTR
7. **MC2 Stream 分组上报**：ReportMc2CommInfo 每 8 个 streamId 为一组通过 ProfilingDeviceCommResInfo 上报，commStreamIds 数组大小固定为 8
8. **Device 侧设备类型限制**：HcommProfilingReportDeviceOp、HcommProfilingReportKernelStartTask、HcommProfilingReportKernelEndTask 仅在 DEV_TYPE_950 设备上执行，其他设备类型直接返回成功

### 已知限制

1. **aicpu_ts_urma_dfx_kernel 已废弃**：AICPU 侧的 aicpu_ts_urma_dfx_kernel.h/.cc 文件已废弃，不再维护，但 CMakeLists.txt 中仍保留编译项
2. **Mc2CommInfo 无校验**：ReportMc2CommInfo 接口不校验 mc2CommInfo 中 streamsId 向量的长度，由底层 CallReportMc2CommInfo 处理
3. **线程安全**：Host 侧 ProfilingHandler 内部通过多个 mutex（cacheTaskInfosMutex_、cachedTaskApiInfoMutex_、cacheHcclOpInfoMutex_、cacheHcclAdditionInfoMutex_）保护缓存数据；Device 侧 ProfilingHandlerLite 未使用锁，依赖单线程执行环境
4. **Device 侧开关查询模式**：与 Host 侧通过回调被动接收开关状态不同，Device 侧 ProfilingHandlerLite 需主动调用 UpdateProfSwitch() 查询 profapi 组件的开关状态
5. **HcclProfilingReportOp 非V2通信域处理**：910B 设备上非 CommunicatorV2 通信域直接返回成功跳过上报，其他设备类型非 V2 返回 HCCL_E_NOT_SUPPORT
