# ThreadHandle

## 功能说明

线程句柄类型。

## 定义原型

```c
typedef uint64_t ThreadHandle;
```

## 约束说明

- **有效值**：0 表示无效句柄，非 0 值表示有效句柄。
- **句柄来源**：通过 [HcclThreadAcquire](../control_plane_api/comms_domain_resource_mgmt/HcclThreadAcquire.md) 或 [HcommThreadAlloc](../control_plane_api/basic_resource_mgmt/HcommThreadAlloc.md) 接口获取。
