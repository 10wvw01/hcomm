# HcclMemHandle

## 功能说明

内存句柄类型。

## 定义原型

```c
typedef void *HcclMemHandle;
```

## 约束说明

- **有效值**：必须为非空指针，NULL 表示无效句柄。
- **句柄来源**：通过 [HcommMemReg](../control_plane_api/basic_resource_mgmt/HcommMemReg.md) 或 [HcclCommMemReg](../comm_mgr_c/HcclCommMemReg.md) 接口获取。
