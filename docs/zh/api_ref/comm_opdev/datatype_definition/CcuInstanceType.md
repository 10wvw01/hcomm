# CcuInstanceType

## 功能说明

CCU实例类型枚举，用于[HcommCcuInsCreate](../control_plane_api/ccu_kernel_launch_execution/HcommCcuInsCreate.md)创建实例时指定工作模式。

## 定义原型

```c
typedef enum {
    CCU_DEFAULT = 0,
    CCU_SCHED   = 1,
    CCU_MS      = 2,
} CcuInstanceType;
```

## 枚举值说明

| 枚举值 | 数值 | 说明 |
| --- | --- | --- |
| `CCU_DEFAULT` | 0 | 默认模式，当前等同于`CCU_SCHED`。 |
| `CCU_SCHED` | 1 | 调度器模式，占用较少的Loop引擎资源。 |
| `CCU_MS` | 2 | 内存切片模式，以4KB为单位进行内存切片，支持更多Loop引擎资源。 |
