# EndpointHandle

## 功能说明

Endpoint句柄。

## 定义原型

```c
typedef void* EndpointHandle;
```

## 约束说明

- **有效值**：必须为非空指针，NULL 表示无效句柄。
- **句柄来源**：通过 [HcommEndpointCreate](../control_plane_api/basic_resource_mgmt/HcommEndpointCreate.md) 接口获取。
