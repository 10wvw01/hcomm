# CommLink

## 功能说明

通信连接信息，包含用于创建通信Channel的协议、地址等信息。

## 定义原型

```c
typedef struct {
    CommAbiHeader header; /* 兼容Abi字段 */
    EndpointDesc srcEndpointDesc; /* 源Endpoint描述类型 */
    EndpointDesc dstEndpointDesc; /* 目的Endpoint描述类型 */
    union {
        uint8_t raws[128];
        struct {
            CommProtocol linkProtocol; /* 通信协议类型 */
            uint8_t hop; /* 链路跳数 */
        };
    } linkAttr;
} CommLink;
```

## 约束说明

- **成员约束**：
  - `header.magicWord`：必须匹配 COMM_LINK_MAGIC_WORD(0x0f0e0f0f)。
  - `header.version`：必须匹配 COMM_LINK_VERSION(1)。
- **初始化约束**：必须通过 [CommLinkInit](../control_plane_api/comms_domain_resource_mgmt/CommLinkInit.md) 接口初始化。
- **union 约束**：`linkAttr` 中的 `linkProtocol` 字段决定链路协议类型，参见 [CommProtocol](CommProtocol.md)。
