# taskException 模块代码解析

## 1. 功能描述

taskException 模块是 HCCL 集合通信库中的 **DFX（Design for eXcellence）异常诊断子系统**，负责在集合通信任务执行失败时进行异常捕获、错误信息解析、诊断日志打印和错误上报。该模块横跨 Host 侧和 AICPU 侧两个运行环境：

- **Host 侧**：接收 Runtime 下发的异常回调，根据任务类型分发到不同的异常处理流程（通用任务异常 / CCU 任务异常），完成 AICPU 错误信息读取、UB DFX 寄存器信息打印、集群监控错误上报等。
- **AICPU 侧**：以守护线程方式定期检测各通信域流上的 CQE（Completion Queue Entry）异常，完成异常 CQE 解析、错误信息组织、通过 HDC 通道上报到 Host 侧、通过 Mailbox 通知 TSFW。

核心能力包括：
1. 向 Runtime 注册/注销异常回调函数
2. 基于 GlobalMirrorTasks 查找异常 TaskInfo
3. 通过 HDC 通道从 AICPU 侧读取 ErrorMessageReport
4. 解析 CCU（Cube Compute Unit）任务异常，基于 CcuRep 指令表示体系还原出错指令上下文
5. 打印 UB DFX 寄存器信息辅助硬件诊断
6. 向集群监控上报 CQE 错误信息
7. 打印异常任务前序上下文（最多 50 条 task 信息）

---

## 2. 目录描述

```
taskException/
├── host/                                    # Host 侧异常处理
│   ├── hcclCommTaskException.h              # TaskExceptionHost / TaskExceptionHostManager 类声明
│   ├── hcclCommTaskException.cc             # Host 侧通用异常处理实现 + 回调注册管理
│   ├── ccuTaskException.h                   # CcuTaskException 类声明
│   ├── ccuTaskException.cc                  # CCU 任务异常处理实现（指令解析、寄存器读取、错误信息生成）
│   └── ccu_error_info_v1.h                  # CCU 错误信息数据结构定义（CcuErrorInfo、CcuLoopContext、CcuMissionContext 等）
└── aicpu/                                   # AICPU 侧异常处理
    ├── hcclCommTaskExceptionLite.h          # HcclCommTaskExceptionLite 类声明
    └── hcclCommTaskExceptionLite.cc         # AICPU 侧异常检测、CQE 解析、错误上报实现
```

### 文件间关系

| 文件 | 功能 | 依赖关系 |
|------|------|----------|
| `hcclCommTaskException.h/.cc` | Host 侧主入口，注册 Runtime 异常回调，分发到通用/CCU 异常处理 | 依赖 `ccuTaskException.h` 处理 CCU 类型异常；依赖 `global_mirror_tasks.h` 查找 TaskInfo；通过回调从 AICPU 侧获取 ErrorMessageReport |
| `ccuTaskException.h/.cc` | CCU 任务异常专用处理，解析 CcuRep 指令表示、读取硬件寄存器 | 依赖 `ccu_error_info_v1.h` 的数据结构；依赖 `ccu_kernel_mgr.h` 获取 CcuRepContext；依赖 `ccu_urma_channel.h` 获取通道信息 |
| `ccu_error_info_v1.h` | CCU 错误信息数据结构定义 | 被 `ccuTaskException.h/.cc` 引用；依赖 `ccu_rep_type_v1.h` 定义 CcuRepType 枚举 |
| `hcclCommTaskExceptionLite.h/.cc` | AICPU 侧守护线程，检测 CQE 异常并上报 Host | 依赖 `coll_comm_aicpu.h` 获取 AICPU 通信域；依赖 `error_message_v2.h` 组织 ErrorMessageReport 并通过 HDC 上报 Host |

### TaskException文件交互

```mermaid
graph TB
    subgraph 注册入口
        HCCL[HCCL]
    end

    subgraph 异常触发源
        Runtime[Runtime]
    end

    subgraph Host侧
        hcomm_c_adpt_H[hcomm_c_adpt]
        CollComm[CollComm]
        TEHManager[TaskExceptionHostManager]
        HcclCommDfx[HcclCommDfx]
        MirrorTaskManager[MirrorTaskManager]
        TaskExceptionHost[TaskExceptionHost]
        CcuTaskException[CcuTaskException]
        CcuKernelMgr[CcuKernelMgr]
    end

    subgraph AICPU侧
        hcomm_c_adpt_D[hcomm_c_adpt]
        AicpuIndopProcess[AicpuIndopProcess]
        CollCommAicpu[CollCommAicpu]
        HcclCommDfxLite[HcclCommDfxLite]
        MirrorTaskManagerLite[MirrorTaskManagerLite]
        BGThread[AICPU背景线程]
        Lite[HcclCommTaskExceptionLite]
        StreamLite[StreamLite]
    end

    subgraph 外部组件
        hccp[hccp组件]
        rts[rts组件]
        error_manager[error_manager组件]
        hal[hal组件]
    end

    HCCL -->|HcclDfxRegOpInfoByCommId| hcomm_c_adpt_H
    HCCL -->|HcclDfxRegOpInfoByCommId| hcomm_c_adpt_D
    hcomm_c_adpt_H -->|RegisterAicpuTaskExceptionCallback| CollComm
    CollComm -->|RegisterGetAicpuTaskExceptionCallBack| TEHManager
    hcomm_c_adpt_H -->|GetMirrorTaskManager| HcclCommDfx
    HcclCommDfx -->|SetCurrDfxOpInfo/AddTaskInfo| MirrorTaskManager
    hcomm_c_adpt_D -->|AicpuDfxOpInfoInit| AicpuIndopProcess
    AicpuIndopProcess -->|GetHcclCommDfxLite| CollCommAicpu
    CollCommAicpu -->|GetMirrorTaskManagerLite| HcclCommDfxLite
    HcclCommDfxLite -->|SetCurrDfxOpInfo/AddTaskInfo| MirrorTaskManagerLite
    Runtime -->|Process| TaskExceptionHost
    BGThread -->|Call| Lite
    TaskExceptionHost -->|ProcessCcuException| CcuTaskException
    CcuTaskException --> CcuKernelMgr
    Lite -->|GetThreadCqe| StreamLite
    Lite -->|HDC通道| TaskExceptionHost
    Lite -->|Mailbox| Runtime
    TaskExceptionHost -->|adapter_error_manager_pub| error_manager
    CcuTaskException -->|HccpRaCustomChannel| hccp
    TaskExceptionHost -->|orion_adapter_hccp| hccp
    TaskExceptionHost -->|orion_adapter_rts| rts
    Lite -->|dlHalEschedSubmitEvent| hal
```

---

## 3. 流程描述

### 3.1 注册流程

#### 3.1.1 Aicpu模式Host侧注册流程

```mermaid
sequenceDiagram
    participant HCCL
    participant hcomm_c_adpt
    participant CollComm
    participant TaskExceptionHostManager
    participant HcclCommDfx
    participant MirrorTaskManager

    Note over HCCL,MirrorTaskManager: 算子注册阶段

    HCCL->>hcomm_c_adpt: HcclDfxRegOpInfoByCommId
    Note right of hcomm_c_adpt: 注册算子DFX信息

    hcomm_c_adpt->>hcomm_c_adpt: ConvertToDfxOpInfo
    Note right of hcomm_c_adpt: 转换为内部DfxOpInfo<br/>设置isIndop_=true

    hcomm_c_adpt->>CollComm: RegisterAicpuTaskExceptionCallback
    Note right of CollComm: 注册AICPU异常回调

    CollComm->>TaskExceptionHostManager: RegisterGetAicpuTaskExceptionCallBack
    Note right of TaskExceptionHostManager: 写入全局回调映射表<br/>g_communicatorCallbackMapV2

    hcomm_c_adpt->>HcclCommDfx: GetMirrorTaskManager
    HcclCommDfx-->>hcomm_c_adpt: mirrorTaskManager
    hcomm_c_adpt->>MirrorTaskManager: SetCurrDfxOpInfo
    Note right of MirrorTaskManager: 设置当前算子信息

    Note over HCCL,MirrorTaskManager: 任务下发阶段

    HcclCommDfx->>HcclCommDfx: AddTaskInfoCallback
    Note right of HcclCommDfx: Thread/Channel回调触发<br/>创建TaskInfo关联DfxOpInfo
    HcclCommDfx->>MirrorTaskManager: AddTaskInfo
    Note right of MirrorTaskManager: 注册到GlobalMirrorTasks
```

#### 3.1.2 Aicpu模式Device侧注册流程

```mermaid
sequenceDiagram
    participant HCCL
    participant hcomm_c_adpt
    participant AicpuIndopProcess
    participant CollCommAicpu
    participant HcclCommDfxLite
    participant MirrorTaskManagerLite

    Note over HCCL,MirrorTaskManagerLite: 算子注册阶段

    HCCL->>hcomm_c_adpt: HcclDfxRegOpInfoByCommId
    Note right of hcomm_c_adpt: aicpu_ts_primitives_c_adpt<br/>获取cpuWaitAicpuNotifyId

    hcomm_c_adpt->>AicpuIndopProcess: AicpuDfxOpInfoInit
    Note right of AicpuIndopProcess: 初始化AICPU侧算子信息

    AicpuIndopProcess->>AicpuIndopProcess: ConvertToDfxOpInfo
    Note right of AicpuIndopProcess: 设置isIndop_=true<br/>opIndex_自增

    AicpuIndopProcess->>CollCommAicpu: GetHcclCommDfxLite
    CollCommAicpu-->>AicpuIndopProcess: hcclCommDfxLite
    AicpuIndopProcess->>HcclCommDfxLite: GetMirrorTaskManagerLite
    HcclCommDfxLite-->>AicpuIndopProcess: mirrorTaskManagerLite
    AicpuIndopProcess->>MirrorTaskManagerLite: SetCurrDfxOpInfo
    Note right of MirrorTaskManagerLite: 设置当前算子信息

    Note over HCCL,MirrorTaskManagerLite: 任务下发阶段

    HcclCommDfxLite->>HcclCommDfxLite: AddTaskInfoCallback
    Note right of HcclCommDfxLite: Thread回调触发<br/>创建TaskInfo关联DfxOpInfo
    HcclCommDfxLite->>MirrorTaskManagerLite: AddTaskInfo
    Note right of MirrorTaskManagerLite: 注册到MirrorTaskManagerLite
```

#### 3.1.3 CCU模式注册流程

```mermaid
sequenceDiagram
    participant HCCL
    participant hcomm_c_adpt
    participant HcclCommDfx
    participant MirrorTaskManager

    Note over HCCL,MirrorTaskManager: CCU与Aicpu共享HcclDfxRegOpInfoByCommId入口

    HCCL->>hcomm_c_adpt: HcclDfxRegOpInfoByCommId
    Note right of hcomm_c_adpt: 非AICPU_TS引擎时<br/>跳过RegAicpuTaskException

    hcomm_c_adpt->>hcomm_c_adpt: ConvertToDfxOpInfo
    Note right of hcomm_c_adpt: 设置isIndop_=true

    hcomm_c_adpt->>HcclCommDfx: GetMirrorTaskManager
    HcclCommDfx-->>hcomm_c_adpt: mirrorTaskManager
    hcomm_c_adpt->>MirrorTaskManager: SetCurrDfxOpInfo

    Note over HCCL,MirrorTaskManager: CCU任务下发阶段

    HcclCommDfx->>HcclCommDfx: AddTaskInfoCallback
    Note right of HcclCommDfx: Thread/Channel回调触发<br/>taskType==TASK_CCU时<br/>遍历ccuDetailInfo填充remoteRankId
    HcclCommDfx->>HcclCommDfx: 创建TaskInfo关联DfxOpInfo
    HcclCommDfx->>MirrorTaskManager: AddTaskInfo
    Note right of MirrorTaskManager: 注册到GlobalMirrorTasks
```

### 3.2 异常处理流程

#### 3.2.1 Aicpu模式Host侧异常处理流程

```mermaid
sequenceDiagram
    participant Runtime
    participant TaskExceptionHost
    participant MirrorTaskManager
    participant TaskExceptionHostManager
    participant CcuTaskException
    participant Legacy
    participant hccp组件
    participant error_manager组件

    Runtime->>TaskExceptionHost: Process
    Note right of TaskExceptionHost: Runtime异常回调

    alt IsMC2Exception
        TaskExceptionHost->>Legacy: TaskExceptionHandler::Process
        Note right of Legacy: 回退旧流程
    else 非MC2异常
        TaskExceptionHost->>MirrorTaskManager: FindTaskInfo
        MirrorTaskManager-->>TaskExceptionHost: curTask

        alt 非Indop任务
            TaskExceptionHost->>Legacy: TaskExceptionHandler::Process
            Note right of Legacy: 回退旧流程
        else Indop任务
            alt taskType==TASK_CCU
                TaskExceptionHost->>CcuTaskException: ProcessCcuException
                Note right of CcuTaskException: 转CCU异常处理流程
            else 非CCU任务
                TaskExceptionHost->>TaskExceptionHost: PrintAicpuErrorMessage
                Note right of TaskExceptionHost: 尝试从AICPU读取错误信息

                TaskExceptionHost->>TaskExceptionHostManager: 回调g_communicatorCallbackMapV2
                Note right of TaskExceptionHostManager: 按deviceId+streamId查找回调
                TaskExceptionHostManager-->>TaskExceptionHost: ErrorMessageReport

                alt AICPU已上报错误
                    TaskExceptionHost->>TaskExceptionHost: 打印错误日志
                    Note right of TaskExceptionHost: BaseInfo/ParaInfo<br/>GroupInfo/OpDataInfo
                    TaskExceptionHost->>hccp组件: PrintUbDfxInfo→PrintUbRegisters→RaGetAuxInfo
                    Note right of hccp组件: RaCtxGetAuxInfo读取UB寄存器
                    TaskExceptionHost->>error_manager组件: ReportErrorMsg→RPT_INPUT_ERR
                    Note right of error_manager组件: 上报错误码EI0002/EI0018
                    TaskExceptionHost->>TaskExceptionHost: GetAicpuCqeErrInfo
                    Note right of TaskExceptionHost: 上报集群监控<br/>置位防重复上报
                else AICPU无错误上报
                    TaskExceptionHost->>TaskExceptionHost: ProcessException
                    Note right of TaskExceptionHost: Host侧自行打印错误信息
                end
            end
        end
    end
```

#### 3.2.2 Aicpu模式Device侧异常处理流程

```mermaid
sequenceDiagram
    participant AICPU背景线程
    participant HcclCommTaskExceptionLite
    participant CollCommAicpu
    participant StreamLite
    participant TaskExceptionHost
    participant hal组件

    AICPU背景线程->>HcclCommTaskExceptionLite: Call

    alt stopCall_为true
        Note right of HcclCommTaskExceptionLite: 跳过,防止刷屏
    else stopCall_为false
        HcclCommTaskExceptionLite->>HcclCommTaskExceptionLite: HandleExceptionCqe
        Note right of HcclCommTaskExceptionLite: 检测所有通信域CQE异常

        loop 遍历所有通信域
            HcclCommTaskExceptionLite->>CollCommAicpu: GetAllThread
            loop 遍历所有线程
                HcclCommTaskExceptionLite->>StreamLite: GetThreadCqe
                Note right of StreamLite: CqReportRecv获取CQE
                StreamLite-->>HcclCommTaskExceptionLite: cqeException, cqeStatus

                alt 存在异常CQE
                    HcclCommTaskExceptionLite->>HcclCommTaskExceptionLite: PrintTaskExceptionBySqeId
                    Note right of HcclCommTaskExceptionLite: 打印Task/EID/Group/OpData
                    HcclCommTaskExceptionLite->>HcclCommTaskExceptionLite: ReportErrMsg
                    HcclCommTaskExceptionLite->>TaskExceptionHost: SendErrorMessageReportToHost
                    Note right of TaskExceptionHost: HDC通道上报
                    HcclCommTaskExceptionLite->>hal组件: SendTaskExceptionByMBox→dlHalEschedSubmitEvent
                    Note right of hal组件: Mailbox上报<br/>错误码转换见下方表格

                    alt NotifyWait超时
                        HcclCommTaskExceptionLite->>CollCommAicpu: PrintCommTaskException
                        Note right of CollCommAicpu: 打印当前通信域所有流
                        loop 遍历其他通信域
                            HcclCommTaskExceptionLite->>HcclCommTaskExceptionLite: PrintAllCommTaskException
                        end
                    end
                end
            end
        end

        alt HandleExceptionCqe失败
            Note right of HcclCommTaskExceptionLite: stopCall_=true<br/>停止后续调用
        end
    end
```

**SendTaskExceptionByMBox 错误码转换表**（源码：`hcclCommTaskExceptionLite.cc:462-471`）

| CQE sqeType | CQE errorCode | TS 错误码 | 说明 |
|-------------|--------------|-----------|------|
| UB (sqeType=9) | 0x02 | TS_ERROR_HCCL_OP_UB_DDRC_FAILED | UB本端返回ERROR |
| UB (sqeType=9) | 0x03 | TS_ERROR_HCCL_OP_UB_POISON_FAILED | UB远端返回ERROR |
| UB (sqeType=9) | 0x05 | TS_ERROR_HCCL_OP_UB_LINK_FAILED | UB网络异常，taack超时 |
| UB (sqeType=9) | 其他 | TS_ERROR_HCCL_OTHER_ERROR | UB其他错误 |
| SDMA (sqeType=11) | 0x09 | TS_ERROR_HCCL_OP_SDMA_COMPERR | SDMA写拷贝超时代答或地址译码错误 |
| SDMA (sqeType=11) | 0x0a | TS_ERROR_HCCL_OP_SDMA_COMPDATAERR | SDMA读拷贝超时代答或读HBM返回ERROR |
| SDMA (sqeType=11) | 0x08 | TS_ERROR_HCCL_OP_SDMA_DATAERR | SDMA读HBM返回ERROR |
| SDMA (sqeType=11) | 其他 | TS_ERROR_HCCL_OTHER_ERROR | SDMA其他错误 |
| 其他sqeType | - | TS_ERROR_HCCL_OTHER_ERROR | 非UB/SDMA错误 |

#### 3.2.3 CCU模式异常处理流程

```mermaid
sequenceDiagram
    participant Runtime
    participant TaskExceptionHost
    participant MirrorTaskManager
    participant CcuTaskException
    participant CcuKernelMgr
    participant CcuComponent
    participant hccp组件

    Runtime->>TaskExceptionHost: Process
    TaskExceptionHost->>MirrorTaskManager: FindTaskInfo
    MirrorTaskManager-->>TaskExceptionHost: curTask
    Note right of TaskExceptionHost: taskType==TASK_CCU时分派

    TaskExceptionHost->>CcuTaskException: ProcessCcuException
    Note right of CcuTaskException: 打印baseInfo/groupRank/opData

    CcuTaskException->>CcuKernelMgr: InitChannelMap
    Note right of CcuKernelMgr: GetInstance→GetKernel→GetChannels<br/>建立channelId→handle映射

    loop 遍历ccuExDetailInfo.missionInfo
        CcuTaskException->>CcuTaskException: PrintCcuErrorInfo
        CcuTaskException->>CcuTaskException: PrintPanicLogInfo
        Note right of CcuTaskException: 打印CCUM DFX寄存器
    end

    CcuTaskException->>CcuComponent: CleanTaskKillState
    CcuTaskException->>CcuComponent: CleanDieCkes

    Note over CcuTaskException,hccp组件: PrintCcuErrorInfo内部流程

    CcuTaskException->>CcuTaskException: GetCcuErrorMsg
    Note right of CcuTaskException: 生成CcuErrorInfo列表

    CcuTaskException->>hccp组件: HccpRaCustomChannel
    Note right of hccp组件: GetCcuMissionContext<br/>读取MissionContext寄存器
    hccp组件-->>CcuTaskException: missionContext

    CcuTaskException->>CcuKernelMgr: GetKernel
    CcuKernelMgr-->>CcuTaskException: kernel

    CcuTaskException->>CcuKernelMgr: GetRepByInstrId
    Note right of CcuKernelMgr: kernel强转为CcuRepContext<br/>查找异常指令对应的Rep
    CcuKernelMgr-->>CcuTaskException: rep

    CcuTaskException->>CcuTaskException: GenStatusInfo
    Note right of CcuTaskException: 生成Mission状态信息<br/>上报EI0002

    alt LOOPGROUP
        CcuTaskException->>CcuTaskException: GenErrorInfoLoopGroup
        Note right of CcuTaskException: 解析LoopGroup→遍历Loop→GenErrorInfoLoop
    else LOC_WAIT_EVENT/LOC_WAIT_NOTIFY
        CcuTaskException->>CcuTaskException: GenErrorInfoByRepType
        Note right of CcuTaskException: 检查CKE期望值vs实际值
    else 其他Rep
        CcuTaskException->>CcuTaskException: GenErrorInfoByRepType
        Note right of CcuTaskException: HANDLER_MAP分派到<br/>Read/Write等处理
    end

    CcuTaskException->>CcuTaskException: PrintCcuErrorLog
    Note right of CcuTaskException: 按CcuErrorType打印错误信息

    alt UB错误(missionStatus 0x01~0x05)
        CcuTaskException->>hccp组件: PrintCcuUbRegisters→RaBatchQueryJettyStatus
        Note right of hccp组件: 查询Jetty状态
        CcuTaskException->>hccp组件: PrintUbRegisters→RaGetAuxInfo
        Note right of hccp组件: RaCtxGetAuxInfo读取UB寄存器
        alt repType为READ/WRITE/BUF_READ/BUF_WRITE
            CcuTaskException->>CcuTaskException: GetCcuCqeErrorInfo
            Note right of CcuTaskException: ClusterMoniterGetCcuCqeErrInfo<br/>上报集群监控
        end
    end
```

---

## 4. 接口描述（类图）

```mermaid
classDiagram
    class TaskExceptionHost {
        -bool isRegistered_
        +Register() HcclResult
        +UnRegister() HcclResult
        +Process(rtExceptionInfo_t*) void$
        +PrintAicpuErrorMessage(rtExceptionInfo_t*, TaskInfo, bool) void$
        +ReportErrorMsg(TaskInfo, string, ErrorMessageReport, rtExceptionInfo_t) void$
        -GetGroupRankInfo(TaskInfo) string$
        -ProcessException(rtExceptionInfo_t, TaskInfo) void$
        -PrintTaskContextInfo(uint32_t, uint32_t, uint32_t) void$
        -PrintUbDfxInfo(rtExceptionInfo_t, ErrorMessageReport) void$
        -PrintGroupErrorMessage(...) void$
        -PrintOpDataErrorMessage(...) void$
        -PrintUbRegisters(s32, RdmaHandle) HcclResult$
        -GetAicpuCqeErrInfo(...) void$
        -ClusterMoniterGetAicpuCqeErrInfo(...) void$
    }

    class TaskExceptionHostManager {
        +GetHandler(size_t devId) TaskExceptionHost*$
        +RegisterGetAicpuTaskExceptionCallBack(s32, u32, callback) void$
        +UnregisterGetAicpuTaskExceptionCallBack(s32, u32) void$
    }

    class CcuTaskException {
        +ProcessCcuException(rtExceptionInfo_t, TaskInfo) void$
        -InitChannelMap(s32, u64) HcclResult$
        -GetCcuErrorMsg(deviceId, missionStatus, ccuTaskParam, errorInfo) HcclResult$
        -GenErrorInfoByRepType(baseInfo, repBase, errorInfo) void$
        -GenErrorInfoLoop(baseInfo, ctx, errorInfo) HcclResult$
        -GenErrorInfoLoopGroup(baseInfo, repBase, ctx, errorInfo) HcclResult$
        -GenStatusInfo(baseInfo, errorInfo) void$
        -PrintCcuErrorInfo(...) void$
        -PrintCcuErrorLog(...) void$
        -PrintCcuUbRegisters(...) HcclResult$
        -GetCcuJettys(...) HcclResult$
        -PrintUbRegisters(s32, RdmaHandle) HcclResult$
        -GetCcuErrorMsgByType(...) string$
    }

    class HcclCommTaskExceptionLite {
        -bool stopCall_
        -u32 devId_
        -MirrorTaskManager* mirrorTaskManager_
        -unordered_map threadsPrinted_
        +GetInstance() HcclCommTaskExceptionLite&$
        +Init(u32 devId) void
        +Call() void
        +PrintAllCommTaskException() HcclResult
        +PrintCommTaskException(CollCommAicpu) HcclResult
        -HandleExceptionCqe() HcclResult
        -GetThreadCqe(thread, cqeException, cqeStatus) HcclResult
        -ProcessCqe(aicpuComm, exceptionInfo, cqeStatus, aicpuCommInfo) HcclResult
        -ReportErrMsg(aicpuComm, exceptionInfo) HcclResult
        -GenerateErrorMessageReport(...) HcclResult
        -SendTaskExceptionByMBox(notifyId, tsId, exceptionInfo) HcclResult
    }

    class CcuErrorInfo {
        +CcuErrorType type
        +CcuRepType repType
        +uint8_t dieId
        +uint8_t missionId
        +uint16_t instrId
        +union msg
        +SetBaseInfo(...) void
    }

    class ErrorInfoBase {
        +int32_t deviceId
        +uint8_t dieId
        +uint8_t missionId
        +uint16_t currentInsId
        +uint16_t status
    }

    class CcuLoopContext {
        +GetCurrentIns() uint16_t
        +GetCurrentCnt() uint16_t
        +GetAddrStride() uint32_t
    }

    class CcuMissionContext {
        +GetStatus() uint16_t
        +GetCurrentIns() uint16_t
        +GetStartIns() uint16_t
        +GetEndIns() uint16_t
    }

    class CcuComponent {
        +GetInstance(devLogicId) CcuComponent$
        +CleanTaskKillState() HcclResult
        +CleanDieCkes(dieId) HcclResult
    }

    TaskExceptionHostManager o-- TaskExceptionHost : 按设备ID管理
    TaskExceptionHost ..> CcuTaskException : TASK_CCU时分派
    HcclCommTaskExceptionLite ..> TaskExceptionHost : HDC通道上报
    HcclCommTaskExceptionLite ..> hal组件 : dlHalEschedSubmitEvent
    TaskExceptionHost ..> hccp组件 : RaGetAuxInfo/HccpRaCustomChannel
    TaskExceptionHost ..> error_manager组件 : RPT_INPUT_ERR
    CcuTaskException ..> CcuComponent : 清理状态
    CcuTaskException ..> hccp组件 : HccpRaCustomChannel/RaGetAuxInfo
    CcuTaskException ..> CcuErrorInfo : 生成
    CcuTaskException ..> ErrorInfoBase : 使用
    CcuTaskException ..> CcuLoopContext : 读取寄存器
    CcuTaskException ..> CcuMissionContext : 读取寄存器
```

---

## 5. 接口描述

### 5.1 TaskExceptionHost

| 接口 | 类型 | 参数 | 返回值 | 功能说明 |
|------|------|------|--------|----------|
| `Register()` | 公有 | 无 | `HcclResult` | 向 RTS 注册异常回调函数 `Process`，通过 `aclrtSetExceptionInfoCallback` 实现 |
| `UnRegister()` | 公有 | 无 | `HcclResult` | 向 RTS 注销异常回调，设置回调为 nullptr |
| `Process(rtExceptionInfo_t*)` | 公有静态 | Runtime 异常信息 | void | Runtime 异常回调入口，根据异常类型分发到 CCU 或通用异常处理 |
| `PrintAicpuErrorMessage(rtExceptionInfo_t*, TaskInfo&, bool&)` | 公有静态 | 异常信息、任务信息、输出标志 | void | 从 AICPU HDC 通道读取 ErrorMessageReport，打印错误信息，返回是否已存在 AICPU 错误 |
| `ReportErrorMsg(TaskInfo&, string&, ErrorMessageReport&, rtExceptionInfo_t*)` | 公有静态 | 任务信息、组信息、错误消息、异常信息 | void | 根据任务类型上报不同错误码（EI0002/EI0018） |
| `ProcessException(rtExceptionInfo_t*, TaskInfo&)` | 私有静态 | 异常信息、任务信息 | void | Host 侧通用异常处理，打印基础信息/参数信息/组信息/算子数据信息 |
| `PrintTaskContextInfo(uint32_t, uint32_t, uint32_t)` | 私有静态 | deviceId, streamId, taskId | void | 打印异常任务前最多 50 条前序 task 上下文信息 |
| `PrintUbDfxInfo(rtExceptionInfo_t*, ErrorMessageReport&)` | 私有静态 | 异常信息、错误消息 | void | 针对 UB 类型任务打印 UB CQE 状态和 EID 信息，并读取 UB DFX 寄存器 |
| `PrintUbRegisters(s32, RdmaHandle)` | 私有静态 | 设备逻辑ID、RDMA句柄 | `HcclResult` | 通过 RaGetAuxInfo 读取并打印 UB DFX 寄存器信息 |
| `GetGroupRankInfo(TaskInfo&)` | 私有静态 | 任务信息 | string | 从 TaskInfo 中获取 group/rankSize/rankId 信息 |

### 5.2 TaskExceptionHostManager

| 接口 | 类型 | 参数 | 返回值 | 功能说明 |
|------|------|------|--------|----------|
| `GetHandler(size_t)` | 公有静态 | 设备ID | `TaskExceptionHost*` | 获取指定设备的异常处理器，最大支持 65 个设备 |
| `RegisterGetAicpuTaskExceptionCallBack(s32, u32, callback)` | 公有静态 | streamId, deviceLogicId, 回调函数 | void | 注册 AICPU 任务异常回调到全局映射表 `g_communicatorCallbackMapV2` |
| `UnregisterGetAicpuTaskExceptionCallBack(s32, u32)` | 公有静态 | streamId, deviceLogicId | void | 注销指定设备+流的 AICPU 任务异常回调 |

### 5.3 CcuTaskException

| 接口 | 类型 | 参数 | 返回值 | 功能说明 |
|------|------|------|--------|----------|
| `ProcessCcuException(rtExceptionInfo_t*, TaskInfo&)` | 公有静态 | 异常信息、任务信息 | void | CCU 任务异常处理主入口，初始化通道映射、遍历 Mission、打印错误和寄存器、清理 TaskKill 状态 |
| `InitChannelMap(s32, u64)` | 私有静态 | deviceId, ccuKernelHandle | `HcclResult` | 初始化 channelId→channelHandle 全局映射 `g_channelIdToHandle` |
| `GetCcuErrorMsg(int32_t, uint16_t, ParaCcu, vector<CcuErrorInfo>&)` | 私有静态 | deviceId, missionStatus, 任务参数, 错误信息输出 | `HcclResult` | 获取 CCU 错误信息核心方法：读取 MissionContext，查找异常 Rep，分派到不同的 GenErrorInfo 方法 |
| `GenErrorInfoByRepType(ErrorInfoBase&, CcuRepBase*, vector<CcuErrorInfo>&)` | 私有静态 | 基础信息、Rep 指针、输出 | void | 根据 CcuRepType 分派到对应的 GenErrorInfo 方法（使用 HANDLER_MAP 函数表） |
| `GenErrorInfoLoop(ErrorInfoBase&, CcuRepContext&, vector<CcuErrorInfo>&)` | 私有静态 | 基础信息、上下文、输出 | `HcclResult` | 解析 Loop 类型异常：读取 LoopContext 寄存器，递归解析 Loop 内的 Rep |
| `GenErrorInfoLoopGroup(ErrorInfoBase&, CcuRepBase*, CcuRepContext&, vector<CcuErrorInfo>&)` | 私有静态 | 基础信息、Rep 指针、上下文、输出 | `HcclResult` | 解析 LoopGroup 类型异常：展开所有 Loop 并逐个解析 |
| `PrintCcuUbRegisters(vector<CcuErrorInfo>&, s32, TaskInfo&)` | 私有静态 | 错误信息、设备ID、任务信息 | `HcclResult` | 获取 CCU Jetty 状态，对错误 Jetty 打印 UB 寄存器 |
| `GetCcuJettys(CcuErrorInfo&, pair<CcuChannelInfo, vector<CcuJetty*>>&)` | 私有静态 | 错误信息、输出 | `HcclResult` | 从 CcuErrorInfo 中获取 channelId，通过 channel→endpoint→ctxPool 链路获取 Jetty |

### 5.4 HcclCommTaskExceptionLite

| 接口 | 类型 | 参数 | 返回值 | 功能说明 |
|------|------|------|--------|----------|
| `GetInstance()` | 公有静态 | 无 | `HcclCommTaskExceptionLite&` | 获取单例实例 |
| `Init(u32)` | 公有 | devId | void | 初始化设备ID |
| `Call()` | 公有 | 无 | void | 守护线程回调入口，调用 HandleExceptionCqe；失败后设置 stopCall_ 防止刷屏 |
| `HandleExceptionCqe()` | 私有 | 无 | `HcclResult` | 遍历所有通信域的所有线程，检测 CQE 异常并处理 |
| `GetThreadCqe(Thread*, rtLogicCqReport_t&, CqeStatus&)` | 私有 | 线程、CQE 异常输出、状态输出 | `HcclResult` | 通过 CqReportRecv 获取指定线程的 CQE 异常信息 |
| `ProcessCqe(CollCommAicpu*, rtLogicCqReport_t&, CqeStatus&, aicpuCommInfo&)` | 私有 | 通信域、异常信息、状态、全部通信域信息 | `HcclResult` | 处理 CQE 异常：打印 TaskException + 上报 Host + NotifyWait 超时时打印全通信域信息 |
| `ReportErrMsg(CollCommAicpu*, rtLogicCqReport_t&)` | 私有 | 通信域、异常信息 | `HcclResult` | 组织 ErrorMessageReport 通过 HDC 上报 Host，并通过 Mailbox 通知 TSFW |
| `GenerateErrorMessageReport(CollCommAicpu*, TaskInfo&, rtLogicCqReport_t&, ErrorMessageReport&)` | 私有 | 通信域、任务信息、异常信息、输出 | `HcclResult` | 根据任务信息填充 ErrorMessageReport 的公共字段和任务类型特定字段 |
| `SendTaskExceptionByMBox(u32, u32, rtLogicCqReport_t&)` | 私有 | notifyId, tsId, 异常信息 | `HcclResult` | 通过 Mailbox 向 TSFW 上报任务异常事件，包含错误码转换（UB/SDMA 错误码→TS 错误码） |
| `PrintAllCommTaskException()` | 公有 | 无 | `HcclResult` | 打印所有通信域的所有 Task 异常信息 |
| `PrintCommTaskException(CollCommAicpu*)` | 公有 | 通信域 | `HcclResult` | 打印指定通信域所有线程的 Task 异常信息 |

### 5.5 全局回调注册接口

| 接口 | 参数 | 功能说明 |
|------|------|----------|
| `RegisterGetAicpuCqeErrInfoCallBackHcomm(callback)` | AICPU CQE 错误信息回调 | 注册 AICPU CQE 错误信息上报到集群监控的回调 |
| `RegisterAicpuGetErrStatusVecCallBack(callback)` | AICPU 错误状态向量回调 | 注册获取 AICPU 侧异常设备状态列表的回调 |
| `RegisterGetCcuCqeErrInfoCallBackHcomm(callback)` | CCU CQE 错误信息回调 | 注册 CCU CQE 错误信息上报到集群监控的回调 |
| `RegisterCcuGetErrStatusVecCallBack(callback)` | CCU 错误状态向量回调 | 注册获取 CCU 侧异常设备状态列表的回调 |

---

## 6. 使用限制

### 6.1 支持的场景

| 芯片 | 模式 | Host 侧 | AICPU 侧 | 说明 |
|------|------|---------|----------|------|
| Ascend 950PR/Ascend 950DT | AICPU | 支持 | 支持 | Indop 任务走新流程，非 Indop 任务回退 legacy TaskExceptionHandler |
| Ascend 950PR/Ascend 950DT | CCU | 支持 | 不涉及 | TASK_CCU 类型由 CcuTaskException 处理 |
| Ascend 950PR/Ascend 950DT | MC2 | 回退 legacy | 不涉及 | 回退至 legacy 目录下的 TaskExceptionHandler |

### 6.2 规格约束

1. **设备数量限制**：最大支持 65 个设备（`MAX_MODULE_DEVICE_NUM_V2 = 65`），`TaskExceptionHostManager::GetHandler` 在 devId >= 65 时返回 nullptr
2. **CCU 消息长度**：CCU 传输长度不能超过 256MB（`CCU_MSG_256MB_LEN`），超出时打印警告
3. **AICPU 重复上报防护**：通过 `g_commHadCallbackArrayV2` 标志位防止同一设备上通信主流和 kernel 流均出现异常时重复上报
4. **AICPU 侧刷屏防护**：`HcclCommTaskExceptionLite` 在 `HandleExceptionCqe` 失败后设置 `stopCall_=true`，停止后续调用
5. **CQE 错误信息获取**：CCU 侧通过 `isGetCqeErrInfo` 原子标志位避免重复获取 CQE 错误信息
6. **集群监控上报限制**：异常设备信息最多列出 3 个（`maxListSize = 3`）
7. **任务上下文打印限制**：最多打印异常 task 前 50 条 task 信息（`TASK_CONTEXT_SIZE = 50`），单次打印长度不超过 `TASK_CONTEXT_INFO_SIZE`
8. **CCU Mission 数量**：当前 `ccuMissionNum` 为 1，仅处理单个 Mission 异常
9. **CCU 指令回溯限制**：打印出错指令前最多 10 条指令（`loopUpInstrNum = 10`）
10. **CCU Loop 展开**：Loop 内的指令通过 `GenErrorInfoLoop` 递归展开，LoopGroup 通过 `GenErrorInfoLoopGroup` 展开所有 Loop
11. **错误码转换**：AICPU 侧 UB/SDMA 错误码需转换为 TS 错误码后才能通过 Mailbox 上报，未识别的错误码统一转为 `TS_ERROR_HCCL_OTHER_ERROR`
12. **线程安全**：`g_communicatorCallbackMapV2` 和 `g_channelIdToHandle` 均通过 mutex 保护并发访问
