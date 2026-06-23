# HcclConfigType

## 功能说明

配置通信算子的展开模式。

## 定义原型

```c
typedef enum {
    HCCL_CONFIG_TYPE_INVALID             = -1,   /* 无效配置项类型 */
    HCCL_CONFIG_TYPE_OP_EXPANSION_MODE   = 0,    /* 算子展开模式，对应类型为hcclOpExpansionMode */
} HcclConfigType;
```

## 约束说明

- **有效值范围**：0（OP_EXPANSION_MODE）。
- **取值说明**：
  - `HCCL_CONFIG_TYPE_OP_EXPANSION_MODE`（0）：算子展开模式配置项，对应值为 `HcclOpExpansionMode` 类型。
  - `HCCL_CONFIG_TYPE_INVALID`（-1）：无效配置项类型，用于标识未初始化或非法状态，不应作为有效配置传入。
