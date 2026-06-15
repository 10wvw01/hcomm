# ChannelHandle

## 功能说明

定义通道句柄类型。

## 定义原型

```c
typedef uint64_t ChannelHandle;
```

## 约束说明

- **有效值**：0 表示无效句柄，非 0 值表示有效句柄。
- **句柄来源**：通过 [HcclChannelAcquire](../control_plane_api/comms_domain_resource_mgmt/HcclChannelAcquire.md) 或 [HcommChannelCreate](../control_plane_api/comms_domain_resource_mgmt/HcommChannelCreate.md) 接口获取。
