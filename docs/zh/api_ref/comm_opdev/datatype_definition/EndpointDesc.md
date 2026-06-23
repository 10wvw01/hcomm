# EndpointDesc

## 功能说明

定义Endpoint描述类型结构体。

## 定义原型

```c
typedef struct {
    CommProtocol protocol;  /* 通信协议 */
    CommAddr commAddr;      /* 通信地址 */
    EndpointLoc loc;        /* Endpoint的位置信息 */
    union {
        uint8_t raws[52];   /* 通用数据 */
    };
} EndpointDesc;
```

## 约束说明

- **成员约束**：
  - `protocol`：须为有效的 [CommProtocol](CommProtocol.md) 枚举值，排除 COMM_PROTOCOL_RESERVED。
  - `commAddr`：须为合法的 [CommAddr](CommAddr.md)，其 `type` 与 union 成员对应。
  - `loc`：须为合法的 [EndpointLoc](EndpointLoc.md)，其 `locType` 与 union 成员对应。
  - `raws`：union 通用缓存，使用前须完成初始化（建议通过 `EndpointDescInit` 初始化为 0xFF 并显式置关键字段为无效值）。
