# HcclOpExpansionMode

## 功能说明

定义通信算子的展开模式。

## 定义原型

```c
typedef HcclOpExpansionMode HcclConfigTypeOpExpansionMode mode;

typedef enum {
    HCCL_OP_EXPANSION_MODE_INVALID  = -1,  /* 无效模式，未初始化或保留。 */
    HCCL_OP_EXPANSION_MODE_AI_CPU   = 0,   /* 在Device侧AI CPU上展开。 */
    HCCL_OP_EXPANSION_MODE_AIV      = 1,   /* 在Device侧 Vector Core (AIV) 上展开。 */
    HCCL_OP_EXPANSION_MODE_HOST     = 2,   /* 在Host侧CPU上展开，Device 侧根据硬件型号自动选择调度器。 */
    HCCL_OP_EXPANSION_MODE_HOST_TS  = 3,   /* 在Host侧CPU上展开，由Host向Device Task Scheduler下发任务，Device侧进行调度执行。 */
} HcclOpExpansionMode;
```

## 约束说明

- **有效值范围**：0 ~ 3；部分产品型号支持 4、5、6。
- **取值说明**：
  - `HCCL_OP_EXPANSION_MODE_AI_CPU`（0）：在 Device 侧 AI CPU 上展开。
  - `HCCL_OP_EXPANSION_MODE_AIV`（1）：在 Device 侧 Vector Core（AIV）上展开。
  - `HCCL_OP_EXPANSION_MODE_HOST`（2）：在 Host 侧 CPU 上展开，Device 侧根据硬件型号自动选择调度器。
  - `HCCL_OP_EXPANSION_MODE_HOST_TS`（3）：在 Host 侧 CPU 上展开，由 Host 向 Device Task Scheduler 下发任务。
  - `HCCL_OP_EXPANSION_MODE_AIV_ONLY`（4）：在 Device 侧 Vector Core 上展开，不进行模式切换；仅 Ascend 950DT、Atlas A3、Atlas A2 系列支持。
  - `HCCL_OP_EXPANSION_MODE_CCU_MS`（5）：在 CCU 上展开，使用 MS（Memory Slice）模式；仅 Ascend 950DT 支持。
  - `HCCL_OP_EXPANSION_MODE_CCU_SCHED`（6）：在 CCU 上展开，使用调度模式；仅 Ascend 950DT 支持。
  - `HCCL_OP_EXPANSION_MODE_INVALID`（-1）：无效模式，用于标识未初始化或非法状态，不应作为有效配置传入。
- **产品支持**：各枚举值在不同产品型号上的支持情况不同，具体参见 `HcclCommConfig` 中 `hcclOpExpansionMode` 参数的产品约束说明。
