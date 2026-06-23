# HcclComm

## 功能说明

指向当前通信域的句柄。

## 定义原型

```c
typedef void *HcclComm;
```

## 约束说明

- **有效值**：非 NULL 的有效通信域句柄；NULL 表示无效句柄。
- **句柄来源**：必须通过 `HcclCommInitClusterInfo`、`HcclCommInitClusterInfoConfig`、`HcclCommInitClipConfig` 等通信域初始化接口获取，不可自行构造。
