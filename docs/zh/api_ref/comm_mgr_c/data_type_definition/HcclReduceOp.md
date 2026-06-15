# HcclReduceOp

## 功能说明

定义集合通信reduce操作的类型。

## 定义原型

```c
typedef enum {
    HCCL_REDUCE_SUM = 0,    /* sum */
    HCCL_REDUCE_PROD = 1,   /* prod */
    HCCL_REDUCE_MAX = 2,    /* max */
    HCCL_REDUCE_MIN = 3,    /* min */
    HCCL_REDUCE_RESERVED    /* reserved */
} HcclReduceOp;
```

## 约束说明

- **有效值范围**：0（SUM）、1（PROD）、2（MAX）、3（MIN）。
- **取值说明**：
  - `HCCL_REDUCE_SUM`（0）：归约求和。
  - `HCCL_REDUCE_PROD`（1）：归约求积。
  - `HCCL_REDUCE_MAX`（2）：归约取最大值。
  - `HCCL_REDUCE_MIN`（3）：归约取最小值。
  - `HCCL_REDUCE_RESERVED`：保留值，不应使用。
