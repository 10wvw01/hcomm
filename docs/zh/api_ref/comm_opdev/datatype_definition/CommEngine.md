# CommEngine

## 功能说明

通信引擎类型枚举。

## 定义原型

```c
typedef enum {
    COMM_ENGINE_RESERVED = -1,    //< 保留的通信引擎
    COMM_ENGINE_CPU = 0,          //< HOST CPU引擎
    COMM_ENGINE_CPU_TS = 1,       //< HOST CPU TS引擎
    COMM_ENGINE_AICPU = 2,        //< AICPU引擎
    COMM_ENGINE_AICPU_TS = 3,     //< AICPU TS引擎
    COMM_ENGINE_AIV = 4,          //< AIV引擎
    COMM_ENGINE_CCU = 5,          //< CCU引擎
} CommEngine;
```

## 产品支持情况

- Ascend 950PR/Ascend 950DT：不同通信引擎支持接口协议如下所示

  - COMM_ENGINE_CPU
    - COMM_PROTOCOL_ROCE
    - COMM_PROTOCOL_UBC_CTP
    - COMM_PROTOCOL_UBC_TP
  - COMM_ENGINE_AICPU & COMM_ENGINE_AICPU_TS
    - COMM_PROTOCOL_UBOE
    - COMM_PROTOCOL_UBC_CTP
    - COMM_PROTOCOL_UBC_TP
    - COMM_PROTOCOL_ROCE
  - COMM_ENGINE_AIV
    - COMM_PROTOCOL_UBC_CTP
    - COMM_PROTOCOL_UBC_TP
    - COMM_PROTOCOL_UB_MEM
    - COMM_PROTOCOL_ROCE
  - COMM_ENGINE_CCU
    - COMM_PROTOCOL_UBC_CTP
    - COMM_PROTOCOL_UBC_TP
    
- Atlas A3 训练系列产品/Atlas A3 推理系列产品：支持

  - COMM_ENGINE_AICPU_TS: 
    - COMM_PROTOCOL_ROCE
    - COMM_PROTOCOL_HCCS
    - COMM_PROTOCOL_HCCS_ONLY
  
- Atlas A2 训练系列产品/Atlas A2 推理系列产品：支持

  - COMM_ENGINE_CPU_TS
    - COMM_PROTOCOL_ROCE
    - COMM_PROTOCOL_HCCS
    - COMM_PROTOCOL_HCCS_ONLY
