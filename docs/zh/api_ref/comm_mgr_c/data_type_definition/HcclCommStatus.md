# HcclCommStatus

## 功能说明

通信域状态信息。

## 定义原型

```c
typedef enum {
    HCCL_COMM_STATUS_READY = 0,
    HCCL_COMM_STATUS_SUSPENDING = 1,
    HCCL_COMM_STATUS_INVALID = 254,
    HCCL_COMM_STATUS_RESERVED = 255
} HcclCommStatus;
```

## 约束说明

- **有效值范围**：0（READY）、1（SUSPENDING）、254（INVALID）、255（RESERVED）。
- **取值说明**：
  - `HCCL_COMM_STATUS_READY`（0）：通信域就绪，可正常执行通信操作。
  - `HCCL_COMM_STATUS_SUSPENDING`（1）：通信域正在挂起，不可执行通信操作。
  - `HCCL_COMM_STATUS_INVALID`（254）：通信域无效。
  - `HCCL_COMM_STATUS_RESERVED`（255）：保留值，不应使用。
